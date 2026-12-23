#include <cassert>
#include <memory>
#include <optional>
#include <vector>

#include <nlohmann/json.hpp>

#include "Actor.h"
#include "Ai.h"
#include "AiMonster.h"
#include "AiSpider.h"
#include "AttackKind.h"
#include "AttackResult.h"
#include "BuffSystem.h"
#include "BuffType.h"
#include "Colors.h"
#include "Creature.h"
#include "DataManager.h"
#include "DexterityAttributes.h"
#include "GameContext.h"
#include "Map.h"
#include "MessageSystem.h"
#include "Pathfinding.h"
#include "SavingThrow.h"
#include "TurnSchedule.h"
#include "Vector2D.h"

namespace CppRL
{

	// Spider AI constants
	namespace
	{
		// How long spiders stay in ambush mode
		constexpr int AMBUSH_DURATION = 5;
		// % chance a turn to set an ambush while it does not see the player
		constexpr int AMBUSH_CHANCE = 30;
		// Added to that chance while it is looking for a player it lost.
		constexpr int LOST_PLAYER_AMBUSH_BONUS = 20;
		// How far it will walk to an ambush spot, in steps.
		constexpr int AMBUSH_WALK = 8;
		// The venom lands a round after the bite, as the spider's entry says.
		constexpr int HAIRY_SPIDER_VENOM_ONSET_ROUNDS = 1;
		// "Victims receive a +2 bonus to saving throws vs. the hairy spiders'
		// weak poison."
		constexpr int HAIRY_SPIDER_SAVE_BONUS = 2;
		// PHB: surprised on a 1, 2 or 3 of 1d10
		constexpr int SURPRISED_AT_OR_BELOW = 3;

		// Rolls the surprise check an ambush's victim makes (PHB, The Surprise
		// Roll): 1d10 plus the Dexterity reaction adjustment, surprised at 3 or
		// less. The roll is the answer, so every call spends a die.
		//
		// Example, Dexterity 17, reaction adjustment +2:
		//   is_surprised(player, ctx);
		//   // -> true on a 1, false on a 2 (2 + 2 is 4)
		bool is_surprised(const Creature& creature, GameContext& ctx)
		{
			assert(
				ctx.dataManager &&
				"is_surprised: called without a dataManager");
			assert(ctx.dice && "is_surprised: called without dice");

			const int reactionAdjustment =
				ctx.dataManager->dexterity_for(creature.get_dexterity())
					.ReactionAdj;
			return ctx.dice->roll(1, 10) + reactionAdjustment <=
				SURPRISED_AT_OR_BELOW;
		}
	} // namespace

	//==========================================================================
	// AiSpider Implementation
	//==========================================================================

	void AiSpider::update(Creature& owner, GameContext& ctx)
	{
		assert(ctx.map && "AiSpider::update: called without a map");
		assert(ctx.dice && "AiSpider::update: called without dice");

		// Skip if spider is dead
		if (owner.is_dead())
		{
			return;
		}

		remember_player(owner, ctx);
		const bool seesPlayer = sees_player(owner, ctx);
		const int distanceToPlayer =
			owner.get_tile_distance(ctx.player()->position);

		// Whether this turn is the one the ambush was discovered in, close
		// enough to strike.
		bool ambushSprung = false;

		if (isAmbushing)
		{
			const bool isOver = ctx.gameState->get_time() >= ambushEndTime;
			if (!seesPlayer && !isOver)
			{
				// Stay still while ambushing - don't reveal position
				return;
			}
			isAmbushing = false;

			// Discovered close by, it springs. Beside the player, the ambush is
			// its ordinary bite below, after the sanctuary check.
			if (seesPlayer && distanceToPlayer <= 3)
			{
				ctx.messageSystem->message(
					owner.actorData.color,
					owner.actorData.name,
					MessageCompletion::CONTINUED);
				ctx.messageSystem->message(
					ColorPairId::WHITE_BLACK,
					" ambushes you from hiding!",
					MessageCompletion::FINISHED);
				ambushSprung = true;
			}

			// Nobody came, so it stops looking for the player it lost.
			if (!seesPlayer)
			{
				forget_player();
			}
		}

		if (!seesPlayer)
		{
			if (!ambushSpot)
			{
				consider_ambush(owner, ctx);
			}
			if (ambushSpot)
			{
				go_to_ambush(owner, ctx);
			}
			else
			{
				act_unseeing(owner, ctx);
			}
			return;
		}

		ambushSpot.reset();
		move_or_attack(owner, *ctx.player(), ctx);

		// PHB: the ambushed victim rolls for surprise after the bite; a spider
		// Sanctuary turned away gets no round. The surprise roll comes last
		// because it spends a die, and only a round that can happen should.
		if (ambushSprung && distanceToPlayer <= 1 && !ctx.player()->is_dead() &&
			!ctx.buffSystem
				->is_turned_away_by_sanctuary(owner, *ctx.player(), ctx) &&
			is_surprised(*ctx.player(), ctx))
		{
			ctx.messageSystem->message(
				ColorPairId::WHITE_BLACK,
				"You are caught off guard!",
				MessageCompletion::FINISHED);
			ctx.player()->add_state(ActorState::IS_SURPRISED);
			bite(owner, *ctx.player(), ctx);
			ctx.player()->remove_state(ActorState::IS_SURPRISED);
		}
	}

