// file: FighterSheet.cpp
//
// The fighter sheets' layout, copied from tools/fighter/export_human.py, and
// the choice of a cell. Usage and the contracts are in FighterSheet.h.

#include <cassert>
#include <optional>
#include <string>
#include <variant>

#include <raylib.h>

#include "Facing.h"
#include "FighterSheet.h"
#include "Item.h"
#include "ItemClassification.h"
#include "Pickable.h"
#include "PlayerMotion.h"

namespace CppRL
{
	namespace
	{
		// The cells: wide ones leave room for a long weapon.
		constexpr float WIDE_CELL_PIXELS{ 128.0f };
		constexpr float NARROW_CELL_PIXELS{ 96.0f };

		// Standing and eight walking columns come before the strike.
		constexpr int STRIKE_FIRST_COLUMN{ 9 };
		// The same columns again, with a bow on the back.
		constexpr int STOWED_BOW_COLUMNS{ 15 };

		// SWORDS adds one to the bank for a sword and two for a shield.
		constexpr int SWORD_BANK{ 1 };
		constexpr int SWORDS_SHIELD_BANKS{ 2 };
		// The bow shot's six frames sit two to a bank in the last columns.
		constexpr int BOW_SHOT_FIRST_COLUMN{ 30 };
		constexpr int BOW_SHOT_FRAMES_PER_BANK{ 2 };

		// HAFTED and SIDE_ARMS: two weapons, then both again with a shield.
		constexpr int AXE_BANK{ 0 };
		constexpr int MACE_BANK{ 1 };
		constexpr int HAMMER_BANK{ 0 };
		constexpr int DAGGER_BANK{ 1 };
		constexpr int ONE_HANDED_SHIELD_BANKS{ 2 };

		constexpr int STAFF_BANK{ 0 };
		constexpr int GREAT_SWORD_BANK{ 1 };
		constexpr int GREAT_AXE_BANK{ 2 };
		constexpr int SHOT_BANK{ 3 };
		constexpr int CROSSBOW_FIRST_COLUMN{ 0 };
		constexpr int SLING_FIRST_COLUMN{ 6 };

		constexpr int CAST_SHIELD_BANK{ 1 };

		constexpr int OFF_HAND_SWORD_BANK{ 0 };
		constexpr int OFF_HAND_AXE_BANK{ 1 };
		constexpr int OFF_HAND_MACE_BANK{ 2 };
		constexpr int OFF_HAND_DAGGER_BANK{ 3 };

		// A bank of a sheet, before the pose picks its column.
		struct SheetBank
		{
			FighterSheet sheet{ FighterSheet::SWORDS };
			int bank{ 0 };
		};

		// An item's class; an empty slot is UNKNOWN.
		//
		// Example:
		//   class_of(longSword);   // -> ItemClass::SWORD
		//   class_of(nullptr);     // -> ItemClass::UNKNOWN
		ItemClass class_of(const Item* item)
		{
			return item ? item->itemClass : ItemClass::UNKNOWN;
		}

		// A great axe shares its class with the hand axe; its grip differs.
		//
		// Example:
		//   is_held_in_both_hands(greatAxe);   // -> true
		//   is_held_in_both_hands(handAxe);    // -> false
		bool is_held_in_both_hands(const Item& item)
		{
			assert(
				item.behavior.has_value() &&
				"fighter_cell: a held weapon has no behavior");
			const Weapon* weapon = std::get_if<Weapon>(&*item.behavior);
			return weapon && weapon->is_two_handed();
		}

		// Where a right hand's weapon is drawn standing, walking and
		// striking. A two-handed weapon ignores the shield.
		//
		// Example:
		//   held_weapon_bank(mace, true);       // -> HAFTED, bank 3
		//   held_weapon_bank(nullptr, false);   // -> SWORDS, bank 0
		SheetBank held_weapon_bank(const Item* rightHand, bool hasShield)
		{
			const int swordsShield = hasShield ? SWORDS_SHIELD_BANKS : 0;
			const int shield = hasShield ? ONE_HANDED_SHIELD_BANKS : 0;
			switch (class_of(rightHand))
			{
			case ItemClass::SWORD:
				return { FighterSheet::SWORDS, SWORD_BANK + swordsShield };
			case ItemClass::AXE:
				if (is_held_in_both_hands(*rightHand))
				{
					return { FighterSheet::TWO_HANDED, GREAT_AXE_BANK };
				}
				return { FighterSheet::HAFTED, AXE_BANK + shield };
			case ItemClass::MACE:
				return { FighterSheet::HAFTED, MACE_BANK + shield };
			case ItemClass::HAMMER:
				return { FighterSheet::SIDE_ARMS, HAMMER_BANK + shield };
			case ItemClass::DAGGER:
				return { FighterSheet::SIDE_ARMS, DAGGER_BANK + shield };
			case ItemClass::STAFF:
				return { FighterSheet::TWO_HANDED, STAFF_BANK };
			case ItemClass::GREAT_SWORD:
				return { FighterSheet::TWO_HANDED, GREAT_SWORD_BANK };
			default:
				return { FighterSheet::SWORDS, swordsShield };
			}
		}

