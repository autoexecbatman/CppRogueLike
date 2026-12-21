// file: AdventurerLayer.cpp
//
// The adventurer sheet's cell layout and the armour rule; see
// AdventurerLayer.h.

#include <string_view>

#include <raylib.h>

#include "AdventurerLayer.h"
#include "Facing.h"
#include "Item.h"

namespace CppRL
{
	namespace
	{
		// tools/heroes.py's cell: a 64 pixel figure and two pixels around it.
		constexpr float CELL_PIXELS{ 68.0f };
		// A standing pose and eight walking poses.
		constexpr int POSES_PER_LAYER{ 9 };
		// Layers side by side in one block row of the sheet.
		constexpr int LAYERS_PER_BLOCK_ROW{ 5 };
	} // namespace

	Rectangle adventurer_cell(AdventurerLayer layer, int column, int facingRow)
	{
		const int layerIndex = static_cast<int>(layer);
		const int cellColumn =
			(layerIndex % LAYERS_PER_BLOCK_ROW) * POSES_PER_LAYER + column;
		const int cellRow =
			(layerIndex / LAYERS_PER_BLOCK_ROW) * FACING_COUNT + facingRow;
		return Rectangle{
			cellColumn * CELL_PIXELS,
			cellRow * CELL_PIXELS,
			CELL_PIXELS,
			CELL_PIXELS,
		};
	}

	ArmorLook armor_look(const Item* armor)
	{
		if (!armor)
		{
			return ArmorLook::NONE;
		}
		// Read from the key until items.json says how each piece looks.
		const std::string_view key = armor->itemKey;
		if (key.find("plate") != std::string_view::npos)
		{
			return ArmorLook::PLATE;
		}
		if (key.ends_with("_mail") || key == "brigandine")
		{
			return ArmorLook::CHAIN;
		}
		return ArmorLook::LEATHER;
	}
} // namespace CppRL
