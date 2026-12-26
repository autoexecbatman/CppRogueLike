// file: ControlsMenu.cpp

#include <algorithm>
#include <array>
#include <cassert>
#include <string_view>
#include <vector>

#include "Colors.h"
#include "Controls.h"
#include "ControlsMenu.h"
#include "GameContext.h"
#include "InputSystem.h"
#include "KeyHints.h"
#include "Renderer.h"
#include "Vector2D.h"

namespace CppRL
{

	namespace
	{
		constexpr std::array HINTS{ KeyHint{ "Any key", "close" } };

		// One column of every command would be higher than most windows.
		constexpr size_t FEWEST_COLUMNS = 2;

		constexpr size_t COMMAND_COUNT =
			NAMED_COMMANDS.size() + CHARACTER_COMMANDS.size();

		// The letters of the commands that have one, kept here because a hint
		// only points at its key's name.
		consteval std::array<char, CHARACTER_COMMANDS.size()> command_letters()
		{
			std::array<char, CHARACTER_COMMANDS.size()> letters{};
			std::ranges::transform(
				CHARACTER_COMMANDS,
				letters.begin(),
				command_key,
				&CommandHelp::control);
			return letters;
		}

		constexpr std::array COMMAND_LETTERS = command_letters();

		// Every command as a hint. Those whose key has a name come first.
		consteval std::array<KeyHint, COMMAND_COUNT> command_hints()
		{
			std::array<KeyHint, COMMAND_COUNT> hints{};
			size_t index{ 0 };
			for (const NamedCommand& named : NAMED_COMMANDS)
			{
				hints.at(index) = KeyHint{ named.keys, named.description };
				++index;
			}
			for (size_t letter = 0; letter < COMMAND_LETTERS.size(); ++letter)
			{
				hints.at(index) = KeyHint{
					std::string_view{ &COMMAND_LETTERS.at(letter), 1 },
					CHARACTER_COMMANDS.at(letter).description,
				};
				++index;
			}
			return hints;
		}

		constexpr std::array COMMANDS = command_hints();

		// How much of the panel some hints that begin at 0, 0 take.
		Vector2D size_of(const std::vector<KeyCap>& caps)
		{
			Vector2D size{ 0, 0 };
			for (const KeyCap& cap : caps)
			{
				size.x = std::max(size.x, cap.topLeft.x + cap.width);
				size.y = std::max(size.y, cap.topLeft.y + KEY_CAP_HEIGHT);
			}
			return size;
		}
	} // namespace

	ControlsMenu::ControlsMenu(GameContext& ctx)
	{
		assert(ctx.renderer && "ControlsMenu: called without a renderer");
		const Renderer& gameRenderer = *ctx.renderer;

		int width{ 0 };
		int height{ 0 };
		for (
			size_t columnCount = FEWEST_COLUMNS; columnCount <= COMMAND_COUNT;
			++columnCount)
		{
			commands = key_cap_columns(
				gameRenderer,
				COMMANDS,
				Vector2D{ 0, 0 },
				columnCount);
			const Vector2D size = size_of(commands);
			width = panel_width_for_text(size.x);
			height =
				size.y + panel_height_with_hints(gameRenderer, HINTS, width, 0);
			if (height <= gameRenderer.get_screen_height())
			{
				break;
			}
		}
		menu_new_centred(width, height, ctx);

		for (KeyCap& cap : commands)
		{
			cap.topLeft = cap.topLeft +
				Vector2D{
					menuStartX + UI_PANEL_BORDER,
					panel_text_row_y(menuStartY, 0),
				};
		}
	}

	void ControlsMenu::menu(GameContext& ctx)
	{
		assert(ctx.renderer && "ControlsMenu::menu: called without a renderer");

		menu_key_listen();
		menu_draw_box();
		menu_draw_title("CONTROLS", ColorPairId::YELLOW_BLACK);
		draw_key_caps(*ctx.renderer, commands);
		menu_draw_key_hints(HINTS);
		if (lastKey != GameKey::NONE || lastChar != 0)
		{
			menu_set_run_false();
		}
	}

	// end of file: ControlsMenu.cpp

} // namespace CppRL
