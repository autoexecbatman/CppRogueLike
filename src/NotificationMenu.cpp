// file: NotificationMenu.cpp
#include <algorithm>
#include <cassert>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Colors.h"
#include "GameContext.h"
#include "InputSystem.h"
#include "NotificationMenu.h"
#include "Renderer.h"

namespace CppRL
{

	namespace
	{

		// The row every notification ends with, and part of what sets the
		// menu's width.
		constexpr std::string_view PROMPT{ "[ press any key ]" };

	} // namespace

	NotificationMenu::NotificationMenu(
		std::string title,
		std::vector<std::string> lines,
		GameContext& ctx) :
		title{ std::move(title) },
		lines{ std::move(lines) }
	{
		assert(
			ctx.renderer &&
			"NotificationMenu: renderer required before construction");
		// Sized from what the text measures, never from how many characters it
		// has.
		int widestText = ctx.renderer->measure_title(this->title);
		for (const auto& line : this->lines)
		{
			widestText = std::max(widestText, ctx.renderer->measure_text(line));
		}
		widestText = std::max(widestText, ctx.renderer->measure_text(PROMPT));

		// One row per line, then the prompt row.
		const int rowCount = static_cast<int>(this->lines.size()) + 1;
		menu_new_centred(
			panel_width_for_text(widestText),
			panel_height_for_rows(rowCount, ctx.renderer->get_font_size()),
			ctx);
	}

	void NotificationMenu::draw()
	{
		menu_draw_box();
		menu_draw_title(title, ColorPairId::YELLOW_BLACK);

		int row{ 0 };
		for (const auto& line : lines)
		{
			menu_print(row, line);
			++row;
		}

		// Centered prompt - gives the player a visual cue to press any key.
		menu_print_centered(row, std::string(PROMPT));
	}

	void NotificationMenu::set_on_close(
		std::function<void(GameContext&)> callback)
	{
		onClose = std::move(callback);
	}

	void NotificationMenu::menu(GameContext& ctx)
	{
		menu_key_listen();
		draw();
		if (lastKey != GameKey::NONE || lastChar != 0)
		{
			menu_set_run_false();
			if (onClose)
			{
				onClose(ctx);
			}
		}
	}

} // namespace CppRL
