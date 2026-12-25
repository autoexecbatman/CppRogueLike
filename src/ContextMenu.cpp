#include <algorithm>
#include <cassert>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <raylib.h>

#include "Colors.h"
#include "ContextMenu.h"
#include "GameContext.h"
#include "Gui.h"
#include "InputSystem.h"
#include "Renderer.h"
#include "RenderingManager.h"
#include "Vector2D.h"

namespace CppRL
{

	namespace
	{
		constexpr std::string_view TITLE{ "Action" };
	} // namespace

	ContextMenu::ContextMenu(
		std::vector<std::string> options,
		Vector2D anchor,
		std::function<void(int, GameContext&)> callback,
		GameContext& ctx) :
		menuOptions(std::move(options)),
		onSelect(std::move(callback))
	{
		assert(
			ctx.renderer &&
			"ContextMenu: renderer required before construction");
		// The title is often wider than one-word options.
		int widestText = ctx.renderer->measure_title(TITLE);
		for (const auto& opt : menuOptions)
		{
			widestText = std::max(widestText, ctx.renderer->measure_text(opt));
		}

		const int width = panel_width_for_text(widestText);
		const int height = panel_height_for_rows(
			static_cast<int>(menuOptions.size()),
			ctx.renderer->get_font_size());

		// Moved back onto the window when it would hang over an edge.
		const int furthestX =
			std::max(0, ctx.renderer->get_screen_width() - width);
		const int furthestY =
			std::max(0, ctx.renderer->get_screen_height() - height);
		menu_new(
			width,
			height,
			std::clamp(anchor.x, 0, furthestX),
			std::clamp(anchor.y, 0, furthestY),
			ctx);
	}

	void ContextMenu::draw_content()
	{
		menu_draw_box();
		menu_draw_title(TITLE, ColorPairId::WHITE_BLACK);

		for (
			int optionIndex = 0;
			optionIndex < static_cast<int>(menuOptions.size());
			++optionIndex)
		{
			if (optionIndex == selectedIndex)
			{
				menu_highlight_on();
			}
			menu_print(
				optionIndex,
				menuOptions[static_cast<size_t>(optionIndex)]);
			if (optionIndex == selectedIndex)
			{
				menu_highlight_off();
			}
		}
	}

	void ContextMenu::on_key(GameContext& ctx)
	{
		const int maxIndex = static_cast<int>(menuOptions.size()) - 1;
		if (lastKey == GameKey::UP)
		{
			if (selectedIndex > 0)
			{
				selectedIndex--;
			}
		}
		else if (lastKey == GameKey::DOWN)
		{
			if (selectedIndex < maxIndex)
			{
				selectedIndex++;
			}
		}
		else if (lastKey == GameKey::ENTER || lastKey == GameKey::SPACE)
		{
			run = false;
			if (onSelect)
			{
				onSelect(selectedIndex, ctx);
			}
		}
		else if (lastKey == GameKey::ESCAPE)
		{
			run = false;
			if (onSelect)
			{
				onSelect(-1, ctx);
			}
		}
	}

	// Called once per frame by MenuManager -- no blocking loop.
	// Input is polled first (reads previous frame's PollInputEvents state),
	// then we render. This matches InventoryUI's pattern.
	void ContextMenu::menu(GameContext& ctx)
	{
		assert(ctx.gui && "ContextMenu::menu: called without a gui");

		// --- Input phase (before render, like InventoryUI) ---
		menu_key_listen();

		// Read the click through inputSystem: poll() inside menu_key_listen()
		// has already consumed the button's transition, so a raw
		// IsMouseButtonPressed() here returns false.
		if (inputSystem && inputSystem->get_key() == GameKey::MOUSE_LEFT)
		{
			const ::Vector2 pointer = GetMousePosition();
			const auto clicked = menu_row_at(
				static_cast<int>(pointer.x),
				static_cast<int>(pointer.y),
				menuOptions.size());
			run = false;
			if (onSelect)
			{
				// A click beside the options closes the menu and chooses none.
				onSelect(clicked ? static_cast<int>(*clicked) : -1, ctx);
			}
			return;
		}

		on_key(ctx);

		if (!run)
		{
			return;
		}

		// --- Render phase ---
		assert(
			ctx.renderingManager &&
			"ContextMenu::menu: called without a renderingManager");
		ctx.renderingManager->render(ctx);
		if (ctx.gui->guiInit)
		{
			ctx.gui->gui_render(ctx);
		}
		draw_content();
	}

} // namespace CppRL
