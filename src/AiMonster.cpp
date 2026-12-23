#include <array>
#include <cassert>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "Actor.h"
#include "Ai.h"
#include "AiMonster.h"
#include "AttackKind.h"
#include "Attacker.h"
#include "BuffSystem.h"
#include "Creature.h"
#include "DungeonRoom.h"
#include "GameContext.h"
#include "Map.h"
#include "MonsterSpellcasting.h"
#include "Pathfinding.h"
#include "TurnSchedule.h"
#include "Vector2D.h"

namespace CppRL
{

	namespace
	{
		constexpr std::array<Vector2D, 8> NEIGHBORS = {
			DIR_N,
			DIR_S,
			DIR_W,
			DIR_E,
			DIR_NW,
			DIR_NE,
			DIR_SW,
			DIR_SE,
		};

		// How long a creature looks round where it lost the player; the book
		// gives no number.
		constexpr int SEARCH_ROUNDS = 10;

		// AD&D 2e: Move away from player, up the cost map this creature would
		// descend to reach it.
		void flee(Creature& owner, GameContext& ctx)
		{
			assert(ctx.pathfinder && "flee: called without a pathfinder");
			assert(ctx.tileConfig && "flee: called without a tileConfig");
			assert(ctx.map && "flee: called without a map");

			auto is_occupied = [&ctx](const Vector2D& pos)
			{
				return ctx.map->get_actor(pos, ctx) != nullptr;
			};

			const Vector2D quarry = ctx.player()->position;
			const Pathfinding::Mobility mobility =
				Pathfinding::mobility_of(owner, *ctx.tileConfig);
			const std::optional<int> currentCost =
				ctx.pathfinder->cost_to(quarry, owner.position, mobility, ctx);

			// Disconnected tile (unreachable from player): costs are
			// meaningless, hold position.
			if (!currentCost)
			{
				return;
			}

			std::optional<Vector2D> bestStep;
			// only accept tiles strictly further than current position
			int bestCost = *currentCost;

			// A tile this creature may not enter is one its own cost map never
			// reached.
			for (const Vector2D& delta : NEIGHBORS)
			{
				Vector2D candidate{
					owner.position.x + delta.x,
					owner.position.y + delta.y,
				};
				const std::optional<int> candidateCost =
					ctx.pathfinder->cost_to(quarry, candidate, mobility, ctx);
				if (candidateCost && *candidateCost > bestCost &&
					!is_occupied(candidate))
				{
					bestCost = *candidateCost;
					bestStep = candidate;
				}
			}

			if (bestStep)
			{
				Pathfinding::step(owner, *bestStep, ctx);
			}
			else
			{
				// At escape apex - no tile further from player is available.
				// AD&D 2e: fight back only if the threat is adjacent; otherwise
				// hold ground.
				if (owner.get_tile_distance(ctx.player()->position) <= 1)
				{
					owner.remove_state(ActorState::IS_FLEEING);
					owner.attacker->attack(
						*ctx.player(),
						AttackKind::MELEE,
						ctx);
				}
				// else: hold position, keep IS_FLEEING - player has not
				// cornered us yet
			}
		}

		// AD&D 2e: Roll 2d10 against morale score; set IS_FLEEING on failure.
		void check_morale(Creature& owner, GameContext& ctx)
		{
			assert(ctx.dice && "check_morale: called without dice");

			if (owner.has_state(ActorState::IS_FLEEING))
			{
				return;
			}

			const int hp = owner.get_hp();
			const int hpMax = owner.get_max_hp();

			if (hp * 2 > hpMax)
			{
				return;
			}

			const int moraleRoll =
				ctx.dice->roll(1, 10) + ctx.dice->roll(1, 10);
			if (moraleRoll > owner.get_morale())
			{
				owner.add_state(ActorState::IS_FLEEING);
			}
		}

