// file: NotificationMenu.cpp
#include <algorithm>
#include <array>
#include <cassert>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "Colors.h"
#include "GameContext.h"
#include "InputSystem.h"
#include "KeyHints.h"
#include "NotificationMenu.h"
#include "Renderer.h"

namespace CppRL
{

	NotificationMenu::NotificationMenu(
		std::string title,
		std::vector<std::string> lines,
		NoticeKey noticeKey,
		GameContext& ctx) :
		title{ std::move(title) },
		lines{ std::move(lines) },
		closingKey{ noticeKey }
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
		const std::array hints{ closingKey.hint };
		widestText =
			std::max(widestText, key_hints_width(*ctx.renderer, hints));

		const int width = panel_width_for_text(widestText);
		menu_new_centred(
			width,
			panel_height_with_hints(
				*ctx.renderer,
				hints,
				width,
				static_cast<int>(this->lines.size())),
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

		menu_draw_key_hints(std::array{ closingKey.hint });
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
		const bool isAnyKey = lastKey != GameKey::NONE || lastChar != 0;
		const bool isClosed =
			closingKey.key ? lastKey == *closingKey.key : isAnyKey;
		if (isClosed)
		{
			menu_set_run_false();
			if (onClose)
			{
				onClose(ctx);
			}
		}
	}

} // namespace CppRL
