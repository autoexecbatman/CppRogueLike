// file: FighterSheet.h
//
// Which cell of which sheet draws the fighter. tools/fighter/export_human.py
// renders six sheets for the padded coat and six for plate mail, laid out the
// same way: banks of eight facing rows, one bank for each set of held gear.
// Nothing here draws; Renderer::draw_fighter does, from these answers.
//
// Example:
//   const FighterKit kit{ .rightHand = &longSword };
//   const FighterMoment moment{ PlayerAction::MELEE, 2, {}, Facing{ 2 } };
//   fighter_cell(kit, moment);
//   // -> SWORDS, x 1408, y 1280, 128 by 128: the third strike frame, east
//   fighter_off_hand_cell(kit, moment);         // -> nothing in the left hand
//   fighter_sheet_file(FighterSheet::CAST, true);   // -> "HumanPlateCast.png"
#pragma once

#include <optional>
#include <string>

#include <raylib.h>

#include "Facing.h"
#include "PlayerMotion.h"

namespace CppRL
{
	class Item;

	// Frames in every strike, shot and cast.
	inline constexpr int FIGHTER_ACTION_FRAMES{ 6 };

	// The sheets, in export_human.py's order.
	enum class FighterSheet
	{
		// Empty hands, a sword and a shield, and the bow shot.
		SWORDS,
		// The spell release.
		CAST,
		// A one-handed axe or mace.
		HAFTED,
		// A hammer or dagger.
		SIDE_ARMS,
		// A staff, great sword or great axe, and the crossbow and sling shots.
		TWO_HANDED,
		// The left hand's weapon alone, drawn over the figure.
		OFF_HAND,

		// How many sheets there are; names no sheet.
		COUNT,
	};

	// The sheets for one armour.
	inline constexpr std::size_t FIGHTER_SHEET_COUNT{ static_cast<std::size_t>(
		FighterSheet::COUNT) };

	// What the fighter holds and carries; null is nothing there.
	struct FighterKit
	{
		const Item* rightHand{ nullptr };
		const Item* leftHand{ nullptr };
		const Item* missile{ nullptr };
	};

	// What the figure is doing when it is drawn. actionFrame is 0 to 5 and
	// counts only during an action; walk counts only without one.
	struct FighterMoment
	{
		PlayerAction action{ PlayerAction::IDLE };
		int actionFrame{ 0 };
		WalkFrame walk{};
		Facing facing{};
	};

	// One picture to draw: a sheet and the square cut from it.
	struct FighterCell
	{
		FighterSheet sheet{ FighterSheet::SWORDS };
		Rectangle source{};
	};

	// The whole figure, with the right hand's weapon, any shield, and a bow on
	// the back. A thing in the right hand that no sheet shows draws as an
	// empty hand, and a shot with no missile weapon as standing.
	//
	// Example:
	//   fighter_cell(FighterKit{}, FighterMoment{});
	//   // -> SWORDS, x 0, y 0, 128 by 128: standing, empty-handed, south
	//   FighterMoment late{};
	//   late.action = PlayerAction::CAST;
	//   late.actionFrame = 6;
	//   fighter_cell(FighterKit{}, late);   // asserts: frame 6 of 0 to 5
	[[nodiscard]] FighterCell fighter_cell(
		const FighterKit& kit,
		const FighterMoment& moment);

	// The left hand's weapon, to draw over the figure; nothing for an empty
	// hand or a shield, and nothing during a shot or a cast.
	//
	// Example:
	//   const FighterKit kit{ .rightHand = &longSword, .leftHand = &dagger };
	//   fighter_off_hand_cell(kit, FighterMoment{})->source;
	//   // -> x 0, y 2304, 96 by 96: the fourth bank
	//   fighter_off_hand_cell(FighterKit{}, FighterMoment{});   // -> nullopt
	[[nodiscard]] std::optional<FighterCell> fighter_off_hand_cell(
		const FighterKit& kit,
		const FighterMoment& moment);

	// A sheet's file under DawnLike/Characters.
	//
	// Example:
	//   fighter_sheet_file(FighterSheet::SWORDS, false);
	//   // -> "HumanFighter.png"
	//   fighter_sheet_file(FighterSheet::OFF_HAND, true);
	//   // -> "HumanPlateOffHand.png"
	//   fighter_sheet_file(FighterSheet::COUNT, true);   // asserts: no sheet
	[[nodiscard]] std::string fighter_sheet_file(
		FighterSheet sheet,
		bool isPlate);
} // namespace CppRL
