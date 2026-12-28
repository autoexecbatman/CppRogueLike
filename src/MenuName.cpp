#include <algorithm>
#include <array>
#include <cassert>
#include <string>

#include "Colors.h"
#include "GameContext.h"
#include "GameStateManager.h"
#include "InputSystem.h"
#include "KeyHints.h"
#include "MenuManager.h"
#include "MenuName.h"
#include "Renderer.h"
#include "RenderingManager.h"

namespace CppRL
{

	namespace
	{
		// The box is as wide as this, and narrower in a window without room for
		// it and UI_WINDOW_MARGIN on each side.
		constexpr int MENU_MAX_WIDTH = 1024;
		constexpr std::array HINTS{
			KeyHint{ KeyName::ENTER, "confirm" },
			KeyHint{ KeyName::ESCAPE, "back" },
		};
		// Gap between the frame's top edge and the first row of text.
		constexpr int TEXT_TOP_INSET = 6;
	} // namespace

	MenuName::MenuName(GameContext& ctx)
	{
		assert(ctx.renderer && "MenuName requires a renderer to size its box");
		const int width = std::min(
			MENU_MAX_WIDTH,
			ctx.renderer->get_screen_width() - 2 * UI_WINDOW_MARGIN);
		assert(
			width > 0 &&
			"MenuName: viewport is too narrow to hold the name box");

		// One row of text: the name.
		menu_new_centred(
			width,
			panel_height_with_hints(*ctx.renderer, HINTS, width, 1),
			ctx);
	}

	void MenuName::draw_name_screen()
	{
		menu_draw_box();
		menu_draw_title("ENTER NAME", ColorPairId::YELLOW_BLACK);

		assert(renderer && "MenuName::draw_name_screen called before menu_new");
		const int firstRowY = panel_text_row_y(menuStartY, 0) + TEXT_TOP_INSET;

		renderer->draw_text(
			Vector2D{ menu_text_column().left, firstRowY },
			"Name: " + inputText + "_",
			ColorPairId::WHITE_BLACK);
		menu_draw_key_hints(HINTS);
	}

	void MenuName::menu(GameContext& ctx)
	{
		assert(
			ctx.menuManager && "MenuName::menu: called without a menuManager");
		assert(
			ctx.stateManager &&
			"MenuName::menu: called without a stateManager");
		assert(
			ctx.playerBlueprint &&
			"MenuName::menu: called without a playerBlueprint");
		assert(
			ctx.renderingManager &&
			"MenuName::menu: called without a renderingManager");

		if (!initialized)
		{
			inputText.clear();
			initialized = true;
		}
		assert(inputSystem && "MenuName::menu called before menu_new");
		inputSystem->poll();

		int charInput = inputSystem->get_char_input();
		GameKey gameKey = inputSystem->get_key();

		if (charInput >= 32 && charInput < 127)
		{
			// The field stops at the edge of its box rather than at a character
			// count, so a wide name cannot draw past the frame.
			const std::string candidate =
				inputText + static_cast<char>(charInput);
			if (renderer->measure_text("Name: " + candidate + "_") <=
				menu_text_column().width)
			{
				inputText = candidate;
			}
		}
		else if (charInput == 8 || gameKey == GameKey::BACKSPACE)
		{
			if (!inputText.empty())
			{
				inputText.pop_back();
			}
		}
		else
		{
			switch (gameKey)
			{

			case GameKey::ENTER:
			{
				ctx.playerBlueprint->name =
					inputText.empty() ? "Player" : inputText;
				menu_set_run_false();
				break;
			}

			case GameKey::ESCAPE:
			{
				// To the score screen, where the dice are still placed.
				back = true;
				break;
			}

			default:
			{
				break;
			}
			}
		}

		draw_name_screen();

		if (!run && !ctx.menuManager->is_game_initialized())
		{
			ctx.stateManager->init_new_game(ctx);
			ctx.menuManager->set_game_initialized(true);
		}

		if (!run && ctx.menuManager->is_game_initialized())
		{
			ctx.renderingManager->restore_game_display();
		}
	}

} // namespace CppRL
