#pragma once

#include <memory>
#include <optional>
#include <span>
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

	// - Handles all creature lifecycle and management
	class CreatureManager
	{
	private:
		int maxCreatures{ 10 };
		int spawnRate{ 2 };

		// Helper methods
		bool can_spawn_creature(
			std::span<const std::unique_ptr<Creature>> creatures,
			int max_creatures) const noexcept;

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

		// Brings one monster to the level every spawnRate rounds while there is
		// room for it under maxCreatures. It never appears in the player's
		// sight or within SpawnUtils::MIN_ARRIVAL_STEPS steps of the player.
		void spawn_creatures(GameContext& ctx);

		// Queries
		Creature* get_actor_at_position(
			std::span<const std::unique_ptr<Creature>> creatures,
			Vector2D pos) const noexcept;
	};

} // namespace CppRL
