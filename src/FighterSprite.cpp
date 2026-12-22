// file: FighterSprite.cpp
//
// Renderer::draw_fighter: the rendered figure that FighterSheet.h picks, with
// the adventurer sheet's accessories in drawing order around it.
// Renderer::draw_adventurer calls it for a fighter's display tile; nothing
// else does. A dwarf is the same figure in a shorter tile.
//
// Example:
//   renderer.play_action(PlayerAction::MELEE, player.position, target);
//   renderer.draw_adventurer(player);
//   // -> the swing's first frame, reaching past the player's tile

#include <algorithm>
#include <optional>

#include <raylib.h>

#include "AdventurerLayer.h"
#include "Creature.h"
#include "EquipmentSlot.h"
#include "FighterSheet.h"
#include "Item.h"
#include "ItemClassification.h"
#include "PlayerMotion.h"
#include "Renderer.h"

namespace CppRL
{
	namespace
	{
		constexpr Color UNTINTED{ 255, 255, 255, 255 };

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
		const int frame = std::clamp(
			static_cast<int>(
				(now - motion.actionTime) * FIGHTER_ACTION_FRAMES /
				motion.duration()),
			0,
			FIGHTER_ACTION_FRAMES - 1);
		const FighterMoment moment{ motion.action, frame, walk, motion.facing };

		auto worn = [&](EquipmentSlot slot)
		{
			return player.get_equipped_item(slot);
		};
		const FighterKit kit{
			worn(EquipmentSlot::RIGHT_HAND),
			worn(EquipmentSlot::LEFT_HAND),
			worn(EquipmentSlot::MISSILE_WEAPON),
		};
		const bool isPlate =
			armor_look(worn(EquipmentSlot::BODY)) == ArmorLook::PLATE;

		auto draw_cell = [&](const FighterCell& cell)
		{
			DrawTexturePro(
				fighter_texture(cell.sheet, isPlate),
				cell.source,
				centred_cell(destination, cell.source.width),
				{},
				0,
				UNTINTED);
		};
		// The accessories come from the walk, whatever the arms are doing.
		auto accessory = [&](AdventurerLayer layer)
		{
			const Rectangle source =
				adventurer_cell(layer, walk.column(), motion.facing.row());
			DrawTexturePro(adventurer, source, destination, {}, 0, UNTINTED);
		};
		// The figure's sheets already hold a bow on the back.
		auto back = [&]()
		{
			if (worn(EquipmentSlot::CLOAK))
			{
				accessory(AdventurerLayer::CLOAK);
			}
			if (motion.action != PlayerAction::SHOOT && kit.missile &&
				kit.missile->itemClass == ItemClass::CROSSBOW)
			{
				accessory(AdventurerLayer::CROSSBOW);
			}
		};

		const bool isRear = motion.facing.shows_back();
		if (!isRear)
		{
			back();
		}
		draw_cell(fighter_cell(kit, moment));
		if (worn(EquipmentSlot::BOOTS))
		{
			accessory(AdventurerLayer::BOOTS);
		}
		if (!isRear && worn(EquipmentSlot::GIRDLE))
		{
			accessory(AdventurerLayer::BELT);
		}
		if (!isRear && worn(EquipmentSlot::NECK))
		{
			accessory(AdventurerLayer::AMULET);
		}
		if (worn(EquipmentSlot::HEAD))
		{
			accessory(AdventurerLayer::HELM);
		}
		if (isRear)
		{
			back();
		}
		if (const std::optional<FighterCell> offHand =
				fighter_off_hand_cell(kit, moment))
		{
			draw_cell(*offHand);
		}
		if (motion.action == PlayerAction::IDLE &&
			worn(EquipmentSlot::GAUNTLETS))
		{
			accessory(AdventurerLayer::GLOVES);
		}
	}
} // namespace CppRL
