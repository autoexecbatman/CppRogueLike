#pragma once

// file: ItemRow.h
//
// One item as a row of a list: its name, what it does, its worth and its
// weight, each in a column of its own. The two numbers end at one line, so a
// player can compare them down the list.
//
// Usage. A list asks each item for its row, all rows together for the columns,
// and then draws row by row:
//
//   std::vector<ItemRow> rows{};
//   for (const Item* item : items)
//   {
//       rows.push_back(item_row(*item));
//   }
//   const ItemColumns columns = item_columns(renderer, rows, 100, 1216);
//   draw_item_row(renderer, rows[0], columns, 160, ColorPairId::WHITE_BLACK);
//
// Below the list, item_summary says about the chosen item what its row has no
// room for:
//
//   item_summary(*item);   // -> "Keen dagger of Power  Hit +1 Dmg +1"
//
// draw_item_row draws into the frame that is open, between
// Renderer::begin_frame and Renderer::end_frame. item_columns only
// calculates, but it measures text, so the renderer needs its fonts.

#include <span>
#include <string>

#include "Colors.h"

namespace CppRL
{

	class Item;
	class Renderer;

	// What a row says about an item, one text for each column. A text is
	// empty when there is nothing to say.
	struct ItemRow
	{
		std::string name{};
		std::string stats{};
		std::string worth{};
		std::string weight{};
	};

	// Where the columns of a list stand, in pixels across the window. The
	// name and the stats begin where theirs does; the worth and the weight
	// end there.
	struct ItemColumns
	{
		int nameLeft{ 0 };
		int nameWidth{ 0 };
		int statsLeft{ 0 };
		int worthRight{ 0 };
		int weightRight{ 0 };
	};

	// The four texts of an item's row. A weight is always given, zero
	// included; a worth only when there is one.
	//
	// Example:
	//   item_row(plateMail);
	//   // -> "plate mail", "[AC -7]", "400 gp", "50 lb"
	//   item_row(gauntletsOfDexterity);
	//   // -> "gauntlets of dexterity", "", "2000 gp", "1 lb"
	[[nodiscard]] ItemRow item_row(const Item& item);

	// An item's whole name, and after it what its enhancement adds to hit, to
	// damage and to armor class, and what an amulet, gauntlets or a girdle add
	// to the abilities.
	//
	// Example:
	//   item_summary(gauntletsOfDexterity);
	//   // -> "gauntlets of dexterity  DEX +2"
	//   item_summary(club);   // -> "club"
	[[nodiscard]] std::string item_summary(const Item& item);

	// Places the columns between left and right. The last three are as wide as
	// the widest text of these rows, and the name has what is left.
	//
	// Example, for one row of plate mail, whose stats take 86 pixels, its
	// worth 88 and its weight 63:
	//   item_columns(renderer, rows, 100, 1216);
	//   // -> the name at 100, 807 wide; the stats at 931
	//   // -> the worth ends at 1129, the weight at 1216
	[[nodiscard]] ItemColumns item_columns(
		const Renderer& renderer,
		std::span<const ItemRow> rows,
		int left,
		int right);

	// Draws a row's texts in their columns, textY pixels down the window. A
	// name with more letters than its column has room for ends in three dots.
	void draw_item_row(
		const Renderer& renderer,
		const ItemRow& row,
		const ItemColumns& columns,
		int textY,
		ColorPairId colorPair);

	// end of file: ItemRow.h

} // namespace CppRL