	void AiSpider::consider_ambush(const Creature& owner, GameContext& ctx)
	{
		assert(ctx.dice && "AiSpider::consider_ambush: called without dice");

		// A newcomer on its walk through the level does not stop for one.
		const bool isLookingForPlayer = last_seen_at().has_value();
		if (owner.is_newcomer() && !isLookingForPlayer)
		{
			return;
		}

		const int chance = isLookingForPlayer ?
			AMBUSH_CHANCE + LOST_PLAYER_AMBUSH_BONUS :
			AMBUSH_CHANCE;
		if (ctx.dice->d100() <= chance)
		{
			ambushSpot = find_ambush_position(owner, ctx);
		}
	}

	void AiSpider::go_to_ambush(Creature& owner, GameContext& ctx)
	{
		assert(ambushSpot && "AiSpider::go_to_ambush: no spot was picked");

		if (owner.position != *ambushSpot &&
			walk_toward(owner, *ambushSpot, ctx) ==
				Pathfinding::StepResult::REFUSED)
		{
			ambushSpot.reset();
			return;
		}
		if (owner.position == *ambushSpot)
		{
			lie_in_wait(ctx);
		}
	}

	void AiSpider::lie_in_wait(const GameContext& ctx)
	{
		assert(
			ctx.gameState && "AiSpider::lie_in_wait: called without a clock");

		ambushSpot.reset();
		isAmbushing = true;
		ambushEndTime = expiry_time(ctx.gameState->get_time(), AMBUSH_DURATION);
	}

	void AiSpider::move_or_attack(
		Creature& owner,
		Creature& target,
		GameContext& ctx)
	{
		if (owner.get_tile_distance(target.position) <= 1)
		{
			bite(owner, target, ctx);
			return;
		}

		walk_toward(owner, target.position, ctx);
	}

	void AiSpider::bite(Creature& owner, Creature& target, GameContext& ctx)
	{
		const AttackResult result =
			owner.attacker->attack(target, AttackKind::MELEE, ctx);

		// Poison "must be injected into the bloodstream by bite or sting" (DMG,
		// PDF page 736), so a bite that never landed injects nothing.
		if (result != AttackResult::LANDED)
		{
			return;
		}

		inject_venom(owner, target, ctx);
	}

	void AiSpider::inject_venom(
		Creature& owner,
		Creature& target,
		GameContext& ctx)
	{
		assert(
			ctx.dataManager &&
			"AiSpider::inject_venom: called without a dataManager");
		assert(ctx.dice && "AiSpider::inject_venom: called without dice");

		// Monstrous Manual hairy spider: +2 to save; on a failure -1 AC and
		// attack after one round, for 1d4+1 rounds. Its Dexterity-check penalty
		// is left out: the game has no check separate from the score.
		const int constitutionAdjustment =
			ctx.dataManager->constitution_for(target.get_constitution())
				.PoisonSave;
		if (SavingThrows::is_made(
				target,
				SavingThrow::PARALYZATION_POISON_DEATH,
				HAIRY_SPIDER_SAVE_BONUS + constitutionAdjustment,
				ctx))
		{
			ctx.messageSystem->message(
				owner.actorData.color,
				owner.actorData.name,
				MessageCompletion::CONTINUED);
			ctx.messageSystem->message(
				ColorPairId::WHITE_BLACK,
				" injects a weak poison, and it does not take hold.",
				MessageCompletion::FINISHED);
			return;
		}

		ctx.messageSystem->message(
			owner.actorData.color,
			owner.actorData.name,
			MessageCompletion::CONTINUED);
		ctx.messageSystem->message(
			ColorPairId::WHITE_RED,
			" injects a weak poison that will take hold!",
			MessageCompletion::FINISHED);

		// Weak poison: it takes no hit points, only the point off everything it
		// touches.
		target.take_poison(
			PendingPoison{
				.roundsUntilOnset = HAIRY_SPIDER_VENOM_ONSET_ROUNDS,
				.damage = 0,
				.effect = BuffType::HAIRY_SPIDER_VENOM,
				.effectValue = -HAIRY_SPIDER_VENOM_PENALTY,
				.effectRounds = ctx.dice->d4() + 1,
			});
	}

