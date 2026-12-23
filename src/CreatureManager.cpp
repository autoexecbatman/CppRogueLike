#include <algorithm>
#include <cassert>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "Creature.h"
#include "CreatureManager.h"
#include "GameContext.h"
#include "Map.h"
#include "Paths.h"
#include "RandomDice.h"
#include "SpawnUtils.h"
#include "Vector2D.h"

namespace CppRL
{

	void CreatureManager::add_creature(
		std::unique_ptr<Creature> creature,
		GameContext& ctx)
	{
		assert(creature && "add_creature: nothing to add");
		assert(
			ctx.creatures &&
			"add_creature: a creature arrived with no level to arrive on");
		assert(
			ctx.gameState &&
			"add_creature: a creature arrived with no clock to stand on");

		// Arriving now means standing where the clock stands: due at this
		// moment, which is what every creature already on the level is.
		creature->set_next_action_time(ctx.gameState->get_time());
		ctx.creatures->push_back(std::move(creature));
	}

	void CreatureManager::update_creatures(
		std::span<std::unique_ptr<Creature>> creatures,
		GameContext& ctx)
	{
		assert(
			ctx.gameState &&
			"update_creatures: the creatures acted with no clock");

		// The clock is where the player stands, so each creature takes the
		// actions it is due before then.
		const int clockLimit = ctx.gameState->get_time();

		for (const auto& creature : creatures)
		{
			assert(
				creature &&
				"update_creatures: the creature list holds a null entry");

			const int cost = creature->get_action_delay();
			const int due = creature->scheduled_actions_before(clockLimit);

			for (int action = 0; action < due; ++action)
			{
				creature->update(ctx);
				creature->set_next_action_time(
					creature->get_next_action_time() + cost);

				// A creature killed by what it just did takes no further
				// action, and the sweep after this loop removes it.
				if (creature->is_dead())
				{
					break;
				}
			}
		}
	}

	void CreatureManager::cleanup_dead_creatures(
		std::vector<std::unique_ptr<Creature>>& creatures)
	{
		// Remove dead creatures from the game This is called at safe points to
		// avoid dangling references during combat
		std::erase_if(
			creatures,
			[](const auto& creature)
			{ return creature && creature->is_dead(); });
	}

	void CreatureManager::load_newcomer_rules(std::string_view path)
	{
		const auto resolved = Paths::resolve(path);
		std::ifstream file(resolved);
		if (!file.is_open())
		{
			throw std::runtime_error(
				std::format(
					"CreatureManager::load_newcomer_rules -- cannot open '{}'",
					resolved.string()));
		}

		const nlohmann::json root = nlohmann::json::parse(file);
		const nlohmann::json& newcomers = root.at("newcomers");
		const auto whole_number = [&](const char* field)
		{
			const nlohmann::json& value = newcomers.at(field);
			// Read as an int, a fraction would lose its part after the point.
			if (!value.is_number_integer())
			{
				throw std::runtime_error(
					std::format(
						"CreatureManager::load_newcomer_rules -- '{}': {} is "
						"{}, which is not a whole number",
						resolved.string(),
						field,
						value.dump()));
			}
			return value.get<int>();
		};
		const NewcomerRules read{
			.roundsBetweenChecks = whole_number("roundsBetweenChecks"),
			.chancePercent = whole_number("chancePercent"),
			.limit = whole_number("limit"),
		};
		if (read.roundsBetweenChecks < 1 || read.chancePercent < 0 ||
			read.chancePercent > 100 || read.limit < 0)
		{
			throw std::runtime_error(
				std::format(
					"CreatureManager::load_newcomer_rules -- '{}' is no pace: "
					"roundsBetweenChecks {}, chancePercent {}, limit {}",
					resolved.string(),
					read.roundsBetweenChecks,
					read.chancePercent,
					read.limit));
		}
		newcomerRules = read;
	}

	void CreatureManager::check_for_newcomers(
		int roundsBefore,
		GameContext& ctx)
	{
		assert(
			ctx.gameState &&
			"CreatureManager::check_for_newcomers: called without a gameState");
		assert(
			ctx.dice &&
			"CreatureManager::check_for_newcomers: called without dice");
		assert(
			newcomerRules.roundsBetweenChecks > 0 &&
			"CreatureManager::check_for_newcomers: no pace was loaded");

		const int checksOwed = ctx.gameState->get_rounds_run() /
				newcomerRules.roundsBetweenChecks -
			roundsBefore / newcomerRules.roundsBetweenChecks;
		for (int check = 0; check < checksOwed; ++check)
		{
			if (ctx.dice->d100() <= newcomerRules.chancePercent)
			{
				admit_newcomer(ctx);
			}
		}
	}

	void CreatureManager::admit_newcomer(GameContext& ctx)
	{
		assert(
			ctx.creatures &&
			"CreatureManager::admit_newcomer: called without creatures");
		assert(
			ctx.map && "CreatureManager::admit_newcomer: called without a map");

		const auto is_living_newcomer = [](const auto& creature)
		{
			assert(
				creature &&
				"CreatureManager::admit_newcomer: creatures holds a null entry");
			return creature->is_newcomer() && !creature->is_dead();
		};
		if (std::ranges::count_if(*ctx.creatures, is_living_newcomer) >=
			newcomerRules.limit)
		{
			return;
		}

		// Nowhere fit for one is a legal outcome: the check passes without a
		// monster.
		const std::optional<Vector2D> spawnPos = find_spawn_position(ctx);
		if (!spawnPos)
		{
			return;
		}

		const size_t firstNewcomer = ctx.creatures->size();
		ctx.map->add_monster(*spawnPos, ctx);
		for (
			size_t index = firstNewcomer; index < ctx.creatures->size();
			++index)
		{
			ctx.creatures->at(index)->set_newcomer(true);
		}
	}

	Creature* CreatureManager::get_actor_at_position(
		std::span<const std::unique_ptr<Creature>> creatures,
		Vector2D pos) const noexcept
	{
		for (const auto& actor : creatures)
		{
			assert(
				actor &&
				"CreatureManager::get_actor_at_position: creatures holds a null entry");
			if (actor->position == pos)
			{
				return actor.get();
			}
		}
		return nullptr;
	}

	std::optional<Vector2D> CreatureManager::find_spawn_position(
		GameContext& ctx)
	{
		assert(
			ctx.dice &&
			"CreatureManager::find_spawn_position: called without dice");

		// A level with no rooms was never built. That is an invariant rather
		// than a state to branch on, and the empty walk below answers nullopt
		// if it is ever compiled out.
		assert(
			ctx.rooms && !ctx.rooms->empty() &&
			"find_spawn_position: a level with no rooms");

		const size_t roomCount = ctx.rooms->size();
		if (roomCount == 0)
		{
			return std::nullopt;
		}

		// A random start, then once round every room, so a level with no fit
		// tile is told from bad luck and the loop ends.
		const size_t start = static_cast<size_t>(
			ctx.dice->roll(0, static_cast<int>(roomCount) - 1));
		for (size_t offset = 0; offset < roomCount; ++offset)
		{
			const DungeonRoom& room =
				ctx.rooms->at((start + offset) % roomCount);
			const std::optional<Vector2D> pos =
				SpawnUtils::find_random_arrival_position(room, ctx);
			if (pos)
			{
				return pos;
			}
		}

		return std::nullopt;
	}

} // namespace CppRL