		// The cell at a column of a bank, on the facing's row.
		//
		// Example:
		//   cut({ FighterSheet::HAFTED, 1 }, 2, Facing{ 3 });
		//   // -> HAFTED, x 192, y 1056, 96 by 96
		FighterCell cut(SheetBank place, int column, Facing facing)
		{
			const bool isWide = place.sheet == FighterSheet::SWORDS ||
				place.sheet == FighterSheet::CAST ||
				place.sheet == FighterSheet::TWO_HANDED;
			const float cell = isWide ? WIDE_CELL_PIXELS : NARROW_CELL_PIXELS;
			return {
				place.sheet,
				Rectangle{
					column * cell,
					(place.bank * FACING_COUNT + facing.row()) * cell,
					cell,
					cell,
				},
			};
		}

		// The column of a standing, walking or striking pose.
		//
		// Example, on the third strike frame:
		//   melee_column(moment);   // -> 11
		int melee_column(const FighterMoment& moment)
		{
			return moment.action == PlayerAction::MELEE ?
				STRIKE_FIRST_COLUMN + moment.actionFrame :
				moment.walk.column();
		}
	} // namespace

	FighterCell fighter_cell(const FighterKit& kit, const FighterMoment& moment)
	{
		assert(
			moment.actionFrame >= 0 &&
			moment.actionFrame < FIGHTER_ACTION_FRAMES &&
			"fighter_cell: no such action frame");

		const int frame = moment.actionFrame;
		const ItemClass missile = class_of(kit.missile);
		const bool hasBow = missile == ItemClass::BOW;
		const bool hasShield = kit.leftHand && kit.leftHand->is_shield();

		if (moment.action == PlayerAction::SHOOT)
		{
			switch (missile)
			{
			case ItemClass::BOW:
				return cut(
					{ FighterSheet::SWORDS, frame / BOW_SHOT_FRAMES_PER_BANK },
					BOW_SHOT_FIRST_COLUMN + frame % BOW_SHOT_FRAMES_PER_BANK,
					moment.facing);
			case ItemClass::CROSSBOW:
				return cut(
					{ FighterSheet::TWO_HANDED, SHOT_BANK },
					CROSSBOW_FIRST_COLUMN + frame,
					moment.facing);
			case ItemClass::SLING:
				return cut(
					{ FighterSheet::TWO_HANDED, SHOT_BANK },
					SLING_FIRST_COLUMN + frame,
					moment.facing);
			default:
				break;
			}
		}
		if (moment.action == PlayerAction::CAST)
		{
			return cut(
				{ FighterSheet::CAST, hasShield ? CAST_SHIELD_BANK : 0 },
				frame + (hasBow ? FIGHTER_ACTION_FRAMES : 0),
				moment.facing);
		}
		return cut(
			held_weapon_bank(kit.rightHand, hasShield),
			melee_column(moment) + (hasBow ? STOWED_BOW_COLUMNS : 0),
			moment.facing);
	}

	std::optional<FighterCell> fighter_off_hand_cell(
		const FighterKit& kit,
		const FighterMoment& moment)
	{
		assert(
			moment.actionFrame >= 0 &&
			moment.actionFrame < FIGHTER_ACTION_FRAMES &&
			"fighter_off_hand_cell: no such action frame");

		if (moment.action == PlayerAction::SHOOT ||
			moment.action == PlayerAction::CAST)
		{
			return std::nullopt;
		}

		int bank{ 0 };
		switch (class_of(kit.leftHand))
		{
		case ItemClass::SWORD:
			bank = OFF_HAND_SWORD_BANK;
			break;
		case ItemClass::AXE:
			bank = OFF_HAND_AXE_BANK;
			break;
		case ItemClass::MACE:
		case ItemClass::HAMMER:
			bank = OFF_HAND_MACE_BANK;
			break;
		case ItemClass::DAGGER:
			bank = OFF_HAND_DAGGER_BANK;
			break;
		default:
			return std::nullopt;
		}
		return cut(
			{ FighterSheet::OFF_HAND, bank },
			melee_column(moment),
			moment.facing);
	}

	std::string fighter_sheet_file(FighterSheet sheet, bool isPlate)
	{
		const std::string figure = isPlate ? "HumanPlate" : "HumanFighter";
		switch (sheet)
		{
		case FighterSheet::SWORDS:
			return figure + ".png";
		case FighterSheet::CAST:
			return figure + "Cast.png";
		case FighterSheet::HAFTED:
			return figure + "Hafted.png";
		case FighterSheet::SIDE_ARMS:
			return figure + "SideArms.png";
		case FighterSheet::TWO_HANDED:
			return figure + "TwoHanded.png";
		case FighterSheet::OFF_HAND:
			return figure + "OffHand.png";
		case FighterSheet::COUNT:
			break;
		}
		assert(false && "fighter_sheet_file: COUNT names no sheet");
		return {};
	}
} // namespace CppRL
