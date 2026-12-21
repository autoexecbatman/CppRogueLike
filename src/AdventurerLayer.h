// file: AdventurerLayer.h
//
// The layered player sheet, DawnLike/Characters/Adventurer.png, and the armour
// rule both player renderers share. tools/heroes.py writes the sheet: 25
// layers, five to a block row, each with a standing pose and eight walking
// poses across, and eight facing rows down, in cells of 68 pixels.
//
// Example:
//   adventurer_cell(AdventurerLayer::CLOAK, 3, 5);
//   // -> x 2652, y 1428, 68 by 68: the cloak, third walk pose, facing row 5
//   armor_look(nullptr);   // -> ArmorLook::NONE, nothing worn
//   armor_look(fullPlate.get());   // -> ArmorLook::PLATE
#pragma once

#include <raylib.h>

namespace CppRL
{
	class Item;

	// A layer of the adventurer sheet, in tools/heroes.py's order.
	enum class AdventurerLayer
	{
		TUNIC,
		LEATHER,
		CHAIN,
		PLATE,
		ROBE,
		HOOD,
		HELM,
		SWORD,
		DAGGER,
		AXE,
		MACE,
		STAFF,
		SHIELD,
		BOW,
		CLOAK,
		HAMMER,
		CLUB,
		BUCKLER,
		COWL,
		COIF,
		BOOTS,
		GLOVES,
		BELT,
		AMULET,
		CROSSBOW
	};

	// How body armour is drawn.
	enum class ArmorLook
	{
		// Nothing worn: the class's own clothes.
		NONE,
		// Leather, studded leather and other soft armour.
		LEATHER,
		// Mail, and brigandine's riveted plates.
		CHAIN,
		// Every armour named plate.
		PLATE
	};

	// The source rectangle of one pose of one layer: column 0 stands and 1 to
	// 8 walk; facingRow is a Facing's row.
	//
	// Example:
	//   adventurer_cell(AdventurerLayer::TUNIC, 0, 0);
	//   // -> x 0, y 0, 68 by 68
	//   adventurer_cell(AdventurerLayer::CROSSBOW, 8, 7);
	//   // -> x 2992, y 2652, the sheet's last cell
	[[nodiscard]] Rectangle adventurer_cell(
		AdventurerLayer layer,
		int column,
		int facingRow);

	// How the armour in the body slot is drawn, from its key; null is
	// nothing worn.
	//
	// Example:
	//   armor_look(nullptr);   // -> ArmorLook::NONE
	//   armor_look(ringMail.get());   // -> ArmorLook::CHAIN
	//   armor_look(fieldPlate.get());   // -> ArmorLook::PLATE
	[[nodiscard]] ArmorLook armor_look(const Item* armor);
} // namespace CppRL