	std::optional<Vector2D> AiSpider::find_ambush_position(
		const Creature& owner,
		GameContext& ctx)
	{
		assert(
			ctx.map && "AiSpider::find_ambush_position: called without a map");
		assert(
			ctx.dice && "AiSpider::find_ambush_position: called without dice");
		assert(
			ctx.pathfinder &&
			"AiSpider::find_ambush_position: called without a pathfinder");
		assert(
			ctx.tileConfig &&
			"AiSpider::find_ambush_position: called without a tileConfig");

		const auto serves = [this, &ctx](Vector2D tile) -> bool
		{
			if (last_seen_at())
			{
				const int distance =
					tile.manhattan_distance_to(*last_seen_at());
				if (distance < 3 || distance > 12)
				{
					return false;
				}
			}
			return is_good_ambush_spot(tile, ctx);
		};

		if (serves(owner.position))
		{
			return owner.position;
		}

		// Priced from its own square, so a spot behind a wall is as far as the
		// way round to it.
		const Pathfinding::Mobility mobility =
			Pathfinding::mobility_of(owner, *ctx.tileConfig);
		std::vector<Vector2D> candidates{};
		for (
			int offsetRow = -AMBUSH_WALK; offsetRow <= AMBUSH_WALK; ++offsetRow)
		{
			for (
				int offsetCol = -AMBUSH_WALK; offsetCol <= AMBUSH_WALK;
				++offsetCol)
			{
				const Vector2D tile =
					owner.position + Vector2D{ offsetCol, offsetRow };
				const std::optional<int> cost = ctx.pathfinder->cost_to(
					owner.position,
					tile,
					mobility,
					ctx);
				if (cost && *cost <= AMBUSH_WALK &&
					Pathfinding::can_enter(owner, tile, ctx) && serves(tile))
				{
					candidates.push_back(tile);
				}
			}
		}

		if (candidates.empty())
		{
			return std::nullopt;
		}
		return candidates.at(
			ctx.dice->roll(0, static_cast<int>(candidates.size()) - 1));
	}

	bool AiSpider::is_good_ambush_spot(Vector2D position, GameContext& ctx)
	{
		assert(
			ctx.map && "AiSpider::is_good_ambush_spot: called without a map");
		assert(
			!ctx.map->is_wall(position) &&
			"AiSpider::is_good_ambush_spot: called with a wall for a position");

		struct AmbushMetrics
		{
			int wallCount{ 0 };
			bool hasCorner{ false };
		};

		auto is_wall_tile = [&](Vector2D adj) -> bool
		{
			return ctx.map->is_wall(adj);
		};

		auto count_corner_walls = [&](Vector2D adjacent) -> int
		{
			int cornerWalls = 0;
			for (int offsetRow = -1; offsetRow <= 1; ++offsetRow)
			{
				for (int offsetCol = -1; offsetCol <= 1; ++offsetCol)
				{
					// The centre tile is the neighbour itself, not one of its
					// neighbours.
					if (offsetRow == 0 && offsetCol == 0)
					{
						continue;
					}
					if (is_wall_tile(
							adjacent + Vector2D{ offsetCol, offsetRow }))
					{
						++cornerWalls;
					}
				}
			}
			return cornerWalls;
		};

		// Walk the eight neighbours, counting walls and flagging corner
		// pockets.
		AmbushMetrics metrics{};
		for (int offsetRow = -1; offsetRow <= 1; ++offsetRow)
		{
			for (int offsetCol = -1; offsetCol <= 1; ++offsetCol)
			{
				if (offsetRow == 0 && offsetCol == 0)
				{
					continue;
				}
				const Vector2D adjacent =
					position + Vector2D{ offsetCol, offsetRow };
				if (!ctx.map->is_wall(adjacent))
				{
					continue;
				}
				metrics.wallCount++;
				if (count_corner_walls(adjacent) >= 3)
				{
					metrics.hasCorner = true;
				}
			}
		}

		return metrics.wallCount >= 2 || metrics.hasCorner;
	}

	void AiSpider::load(const nlohmann::json& source)
	{
		AiMonster::load(source);

		// Load AiSpider specific data
		ambushEndTime = source.at("ambushEndTime").get<int>();
		isAmbushing = source.at("isAmbushing").get<bool>();
		ambushSpot = load_square(source, "ambushSpot");
	}

	void AiSpider::save(nlohmann::json& output) const
	{
		AiMonster::save(output);
		output["type"] = encode_ai_type(get_ai_type());

		output["ambushEndTime"] = ambushEndTime;
		output["isAmbushing"] = isAmbushing;
		save_square(output, "ambushSpot", ambushSpot);
	}

} // namespace CppRL
