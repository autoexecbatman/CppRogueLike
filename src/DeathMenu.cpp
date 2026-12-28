// file: DeathMenu.cpp
#include <algorithm>
#include <array>
#include <cassert>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Colors.h"
#include "Creature.h"
#include "DamageSource.h"
#include "DeathMenu.h"
#include "GameContext.h"
#include "InputSystem.h"
#include "KeyHints.h"
#include "LevelManager.h"
#include "Menu.h"
#include "MessageSystem.h"
#include "Player.h"
#include "Renderer.h"
#include "Wording.h"

namespace CppRL
{

	namespace
	{
		constexpr int MAX_LOG_LINES = 8;
		// The panel is as large as this and always leaves the margin on every
		// side, so all of it is on the screen.
		constexpr int PANEL_MARGIN = 2 * UI_PANEL_BORDER;
		constexpr int PANEL_MAX_WIDTH = 16 * UI_PANEL_BORDER;
		constexpr int PANEL_MAX_HEIGHT = 11 * UI_PANEL_BORDER;
		// Pixels between the tops of two rows of text.
		constexpr int TEXT_ROW_PITCH = 32;
		constexpr std::array HINTS{
			KeyHint{ KeyName::ENTER, "return to main menu" },
		};
	} // namespace

	DeathMenu::DeathMenu(GameContext& ctx)
	{
		assert(
			ctx.levelManager &&
			"DeathMenu::DeathMenu: called without a levelManager");
		assert(
			ctx.player() &&
			"DeathMenu::DeathMenu: called without a player to report on");
		const std::optional<DamageSource>& cause =
			ctx.player_concrete().get_cause_of_death();
		assert(
			cause.has_value() &&
			"DeathMenu::DeathMenu: nothing killed the player");
		epitaph = std::format(
			"{} on level {}",
			Wording::cause_of_death(*cause),
			ctx.levelManager->get_dungeon_level());
		playerLevel = ctx.player()->get_creature_level();
		playerXp = ctx.player()->get_xp();
		killCount = ctx.player_concrete().get_kill_count();
		playerClass = ctx.player_concrete().get_class_display_name();
		playerRace = ctx.player_concrete().get_race_display_name();

		assert(
			ctx.messageSystem &&
			"DeathMenu::DeathMenu: called without a messageSystem");
		size_t count = ctx.messageSystem->get_stored_message_count();
		size_t start = count > MAX_LOG_LINES ? count - MAX_LOG_LINES : 0;
		for (size_t messageIndex = start; messageIndex < count; ++messageIndex)
		{
			const auto& parts =
				ctx.messageSystem->get_attack_message_at(messageIndex);
			std::string line{};
			for (const auto& part : parts)
			{
				line += part.text;
			}
			if (!line.empty())
			{
				recentMessages.push_back(std::move(line));
			}
		}
	}

	void DeathMenu::menu(GameContext& ctx)
	{
		assert(ctx.renderer && "DeathMenu::menu called without a renderer");
		menu_new_centred(
			std::min(
				PANEL_MAX_WIDTH,
				ctx.renderer->get_screen_width() - 2 * PANEL_MARGIN),
			std::min(
				PANEL_MAX_HEIGHT,
				ctx.renderer->get_screen_height() - 2 * PANEL_MARGIN),
			ctx);
		menu_key_listen();
		render(ctx);
		handle_input(ctx);
	}

	void DeathMenu::render(GameContext& ctx) const
	{
		assert(
			ctx.tileConfig && "DeathMenu::render: called without a tileConfig");
		assert(ctx.renderer && "DeathMenu::render called without a renderer");

		Renderer& renderer = *ctx.renderer;
		renderer.draw_frame(
			Vector2D{ menuStartX, menuStartY },
			menuWidth,
			menuHeight,
			*ctx.tileConfig);

		menu_draw_title("* YOU HAVE DIED *", ColorPairId::RED_BLACK);

		// Text sits inside the panel's border on every side.
		const int textX = menuStartX + UI_PANEL_BORDER;
		const int textWidth = menuWidth - 2 * UI_PANEL_BORDER;
		int textY = menuStartY + UI_PANEL_BORDER;

		renderer.draw_text(
			Vector2D{ textX, textY },
			renderer.fit_text_to_width(epitaph, textWidth),
			ColorPairId::RED_BLACK);
		textY += TEXT_ROW_PITCH;

		renderer.draw_text(
			Vector2D{ textX, textY },
			std::format(
				"{} {} - Level {}",
				playerRace,
				playerClass,
				playerLevel),
			ColorPairId::WHITE_BLACK);
		textY += TEXT_ROW_PITCH;

		renderer.draw_text(
			Vector2D{ textX, textY },
			std::format("Monsters Slain: {}", killCount),
			ColorPairId::YELLOW_BLACK);
		textY += TEXT_ROW_PITCH;

		renderer.draw_text(
			Vector2D{ textX, textY },
			std::format("Experience    : {}", playerXp),
			ColorPairId::YELLOW_BLACK);
		textY += TEXT_ROW_PITCH * 2;

		renderer.draw_text(
			Vector2D{ textX, textY },
			"-- Last Messages --",
			ColorPairId::BROWN_BLACK);
		textY += TEXT_ROW_PITCH;

		// The log stops above the key hints.
		const int textEnd = panel_text_row_y(
			menuStartY,
			panel_rows_above_hints(renderer, HINTS, menuWidth, menuHeight));
		for (const std::string& line : recentMessages)
		{
			if (textY + TEXT_ROW_PITCH > textEnd)
			{
				break;
			}
			renderer.draw_text(
				Vector2D{ textX, textY },
				renderer.fit_text_to_width(line, textWidth),
				ColorPairId::WHITE_BLACK);
			textY += TEXT_ROW_PITCH;
		}

		menu_draw_key_hints(HINTS);
	}

	void DeathMenu::handle_input(GameContext& ctx)
	{
		if (lastKey == GameKey::ENTER)
		{
			run = false;
			ctx.menus->clear();
			ctx.menus->push_back(make_main_menu(true, ctx));
		}
	}

} // namespace CppRL