		// One step of random drift. No-ops when the chosen tile is blocked or
		// occupied.
		void random_wander(Creature& owner, GameContext& ctx)
		{
			assert(ctx.dice && "random_wander: called without dice");

			int deltaCol = ctx.dice->roll(-1, 1);
			int deltaRow = ctx.dice->roll(-1, 1);
			if (deltaCol == 0 && deltaRow == 0)
			{
				return;
			}
			Pathfinding::step(
				owner,
				owner.position + Vector2D{ deltaCol, deltaRow },
				ctx);
		}

		// A creature with nowhere to go: a random step on 1 turn in 20.
		void drift(Creature& owner, GameContext& ctx)
		{
			assert(ctx.dice && "drift: called without dice");

			if (ctx.dice->d20() == 1)
			{
				random_wander(owner, ctx);
			}
		}

		// With no way through to the quarry, a creature still comes as close as
		// the ground lets it, so it waits at the bank of a moat rather than
		// wherever it stood.
		Pathfinding::StepResult close_in_without_a_route(
			Creature& owner,
			Vector2D targetPosition,
			const Pathfinding::Mobility& mobility,
			GameContext& ctx)
		{
			assert(ctx.map && "close_in_without_a_route: called without a map");

			std::optional<Vector2D> bestStep;
			int bestDistance = owner.get_tile_distance(targetPosition);

			for (const Vector2D& delta : NEIGHBORS)
			{
				const Vector2D candidate = owner.position + delta;
				if (!Pathfinding::step_cost(candidate, mobility, ctx) ||
					ctx.map->get_actor(candidate, ctx) != nullptr)
				{
					continue;
				}
				const int distance =
					candidate.chebyshev_distance_to(targetPosition);
				if (distance < bestDistance)
				{
					bestDistance = distance;
					bestStep = candidate;
				}
			}

			if (!bestStep)
			{
				return Pathfinding::StepResult::REFUSED;
			}
			return Pathfinding::step(owner, *bestStep, ctx);
		}

		// A square in another room the creature can walk to, each such room as
		// likely as the next, or nullopt when there is none.
		//
		// Example, with rooms at both ends of a corridor:
		//   choose_room_to_visit(goblin, ctx); // -> a square in either room
		//   choose_room_to_visit(wolf, ctx);
		//   // -> nullopt, behind shut doors it has no hands for
		std::optional<Vector2D> choose_room_to_visit(
			const Creature& owner,
			GameContext& ctx)
		{
			assert(ctx.rooms && "choose_room_to_visit: called without rooms");
			assert(ctx.dice && "choose_room_to_visit: called without dice");
			assert(
				ctx.pathfinder &&
				"choose_room_to_visit: called without a pathfinder");
			assert(
				ctx.tileConfig &&
				"choose_room_to_visit: called without a tileConfig");

			const Pathfinding::Mobility mobility =
				Pathfinding::mobility_of(owner, *ctx.tileConfig);

			// Priced from the creature's own square, so one flood answers for
			// every room.
			std::vector<std::vector<Vector2D>> reachableRooms{};
			for (const DungeonRoom& room : *ctx.rooms)
			{
				if (room.contains(owner.position.x, owner.position.y))
				{
					continue;
				}
				std::vector<Vector2D> reachable{};
				for (int row = room.row; row <= room.row_end(); ++row)
				{
					for (int col = room.col; col <= room.col_end(); ++col)
					{
						const Vector2D tile{ col, row };
						if (ctx.pathfinder
								->cost_to(owner.position, tile, mobility, ctx))
						{
							reachable.push_back(tile);
						}
					}
				}
				if (!reachable.empty())
				{
					reachableRooms.push_back(std::move(reachable));
				}
			}

			if (reachableRooms.empty())
			{
				return std::nullopt;
			}
			const std::vector<Vector2D>& chosen = reachableRooms.at(
				ctx.dice->roll(0, static_cast<int>(reachableRooms.size()) - 1));
			return chosen.at(
				ctx.dice->roll(0, static_cast<int>(chosen.size()) - 1));
		}
	} // namespace

