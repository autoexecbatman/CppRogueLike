// file: DungeonSheet.h
//
// The cell a dungeon tile is drawn from. DawnLike/Objects/Dungeon.png is drawn
// by tools/dungeon/generate.py in 64-pixel cells: walls in rows 0-2 as two sets
// of six columns, floor in rows 3-5 as five sets of three, the corridor in row
// 6 as 16 variants, and water from row 7, one row per shoreline mask and one
// column per wave frame. Water fills a 128-pixel wave across four cells, so a
// cell with an odd column or row draws 16 columns right or 16 rows down.
// tile_config.json names the plain cell; this picks the variant and the frame.
//
// Example:
//   const TileRef junction{ TileSheet::SHEET_DUNGEON, 4, 1 };
//   dungeon_cell(junction, Vector2D{ 0, 0 }, 0.0);
//   // -> col 4, row 1: the four-way wall junction, first set
//   dungeon_cell(junction, Vector2D{ 4, 0 }, 0.0);
//   // -> col 10, row 1: the same junction from the second set
//   const TileRef shore{ TileSheet::SHEET_DUNGEON, 0, 12 };
//   dungeon_cell(shore, Vector2D{ 3, 2 }, 1.0);
//   // -> col 24, row 12: shoreline mask 5, frame 8, the right-hand quadrant
#pragma once

#include "TileRef.h"
#include "Vector2D.h"

namespace CppRL
{
	// The cell a dungeon sheet tile at a world position draws at a time.
	// Stone picks its variant from the position, so a tile looks the same on
	// every frame; water picks its frame from the clock, so every water cell
	// moves together and the wave stays continuous across cells.
	// Water must sit on rows 7-22, the plain cell plus its shoreline mask.
	//
	// Example:
	//   const TileRef corridor{ TileSheet::SHEET_DUNGEON, 0, 6 };
	//   dungeon_cell(corridor, Vector2D{ 0, 0 }, 0.0);   // -> col 0, row 6
	//   const TileRef pool{ TileSheet::SHEET_DUNGEON, 0, 7 };
	//   dungeon_cell(pool, Vector2D{ 0, 1 }, 0.25);
	//   // -> col 2, row 23: isolated pool, frame 2, the lower quadrant
	[[nodiscard]] TileRef dungeon_cell(
		TileRef tile,
		Vector2D worldPos,
		double seconds);
} // namespace CppRL
