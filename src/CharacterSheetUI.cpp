// CharacterSheetUI.cpp - Handles character sheet display
#include <array>
#include <cassert>
#include <format>
#include <string>

#include "AttackKind.h"
#include "AttackStrength.h"
#include "CharacterSheetUI.h"
#include "Colors.h"
#include "Creature.h"
#include "CreatureClass.h"
#include "DataManager.h"
#include "DexterityAttributes.h"
#include "EquipmentSlot.h"
#include "GameContext.h"
#include "HungerSystem.h"
#include "InputSystem.h"
#include "ItemEnhancements.h"
#include "KeyHints.h"
#include "LevelUpSystem.h"
#include "PanelDrawing.h"
#include "Player.h"
#include "Renderer.h"
#include "WeaponDamageRegistry.h"

namespace CppRL
{

	// =========================================================================
	// Private helpers - not visible outside this translation unit.
	// =========================================================================

	namespace
	{
		constexpr std::array HINTS{
			KeyHint{ KeyName::ESCAPE_OR_SPACE, "close" },
		};
		// How many lines the sheet's sections write together.
		constexpr int LINE_COUNT = 14;

		// Strength as the sheet shows it: 18/76, 18/00 for a percentile of 100,
		// a plain score otherwise.
		//
		// Example:
		//   strength_text(player);   // -> "18/76", "18/00" or "17"
		std::string strength_text(const Player& player)
		{
			const int exceptional = player.get_exceptional_strength();
			if (player.get_strength() != 18 || exceptional < 1)
			{
				return std::format("{}", player.get_strength());
			}
			return std::format("18/{:02d}", exceptional % 100);
		}

		// Defined with the other private helpers below.
		std::string strength_text(const Player& player);
	} // namespace

	namespace CharacterSheetText
	{

		std::string strength_line(
			const Player& player,
			const DataManager& dataManager)
		{
			// What Strength gives a swing, read as the attack reads it:
			// weaponless melee, so nothing a weapon does is folded in.
			const AttackStrength::Adjustment swing = AttackStrength::adjustment(
				dataManager,
				player,
				AttackKind::MELEE,
				nullptr);

			return std::format(
				"STR: {:>2}  ({:+d} hit, {:+d} dmg)",
				strength_text(player),
				swing.hit,
				swing.damage);
		}

	} // namespace CharacterSheetText

	namespace
	{

		void display_basic_info(
			const Player& player,
			GameContext& ctx,
			int& row)
		{
			int pixelX = UI_PANEL_BORDER;

			std::string line = std::format(
				"Name: {}   Class: {}   Race: {}   Level: {}",
				player.get_name(),
				player.get_class_display_name(),
				player.get_race_display_name(),
				player.get_creature_level());
			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				line,
				ColorPairId::WHITE_BLACK);
			row++;
		}