	void AiMonster::move_or_attack(
		Creature& owner,
		Creature& target,
		GameContext& ctx)
	{
		check_morale(owner, ctx);

		if (owner.has_state(ActorState::IS_FLEEING))
		{
			flee(owner, ctx);
			return;
		}

		int distanceToTarget = owner.get_tile_distance(target.position);
		if (distanceToTarget <= 1)
		{
			owner.attacker->attack(target, AttackKind::MELEE, ctx);
			return;
		}

		walk_toward(owner, target.position, ctx);
	}

	Pathfinding::StepResult AiMonster::walk_toward(
		Creature& owner,
		Vector2D goal,
		GameContext& ctx)
	{
		assert(
			ctx.pathfinder &&
			"AiMonster::walk_toward: called without a pathfinder");
		assert(ctx.map && "AiMonster::walk_toward: called without a map");
		assert(
			ctx.tileConfig &&
			"walk_toward: a monster walked with no tile configuration");
		assert(
			owner.position != goal &&
			"walk_toward: the monster already stands on its goal");

		const Pathfinding::Mobility mobility =
			Pathfinding::mobility_of(owner, *ctx.tileConfig);

		// The route goes round the creatures standing now. Each step shortens
		// it while they stand still, so a crowd cannot hold the walker pacing
		// between equal tiles.
		const std::vector<Vector2D> route =
			ctx.pathfinder->find_route(owner.position, goal, mobility, ctx);
		if (route.size() >= 2)
		{
			// A shut door on the way is opened this turn and walked through the
			// next.
			return Pathfinding::step(owner, route[1], ctx);
		}

		// The cost map ignores creatures, so it says whether terrain allows any
		// way at all.
		const std::optional<int> holdingCost =
			ctx.pathfinder->cost_to(goal, owner.position, mobility, ctx);
		if (!holdingCost)
		{
			return close_in_without_a_route(owner, goal, mobility, ctx);
		}

		// The crowd has closed every way: come up behind it, downhill only, so
		// each step is strictly nearer and none can be undone by the next.
		std::optional<Vector2D> nextStep{};
		int bestCost = *holdingCost;
		for (const Vector2D& delta : NEIGHBORS)
		{
			const Vector2D candidate = owner.position + delta;
			const std::optional<int> candidateCost =
				ctx.pathfinder->cost_to(goal, candidate, mobility, ctx);
			if (candidateCost && *candidateCost < bestCost &&
				ctx.map->get_actor(candidate, ctx) == nullptr)
			{
				bestCost = *candidateCost;
				nextStep = candidate;
			}
		}
		if (!nextStep)
		{
			return Pathfinding::StepResult::REFUSED;
		}
		return Pathfinding::step(owner, *nextStep, ctx);
	}

	bool AiMonster::sees_player(const Creature& owner, const GameContext& ctx)
	{
		assert(ctx.map && "AiMonster::sees_player: called without a map");
		assert(
			ctx.buffSystem &&
			"AiMonster::sees_player: called without a buffSystem");

		// Reading the Sanctuary record costs no save: a save is owed only to an
		// opponent already swinging (PHB page 436).
		return ctx.map->is_in_fov(owner.position) &&
			!ctx.player()->is_invisible() &&
			!ctx.buffSystem->ignores_warded_creature(owner, *ctx.player());
	}

	void AiMonster::remember_player(Creature& owner, const GameContext& ctx)
	{
		owner.update_awareness(ctx);

		if (sees_player(owner, ctx))
		{
			lastSeenAt = ctx.player()->position;
			searchEndTime.reset();
			wanderGoal.reset();
		}
		// "Loses track of and totally ignores the warded creature."
		else if (ctx.buffSystem->ignores_warded_creature(owner, *ctx.player()))
		{
			forget_player();
		}
	}

	void AiMonster::forget_player()
	{
		lastSeenAt.reset();
		searchEndTime.reset();
	}

