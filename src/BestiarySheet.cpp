// file: BestiarySheet.cpp
//
// The bestiary sheet's facing and frame choice. Usage and the sheet layout are
// in BestiarySheet.h.

#include <cassert>

#include "BestiarySheet.h"
#include "Facing.h"
#include "TileRef.h"
#include "UniqueId.h"

namespace CppRL
{
	namespace
	{
		// tools/monsters/render.py keys this many frames at this rate.
		constexpr int IDLE_FRAMES{ 16 };
		constexpr double IDLE_FRAMES_PER_SECOND{ 12.0 };
	} // namespace

	TileRef bestiary_cell(
		TileRef block,
		Facing facing,
		double seconds,
		UniqueId::IdType monsterId)
	{
		assert(
			block.col % IDLE_FRAMES == 0 && block.row % FACING_COUNT == 0 &&
			"bestiary_cell: the tile is not the corner of a block");

		const int frame = static_cast<int>(seconds * IDLE_FRAMES_PER_SECOND);
		const int phase = static_cast<int>(monsterId % IDLE_FRAMES);
		block.col += (frame + phase) % IDLE_FRAMES;
		block.row += facing.row();
		return block;
	}
} // namespace CppRL
