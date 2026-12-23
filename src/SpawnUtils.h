#pragma once

#include <optional>

#include "DungeonRoom.h"
#include "Vector2D.h"

namespace CppRL
{

	struct GameContext;

	// Centralized spatial placement utilities. All "find a free tile"
	// operations route through here - eliminates duplicated random-sampling
	// logic scattered across Pickable, SpellSystem, CreatureManager, etc.
	namespace SpawnUtils
	{
		// The fewest steps between the player and a monster that comes to the
		// level in play: past the widest sight, Vision::TORCH_SIGHT_RADIUS, so
		// a newcomer is seen on its way. A monster that swims or flies may
		// have a shorter way than the player.
		inline constexpr int MIN_ARRIVAL_STEPS = 10;

		// A random floor tile inside the map's margin that a creature can be
		// put on, or nullopt when the level has none; the tiles are enumerated,
		// so a full level answers nothing.
		std::optional<Vector2D> find_random_floor_tile(GameContext& ctx);

		// A random tile of the room a creature can be put on: walkable,
		// unoccupied, free of decoration and dry. Answers nullopt when the room
		// has none, which is exact rather than a search giving up.
		std::optional<Vector2D> find_random_room_position(
			const DungeonRoom& room,
			GameContext& ctx);

		// A random tile of the room a monster may come to while the level is in
		// play: one find_random_room_position could answer, out of the player's
		// sight and at least MIN_ARRIVAL_STEPS steps' walk from the player. A
		// tile with no way to the player is far enough. Answers nullopt when
		// the room has none.
		//
		// Example, the player at the left end of a corridor sixteen long:
		//   find_random_arrival_position(corridor, ctx); // -> 10 to 15 along
		//   find_random_arrival_position(playersCell, ctx); // -> nullopt
		std::optional<Vector2D> find_random_arrival_position(
			const DungeonRoom& room,
			GameContext& ctx);
	} // namespace SpawnUtils

} // namespace CppRL