	void AiMonster::act_unseeing(Creature& owner, GameContext& ctx)
	{
		assert(
			ctx.gameState && "AiMonster::act_unseeing: called without a clock");

		if (searchEndTime && ctx.gameState->get_time() >= *searchEndTime)
		{
			forget_player();
		}

		if (lastSeenAt)
		{
			search(owner, ctx);
		}
		else if (owner.is_newcomer())
		{
			walk_between_rooms(owner, ctx);
		}
		else
		{
			drift(owner, ctx);
		}
	}

	// One turn of looking for the player: a step toward the square they were
	// last seen on, or, once there or able to come no nearer, a random one.
	void AiMonster::search(Creature& owner, GameContext& ctx)
	{
		assert(lastSeenAt && "AiMonster::search: nobody to look for");

		if (!searchEndTime)
		{
			if (owner.position != *lastSeenAt &&
				walk_toward(owner, *lastSeenAt, ctx) !=
					Pathfinding::StepResult::REFUSED)
			{
				return;
			}
			searchEndTime =
				expiry_time(ctx.gameState->get_time(), SEARCH_ROUNDS);
		}
		random_wander(owner, ctx);
	}

	// One turn of a newcomer's walk. The room is kept until it is reached or
	// the way to it closes; with no room it can walk to, it drifts.
	void AiMonster::walk_between_rooms(Creature& owner, GameContext& ctx)
	{
		if (!wanderGoal || owner.position == *wanderGoal)
		{
			wanderGoal = choose_room_to_visit(owner, ctx);
		}
		if (!wanderGoal)
		{
			drift(owner, ctx);
			return;
		}
		if (walk_toward(owner, *wanderGoal, ctx) ==
			Pathfinding::StepResult::REFUSED)
		{
			wanderGoal.reset();
		}
	}

	// One creature's turn: flee, hunt what it sees, or act on what it
	// remembers. Flee outranks the rest. A creature that sees the player first
	// casts, if a spell it holds reaches (MonsterSpellcasting).
	void AiMonster::decide_action(Creature& owner, GameContext& ctx)
	{
		if (owner.has_state(ActorState::IS_FLEEING))
		{
			flee(owner, ctx);
			return;
		}

		if (!sees_player(owner, ctx))
		{
			act_unseeing(owner, ctx);
			return;
		}

		if (MonsterSpellcasting::try_cast_at(owner, *ctx.player(), ctx) ==
			MonsterCast::NOTHING_CAST)
		{
			move_or_attack(owner, *ctx.player(), ctx);
		}
	}

	void AiMonster::update(Creature& owner, GameContext& ctx)
	{
		remember_player(owner, ctx);
		decide_action(owner, ctx);
	}

	void AiMonster::save_square(
		nlohmann::json& output,
		const std::string& key,
		const std::optional<Vector2D>& square)
	{
		if (square)
		{
			output[key] = { { "x", square->x }, { "y", square->y } };
		}
	}

	std::optional<Vector2D> AiMonster::load_square(
		const nlohmann::json& source,
		const std::string& key)
	{
		if (!source.contains(key))
		{
			return std::nullopt;
		}
		const nlohmann::json& square = source.at(key);
		return Vector2D{
			square.at("x").get<int>(),
			square.at("y").get<int>(),
		};
	}

	void AiMonster::load(const nlohmann::json& source)
	{
		lastSeenAt = load_square(source, "lastSeenAt");
		wanderGoal = load_square(source, "wanderGoal");
		searchEndTime.reset();
		if (source.contains("searchEndTime"))
		{
			searchEndTime = source.at("searchEndTime").get<int>();
		}
	}

	void AiMonster::save(nlohmann::json& output) const
	{
		output["type"] = encode_ai_type(get_ai_type());

		// What it is not doing is left out of the record.
		save_square(output, "lastSeenAt", lastSeenAt);
		save_square(output, "wanderGoal", wanderGoal);
		if (searchEndTime)
		{
			output["searchEndTime"] = *searchEndTime;
		}
	}

	// file: AiMonster.cpp

} // namespace CppRL
