// file: FighterSprite.cpp
//
// Renderer::draw_fighter: the painted fighter sheets that
// tools/fighter/render.py exports, layered in drawing order with the
// adventurer sheet's accessories. Renderer::draw_adventurer calls it for a
// fighter's display tile; nothing else does.
//
// Example:
//   renderer.play_action(PlayerAction::MELEE, player.position, target);
//   renderer.draw_adventurer(player);
//   // -> the swing's first frame, 1.5 tiles wide around the player's tile
//
// The sheets:
//   FighterBody, FighterArms, FighterWeapons  96 px cells, banks of 8 facings
//   HumanFighter, HumanPlate and their Cast   128 px cells, the whole figure
//   HumanFighterHafted, HumanPlateHafted      96 px cells, axe and mace

#include <algorithm>

#include <raylib.h>

#include "AdventurerLayer.h"
#include "Creature.h"
#include "EquipmentSlot.h"
#include "Facing.h"
#include "Item.h"
#include "ItemClassification.h"
#include "PlayerMotion.h"
#include "Renderer.h"

namespace CppRL
{
	namespace
	{
		// Cell sizes: the layered sheets and the hafted human sheets, and the
		// whole-figure human sheets.
		constexpr float FIGHTER_CELL_PIXELS{ 96.0f };
		constexpr float HUMAN_CELL_PIXELS{ 128.0f };
		// Every swing, shot and cast has six frames.
		constexpr int ACTION_FRAMES{ 6 };
		// The first column of each action in the layered sheets; walking
		// takes columns 0 to 8.
		constexpr int MELEE_FIRST_COLUMN{ 9 };
		constexpr int SHOOT_FIRST_COLUMN{ 15 };
		constexpr int CAST_FIRST_COLUMN{ 21 };

		// FighterArms banks: what the hand holds, and in the shooting columns
		// what the back carries.
		constexpr int ARMS_SWORD_BANK{ 0 };
		constexpr int ARMS_SHIELD_BANK{ 1 };
		constexpr int ARMS_DAGGER_BANK{ 2 };
		constexpr int CARRIED_BOW_BANK{ 0 };
		constexpr int CARRIED_CROSSBOW_BANK{ 1 };
		constexpr int CARRIED_CLOAK_BANK{ 2 };
		// FighterWeapons banks.
		constexpr int WEAPONS_AXE_BANK{ 0 };
		constexpr int WEAPONS_MACE_BANK{ 1 };
		constexpr int WEAPONS_STAFF_BANK{ 2 };
		// FighterBody banks: metal armour, the rest, and the crossbow and
		// sling shots, whose columns start at these.
		constexpr int BODY_METAL_BANK{ 0 };
		constexpr int BODY_LEATHER_BANK{ 1 };
		constexpr int BODY_RANGED_BANK{ 2 };
		constexpr int CROSSBOW_FIRST_COLUMN{ 0 };
		constexpr int SLING_FIRST_COLUMN{ 12 };

		// Human sheet banks step by one for a right-hand item and by two for
		// a left-hand one; a stowed bow uses the second set of 15 columns.
		constexpr int HUMAN_RIGHT_HAND_BANK_STEP{ 1 };
		constexpr int HUMAN_LEFT_HAND_BANK_STEP{ 2 };
		constexpr int HUMAN_STOWED_BOW_COLUMNS{ 15 };
		// The cast sheet's bank with a shield, and the hafted sheets' mace
		// bank, which a shield steps on as it does elsewhere.
		constexpr int HUMAN_CAST_SHIELD_BANK{ 1 };
		constexpr int HAFTED_MACE_BANK{ 1 };
		// The bow shot's six poses sit two to a bank in the last two columns.
		constexpr int HUMAN_SHOOT_FIRST_COLUMN{ 30 };
		constexpr int HUMAN_SHOOT_POSES_PER_BANK{ 2 };

		constexpr Color UNTINTED{ 255, 255, 255, 255 };
		// The layered body's tint for mail, and for leather or nothing worn.
		constexpr Color MAIL_TINT{ 190, 202, 211, 255 };
		constexpr Color LEATHER_TINT{ 226, 176, 133, 255 };

		// A cell of cellPixels drawn around a figure's tile, at the scale of
		// the 64 pixel figure.
		//
		// Example:
		//   centred_cell({ 128, 64, 64, 64 }, 96.0f);
		//   // -> x 112, y 48, 96 by 96
		Rectangle centred_cell(Rectangle figureTile, float cellPixels)
		{
			const float scale = cellPixels / FIGURE_RENDER_PIXELS;
			const float inset = (scale - 1) * .5f;
			return Rectangle{
				figureTile.x - figureTile.width * inset,
				figureTile.y - figureTile.height * inset,
				figureTile.width * scale,
				figureTile.height * scale,
			};
		}
	} // namespace

