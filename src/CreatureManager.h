#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace CppRL
{

	// Forward declarations
	class Creature;
	class Map;
	class RandomDice;
	struct Vector2D;
	struct DungeonRoom;
	struct GameContext;

	// How monsters come to a level in play, as data/content/encounters.json
	// holds it: every roundsBetweenChecks rounds a newcomer comes on
	// chancePercent in a hundred, while fewer than limit newcomers live. The
	// monsters a level is built with count toward nothing here.
	//
	// The file's 10 and 10 are the DMG's pace for a dangerous part of a dungeon
	// (PDF page 795): a check each turn, and an encounter on 1 in 10.
	struct NewcomerRules
	{
		int roundsBetweenChecks{ 0 };
		int chancePercent{ 0 };
		int limit{ 0 };
	};

	// - Handles all creature lifecycle and management
	class CreatureManager
	{
	private:
		NewcomerRules newcomerRules{};

		// A tile somewhere on the level a monster may come to, out of the
		// player's sight and reach, or nullopt when no room has one. Each room
		// is visited at most once from a random start, so this always returns.
		std::optional<Vector2D> find_spawn_position(GameContext& ctx);

	public:
		// Creature lifecycle
		void update_creatures(
			std::span<std::unique_ptr<Creature>> creatures,
			GameContext& ctx);
		void cleanup_dead_creatures(
			std::vector<std::unique_ptr<Creature>>& creatures);

		// Puts a creature on the level and on the clock, at the moment it
		// arrives. The one way a creature enters play: pushing onto
		// ctx.creatures directly leaves it standing at time zero, and the
		// schedule would then owe it every action since the game began.
		//
		// The save loader is the exception and builds its vector itself,
		// because a loaded creature already carries the place it had.
		//
		// Example:
		//   ctx.creatureManager->add_creature(
		//       MonsterCreator::create(pos, id, ctx),
		//       ctx);
		void add_creature(std::unique_ptr<Creature> creature, GameContext& ctx);

		// Reads the pace of newcomers. Throws when the file will not open, a
		// field is missing, or a value is not a whole number or could not be a
		// pace.
		//
		// Example:
		//   manager.load_newcomer_rules(Paths::ENCOUNTERS);
		//   manager.get_newcomer_rules().limit;   // -> 10
		void load_newcomer_rules(std::string_view path);

		[[nodiscard]] const NewcomerRules& get_newcomer_rules() const noexcept
		{
			return newcomerRules;
		}

		// Makes the check each due round owes, for the rounds run since
		// roundsBefore. Counted by rounds, so a player who acts twice in one
		// draws no more monsters than a player who acts once.
		//
		// Example, a check every 10 rounds and 12 rounds run:
		//   manager.check_for_newcomers(9, ctx);   // -> one check, round 10
		//   manager.check_for_newcomers(12, ctx);  // -> none owed
		void check_for_newcomers(int roundsBefore, GameContext& ctx);

		// Brings one monster to the level, unless the limit of living newcomers
		// is reached or no tile is fit. It never appears in the player's sight
		// or within SpawnUtils::MIN_ARRIVAL_STEPS steps of the player.
		void admit_newcomer(GameContext& ctx);

		// Queries
		Creature* get_actor_at_position(
			std::span<const std::unique_ptr<Creature>> creatures,
			Vector2D pos) const noexcept;
	};

} // namespace CppRL
