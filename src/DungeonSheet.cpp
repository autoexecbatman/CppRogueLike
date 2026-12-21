// file: DungeonSheet.cpp
//
// The dungeon sheet's variant and frame choice. Usage and the sheet layout are
// in DungeonSheet.h.

#include "DungeonSheet.h"

#include <cassert>

#include "TileRef.h"
#include "Vector2D.h"

namespace CppRL
{
	namespace
	{
		// tools/dungeon/generate.py's layout, in 64-pixel cells.
		constexpr int FLOOR_FIRST_ROW{ 3 };
		constexpr int CORRIDOR_ROW{ 6 };
		constexpr int WATER_FIRST_ROW{ 7 };
		constexpr int WALL_COLUMNS{ 6 };
		constexpr unsigned int WALL_SETS{ 2 };
		constexpr int FLOOR_COLUMNS{ 3 };
		constexpr unsigned int FLOOR_SETS{ 5 };
		constexpr unsigned int CORRIDOR_VARIANTS{ 16 };
		constexpr int SHORELINE_MASKS{ 16 };
		constexpr int WAVE_FRAMES{ 16 };
		constexpr double WAVE_FRAMES_PER_SECOND{ 8.0 };

		// Large odd multipliers and shifts that scatter neighbouring cells.
		constexpr unsigned int COLUMN_SCATTER{ 73856093U };
		constexpr unsigned int ROW_SCATTER{ 19349663U };
		constexpr unsigned int MIX_MULTIPLIER{ 2654435761U };
		constexpr unsigned int FIRST_FOLD_BITS{ 13 };
		constexpr unsigned int SECOND_FOLD_BITS{ 16 };

		// A fixed pseudo-random number for a world cell.
		//
		// Example:
		//   cell_pattern(Vector2D{ 0, 0 });   // -> 0
		//   cell_pattern(Vector2D{ 4, 0 }) % 2;   // -> 1, the second set
		unsigned int cell_pattern(Vector2D worldPos)
		{
			const unsigned int pattern =
				(static_cast<unsigned int>(worldPos.x) * COLUMN_SCATTER) ^
				(static_cast<unsigned int>(worldPos.y) * ROW_SCATTER);
			const unsigned int mixed =
				(pattern ^ (pattern >> FIRST_FOLD_BITS)) * MIX_MULTIPLIER;
			return mixed ^ (mixed >> SECOND_FOLD_BITS);
		}

		// The column within a strip of sets, the set picked by the pattern.
		//
		// Example:
		//   column_in_set(4, 6, 2, 1);   // -> 10: column 4 of the second set
		int column_in_set(
			int col,
			int setColumns,
			unsigned int setCount,
			unsigned int pattern)
		{
			return col % setColumns +
				setColumns * static_cast<int>(pattern % setCount);
		}
	} // namespace

	TileRef dungeon_cell(TileRef tile, Vector2D worldPos, double seconds)
	{
		const unsigned int pattern = cell_pattern(worldPos);
		if (tile.row < FLOOR_FIRST_ROW)
		{
			tile.col =
				column_in_set(tile.col, WALL_COLUMNS, WALL_SETS, pattern);
			return tile;
		}
		if (tile.row < CORRIDOR_ROW)
		{
			tile.col =
				column_in_set(tile.col, FLOOR_COLUMNS, FLOOR_SETS, pattern);
			return tile;
		}
		if (tile.row == CORRIDOR_ROW)
		{
			tile.col = static_cast<int>(pattern % CORRIDOR_VARIANTS);
			return tile;
		}

		// Every water cell shows the same frame, so the wave runs across seams.
		tile.col =
			static_cast<int>(seconds * WAVE_FRAMES_PER_SECOND) % WAVE_FRAMES;
		assert(
			tile.row < WATER_FIRST_ROW + SHORELINE_MASKS &&
			"dungeon_cell: water past its last shoreline mask");
		// Odd cells draw the other quarters of the 128-pixel wave.
		tile.col += WAVE_FRAMES * (worldPos.x & 1);
		tile.row += SHORELINE_MASKS * (worldPos.y & 1);
		return tile;
	}
} // namespace CppRL