	void Renderer::draw_fighter(
		const Creature& player,
		Rectangle destination,
		WalkFrame walk,
		double now) const
	{
		const Facing facing = motion.facing;
		const int frame = std::clamp(
			static_cast<int>(
				(now - motion.actionTime) * ACTION_FRAMES / motion.duration()),
			0,
			ACTION_FRAMES - 1);
		int column = walk.column();
		switch (motion.action)
		{
		case PlayerAction::IDLE:
			break;
		case PlayerAction::MELEE:
			column = MELEE_FIRST_COLUMN + frame;
			break;
		case PlayerAction::SHOOT:
			column = SHOOT_FIRST_COLUMN + frame;
			break;
		case PlayerAction::CAST:
			column = CAST_FIRST_COLUMN + frame;
			break;
		}

		// The cells leave room for a swing to reach past the tile.
		const Rectangle bounds = centred_cell(destination, FIGHTER_CELL_PIXELS);
		auto draw = [&](Texture2D texture,
						int bank,
						int sourcePose,
						Color tint,
						bool mirror)
		{
			const int row = mirror ? facing.mirrored().row() : facing.row();
			const int sourceColumn = mirror && !walk.is_standing() ?
				walk.mirrored().column() :
				sourcePose;
			const Rectangle source{
				sourceColumn * FIGHTER_CELL_PIXELS,
				(bank * FACING_COUNT + row) * FIGHTER_CELL_PIXELS,
				mirror ? -FIGHTER_CELL_PIXELS : FIGHTER_CELL_PIXELS,
				FIGHTER_CELL_PIXELS,
			};
			DrawTexturePro(texture, source, bounds, {}, 0, tint);
		};

		auto worn = [&](EquipmentSlot slot)
		{
			return player.get_equipped_item(slot);
		};
		// Keep the existing accessory layers on the same walk phase.
		auto accessory = [&](AdventurerLayer layer)
		{
			const Rectangle source =
				adventurer_cell(layer, walk.column(), facing.row());
			DrawTexturePro(adventurer, source, destination, {}, 0, UNTINTED);
		};
		const bool shooting = motion.action == PlayerAction::SHOOT;
		const bool casting = motion.action == PlayerAction::CAST;
		const Item* right = worn(EquipmentSlot::RIGHT_HAND);
		const Item* leftHand = worn(EquipmentSlot::LEFT_HAND);
		// Keep the layered poses for other weapons and dwarf sprites.
		const ArmorLook look = armor_look(worn(EquipmentSlot::BODY));
		const bool plate = look == ArmorLook::PLATE;
		const bool axe = right && right->itemClass == ItemClass::AXE &&
			right->itemKey != "great_axe";
		const bool mace = right && right->itemKey == "mace";
		const bool hafted = !shooting && !casting && (axe || mace);
		Texture2D human = plate ? humanPlate : humanFighter;
		if (casting)
		{
			human = plate ? plateCast : humanCast;
		}
		else if (hafted)
		{
			human = plate ? plateHafted : humanHafted;
		}
		const Item* missile = worn(EquipmentSlot::MISSILE_WEAPON);
		const bool bow = missile && missile->itemClass == ItemClass::BOW;
		const bool meleeKit =
			(!right || right->itemClass == ItemClass::SWORD || axe || mace) &&
			(!leftHand || leftHand->is_shield());
		const bool useHuman = human.id && player.get_display_tile().row == 0 &&
			(shooting ? bow : meleeKit);
		const bool rear = facing.shows_back();
		// The six unused shooting columns in FighterArms hold the back
		// equipment transformed about the same belt pivot as the strike.
		auto carry = [&](AdventurerLayer walkLayer, int strikeBank)
		{
			if (motion.action == PlayerAction::MELEE)
			{
				draw(
					fighterArms,
					strikeBank,
					SHOOT_FIRST_COLUMN + frame,
					UNTINTED,
					false);
			}
			else
			{
				accessory(walkLayer);
			}
		};
		auto back = [&]()
		{
			if (worn(EquipmentSlot::CLOAK))
			{
				carry(AdventurerLayer::CLOAK, CARRIED_CLOAK_BANK);
			}
			if (missile && !shooting)
			{
				if (bow && !useHuman)
				{
					carry(AdventurerLayer::BOW, CARRIED_BOW_BANK);
				}
				if (missile->itemClass == ItemClass::CROSSBOW)
				{
					carry(AdventurerLayer::CROSSBOW, CARRIED_CROSSBOW_BANK);
				}
			}
		};
		auto hand = [&](bool left)
		{
			const Item* item = left ? leftHand : right;
			if (useHuman || !item || shooting)
			{
				return;
			}
			if (item->is_shield())
			{
				draw(fighterArms, ARMS_SHIELD_BANK, column, UNTINTED, false);
				return;
			}
			if (casting)
			{
				return;
			}
			switch (item->itemClass)
			{
			case ItemClass::SWORD:
			case ItemClass::GREAT_SWORD:
				draw(fighterArms, ARMS_SWORD_BANK, column, UNTINTED, left);
				break;
			case ItemClass::DAGGER:
				draw(fighterArms, ARMS_DAGGER_BANK, column, UNTINTED, left);
				break;
			case ItemClass::AXE:
				draw(fighterWeapons, WEAPONS_AXE_BANK, column, UNTINTED, left);
				break;
			case ItemClass::MACE:
			case ItemClass::HAMMER:
				draw(fighterWeapons, WEAPONS_MACE_BANK, column, UNTINTED, left);
				break;
			case ItemClass::STAFF:
				draw(
					fighterWeapons,
					WEAPONS_STAFF_BANK,
					column,
					UNTINTED,
					left);
				break;
			default:
				break;
			}
		};

		// The near arm changes sides on a turn. Only a left-hand weapon
		// mirrors the right-hand sheet, never the complete character.
		const bool rightNear = facing.is_right_arm_near();
		const bool leftNear = facing.is_left_arm_near();
		if (!rear)
		{
			back();
		}
		if (!rightNear)
		{
			hand(false);
		}
		if (!leftNear)
		{
			hand(true);
		}

		const bool metal = look == ArmorLook::CHAIN || look == ArmorLook::PLATE;
		// Plate and bare skin are painted in their own colours.
		Color tint = UNTINTED;
		switch (look)
		{
		case ArmorLook::NONE:
		case ArmorLook::PLATE:
			break;
		case ArmorLook::CHAIN:
			tint = MAIL_TINT;
			break;
		case ArmorLook::LEATHER:
			tint = LEATHER_TINT;
			break;
		}
		// Blender renders the grip, string and arms together. A separate
		// foreground bow would cut through the back in the northern views.
		int bodyBank = metal ? BODY_METAL_BANK : BODY_LEATHER_BANK;
		if (shooting && missile && missile->itemClass != ItemClass::BOW)
		{
			const int first = missile->itemClass == ItemClass::SLING ?
				SLING_FIRST_COLUMN :
				CROSSBOW_FIRST_COLUMN;
			column = first + bodyBank * ACTION_FRAMES + frame;
			bodyBank = BODY_RANGED_BANK;
		}
		if (useHuman)
		{
			int bank = (right ? HUMAN_RIGHT_HAND_BANK_STEP : 0) +
				(leftHand ? HUMAN_LEFT_HAND_BANK_STEP : 0);
			int cell = column + (bow ? HUMAN_STOWED_BOW_COLUMNS : 0);
			if (shooting)
			{
				bank = frame / HUMAN_SHOOT_POSES_PER_BANK;
				cell = HUMAN_SHOOT_FIRST_COLUMN +
					frame % HUMAN_SHOOT_POSES_PER_BANK;
			}
			else if (casting)
			{
				// The casting hand is open. Only the shield and bow vary.
				bank = leftHand ? HUMAN_CAST_SHIELD_BANK : 0;
				cell = frame + (bow ? ACTION_FRAMES : 0);
			}
			else if (hafted)
			{
				bank = (mace ? HAFTED_MACE_BANK : 0) +
					(leftHand ? HUMAN_LEFT_HAND_BANK_STEP : 0);
			}
			const float size = hafted ? FIGHTER_CELL_PIXELS : HUMAN_CELL_PIXELS;
			const Rectangle source{
				cell * size,
				(bank * FACING_COUNT + facing.row()) * size,
				size,
				size,
			};
			DrawTexturePro(
				human,
				source,
				centred_cell(destination, size),
				{},
				0,
				UNTINTED);
		}
		else
		{
			draw(fighterBody, bodyBank, column, tint, false);
		}
		if (worn(EquipmentSlot::BOOTS))
		{
			accessory(AdventurerLayer::BOOTS);
		}
		if (!rear && worn(EquipmentSlot::GIRDLE))
		{
			accessory(AdventurerLayer::BELT);
		}
		if (!rear && worn(EquipmentSlot::NECK))
		{
			accessory(AdventurerLayer::AMULET);
		}
		if (worn(EquipmentSlot::HEAD))
		{
			accessory(AdventurerLayer::HELM);
		}
		if (rear)
		{
			back();
		}
		if (rightNear)
		{
			hand(false);
		}
		if (leftNear)
		{
			hand(true);
		}
		if (motion.action == PlayerAction::IDLE &&
			worn(EquipmentSlot::GAUNTLETS))
		{
			accessory(AdventurerLayer::GLOVES);
		}
	}
} // namespace CppRL
