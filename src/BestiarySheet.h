// file: BestiarySheet.h
//
// The cell a monster is drawn from. DawnLike/Characters/Bestiary.png is packed
// by tools/monsters/pack.py in 64-pixel cells, one block per monster: 16 idle
// frames across and 8 facings down, in Facing's row order. A monster's record
// in monsters.json names its block's top-left cell; this adds the facing and
// the frame.
//
// Example:
//   const TileRef bat{ TileSheet::SHEET_BESTIARY, 16, 8 };
//   bestiary_cell(bat, Facing{}, 0.0, 0);
//   // -> col 16, row 8: south, the first frame
//   bestiary_cell(bat, facing_toward({ 3, 0 }), 0.5, 1);
//   // -> col 23, row 10: east, frame 6 and one more for id 1
#pragma once

#include "Facing.h"
#include "TileRef.h"
#include "UniqueId.h"

namespace CppRL
{
	// The cell of a monster's block for a facing at a time. The id shifts the
	// idle cycle, so monsters side by side are out of step, and a monster
	// keeps its place in the cycle when it moves.
	// The block must start on a multiple of 16 columns and 8 rows.
	//
	// Example:
	//   const TileRef block{ TileSheet::SHEET_BESTIARY, 0, 0 };
	//   bestiary_cell(block, Facing{ 4 }, 0.0, 17);   // -> col 1, row 4
	//   const TileRef inside{ TileSheet::SHEET_BESTIARY, 3, 0 };
	//   bestiary_cell(inside, Facing{}, 0.0, 0);
	//   // asserts: column 3 is inside a block
	[[nodiscard]] TileRef bestiary_cell(
		TileRef block,
		Facing facing,
		double seconds,
		UniqueId::IdType monsterId);
} // namespace CppRL