		void display_experience_info(
			const Player& player,
			GameContext& ctx,
			int& row)
		{
			int pixelX = UI_PANEL_BORDER;

			int currentXP = player.get_xp();
			int nextLevelXP = player.get_next_level_xp();
			int xpNeeded = nextLevelXP - currentXP;

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				std::format(
					"XP: {} / {}   (Need: {})",
					currentXP,
					nextLevelXP,
					xpNeeded),
				ColorPairId::CYAN_BLACK);
			row++;
		}

		void display_attributes(
			const Player& player,
			GameContext& ctx,
			int& row)
		{
			assert(
				ctx.dataManager &&
				"display_attributes: called without a dataManager");

			int pixelX = UI_PANEL_BORDER;

			const DexterityAttributes dexterityRow =
				ctx.dataManager->dexterity_for(player.get_dexterity());
			const int missileAdj = dexterityRow.MissileAttackAdj;
			const int defensiveAdj = dexterityRow.DefensiveAdj;

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				"--- ATTRIBUTES ---",
				ColorPairId::YELLOW_BLACK);
			row++;

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				CharacterSheetText::strength_line(player, *ctx.dataManager),
				ColorPairId::WHITE_BLACK);
			row++;

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				std::format(
					"DEX: {:2d}  ({:+d} missile, {:+d} defensive)",
					player.get_dexterity(),
					missileAdj,
					defensiveAdj),
				ColorPairId::WHITE_BLACK);
			row++;

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				CharacterSheetText::constitution_line(player, *ctx.dataManager),
				ColorPairId::WHITE_BLACK);
			row++;

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				std::format(
					"INT: {:2d}   WIS: {:2d}   CHA: {:2d}",
					player.get_intelligence(),
					player.get_wisdom(),
					player.get_charisma()),
				ColorPairId::WHITE_BLACK);
			row++;
		}

		void display_combat_stats(
			const Player& player,
			GameContext& ctx,
			int& row)
		{
			int pixelX = UI_PANEL_BORDER;

			int hp = player.get_hp();
			int maxHp = player.get_max_hp();
			int baseHP = player.get_hp_base();
			int conBonusTotal = maxHp - baseHP;

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				"--- COMBAT ---",
				ColorPairId::YELLOW_BLACK);
			row++;

			const ColorPairId woundedColor = hp > maxHp / 4 ?
				ColorPairId::YELLOW_BLACK :
				ColorPairId::RED_BLACK;
			const ColorPairId hpColor =
				hp > maxHp / 2 ? ColorPairId::GREEN_BLACK : woundedColor;

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				std::format(
					"HP: {} / {}  (Base: {}, Con Bonus: {:+d})",
					hp,
					maxHp,
					baseHP,
					conBonusTotal),
				hpColor);
			row++;

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				std::format(
					"THAC0: {}   AC: {}   DR: {}",
					player.get_thaco(),
					player.get_armor_class(),
					player.get_dr()),
				ColorPairId::WHITE_BLACK);
			row++;
		}

		void display_equipment_info(
			const Player& player,
			GameContext& ctx,
			int& row)
		{
			assert(
				ctx.dataManager &&
				"display_equipment_info: called without a dataManager");

			int pixelX = UI_PANEL_BORDER;

			auto* equippedWeapon =
				player.get_equipped_item(EquipmentSlot::RIGHT_HAND);

			std::string damageDisplay;
			if (equippedWeapon && equippedWeapon->is_weapon())
			{
				const ItemEnhancement* enh = equippedWeapon->is_enhanced() ?
					&equippedWeapon->get_enhancement() :
					nullptr;
				damageDisplay = WeaponDamageRegistry::get_enhanced_damage_info(
					equippedWeapon->itemKey,
					enh)
									.displayRoll;
			}
			else
			{
				damageDisplay =
					WeaponDamageRegistry::get_unarmed_damage_info().displayRoll;
			}

			const AttackStrength::Adjustment swing = AttackStrength::adjustment(
				*ctx.dataManager,
				player,
				AttackKind::MELEE,
				nullptr);
			const int strDmgMod = swing.damage;

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				"--- EQUIPMENT ---",
				ColorPairId::YELLOW_BLACK);
			row++;

			std::string weaponName = equippedWeapon ?
				std::string(equippedWeapon->get_name()) :
				"(unarmed)";

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				std::format(
					"Weapon: {}   Damage: {}  (STR bonus: {:+d})",
					weaponName,
					damageDisplay,
					strDmgMod),
				ColorPairId::WHITE_BLACK);
			row++;
		}

		void display_right_panel_info(
			const Player& player,
			GameContext& ctx,
			int& row)
		{
			assert(
				ctx.hungerSystem &&
				"display_right_panel_info: called without a hungerSystem");
			assert(
				player.lifespan &&
				"display_right_panel_info: a player with no lifespan");

			int pixelX = UI_PANEL_BORDER;

			std::string hungerStr = ctx.hungerSystem->get_hunger_state_string();

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				"--- OTHER ---",
				ColorPairId::YELLOW_BLACK);
			row++;

			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				std::format(
					"Gender: {}   Age: {}   Gold: {} gp   Hunger: {}",
					player.get_gender(),
					player.lifespan->physical_age(),
					player.get_gold(),
					hungerStr),
				ColorPairId::WHITE_BLACK);
			row++;
		}

	} // anonymous namespace

	// =========================================================================
	// CharacterSheetText
	// =========================================================================

	// The Constitution line, with the last level that took the adjustment once
	// no more do.
	//
	// Example:
	//   constitution_line(wizard, dataManager);
	//   // 3rd level, Con 17 -> "CON: 17  (+2 HP/level)"
	std::string CharacterSheetText::constitution_line(
		const Creature& creature,
		const DataManager& dataManager)
	{
		const CreatureClass creatureClass = creature.get_creature_class();
		const int level = creature.get_creature_level();
		const int adjustment = dataManager.constitution_hit_point_adjustment(
			creature.get_constitution(),
			creatureClass);

		// A gain per level only while the next level still takes it.
		if (LevelUpSystem::takes_constitution_adjustment_at(
				creatureClass,
				level + 1))
		{
			return std::format(
				"CON: {:2d}  ({:+d} HP/level)",
				creature.get_constitution(),
				adjustment);
		}

		// Every level up to the last rolled die took it, so the count is that
		// level.
		const int lastLevel =
			LevelUpSystem::levels_taking_constitution_adjustment(
				creatureClass,
				level);
		return std::format(
			"CON: {:2d}  ({:+d} HP/level through level {})",
			creature.get_constitution(),
			adjustment,
			lastLevel);
	}

	// =========================================================================
	// CharacterSheetUI
	// =========================================================================

	CharacterSheetUI::CharacterSheetUI(const Player& viewedPlayer) :
		player(viewedPlayer)
	{
	}

	void CharacterSheetUI::menu(GameContext& ctx)
	{
		assert(
			ctx.inputSystem &&
			"CharacterSheetUI::menu: called without an inputSystem");
		assert(
			ctx.tileConfig &&
			"CharacterSheetUI::menu: called without a tileConfig");

		ctx.inputSystem->poll();
		GameKey key = ctx.inputSystem->get_key();
		if (key == GameKey::ESCAPE || key == GameKey::SPACE)
		{
			menu_set_run_false();
			return;
		}

		int screenW = ctx.renderer->get_screen_width();
		int screenH = ctx.renderer->get_screen_height();

		ctx.renderer
			->draw_frame(Vector2D{ 0, 0 }, screenW, screenH, *ctx.tileConfig);

		draw_panel_title(
			*ctx.renderer,
			Vector2D{ 0, 0 },
			screenW,
			"CHARACTER SHEET",
			ColorPairId::YELLOW_BLACK);

		draw_key_caps(
			*ctx.renderer,
			panel_key_caps(
				*ctx.renderer,
				HINTS,
				Vector2D{ 0, 0 },
				screenW,
				screenH));

		constexpr std::array SECTIONS{
			&display_basic_info,
			&display_experience_info,
			&display_attributes,
			&display_combat_stats,
			&display_equipment_info,
			&display_right_panel_info,
		};
		constexpr int SECTION_COUNT = static_cast<int>(SECTIONS.size());
		// One blank line between two sections, or none where they do not fit.
		const int rowsThatFit =
			panel_rows_above_hints(*ctx.renderer, HINTS, screenW, screenH);
		const int blankRows =
			rowsThatFit >= LINE_COUNT + SECTION_COUNT - 1 ? 1 : 0;
		int row = 0;
		for (const auto display_section : SECTIONS)
		{
			display_section(player, ctx, row);
			row += blankRows;
		}
		assert(
			row == LINE_COUNT + SECTION_COUNT * blankRows &&
			"CharacterSheetUI::menu: LINE_COUNT is not what the sections write");
	}

} // namespace CppRL
