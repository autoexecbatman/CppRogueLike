// file: BalanceViewer.cpp
#include <cassert>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include "BalanceViewer.h"
#include "Colors.h"
#include "GameContext.h"
#include "InputSystem.h"
#include "ItemFactory.h"
#include "MonsterFactory.h"
#include "Renderer.h"

namespace CppRL
{

	BalanceViewer::BalanceViewer(int dungeonLevel, GameContext& ctx) :
		dungeonLevel(dungeonLevel)
	{
		assert(
			ctx.itemRegistry &&
			"BalanceViewer::BalanceViewer: called without an itemRegistry");
		assert(
			ctx.monsterRegistry &&
			"BalanceViewer::BalanceViewer: called without a monsterRegistry");

		monsterDist = MonsterFactory::get_current_distribution(
			dungeonLevel,
			*ctx.monsterRegistry);
		itemDist = ItemFactory::get_current_distribution(
			dungeonLevel,
			*ctx.itemRegistry);
	}

	void BalanceViewer::menu(GameContext& ctx)
	{
		assert(
			ctx.inputSystem &&
			"BalanceViewer::menu: called without an inputSystem");
		assert(
			ctx.tileConfig &&
			"BalanceViewer::menu: called without a tileConfig");

		ctx.inputSystem->poll();
		GameKey key = ctx.inputSystem->get_key();
		if (key == GameKey::ESCAPE || key == GameKey::SPACE)
		{
			menu_set_run_false();
			return;
		}

		const int fontOff =
			(UI_PANEL_BORDER - ctx.renderer->get_font_size()) / 2;
		const int screenWidth = ctx.renderer->get_screen_width();
		const int screenHeight = ctx.renderer->get_screen_height();

		ctx.renderer->draw_frame(
			Vector2D{ 0, 0 },
			screenWidth,
			screenHeight,
			*ctx.tileConfig);

		std::string title =
			std::format("BALANCE VIEWER  --  Dungeon Level {}", dungeonLevel);
		int titleW = ctx.renderer->measure_title(title);
		int titleX = (screenWidth - titleW) / 2;
		ctx.renderer->draw_title(
			Vector2D{ titleX, fontOff },
			title,
			ColorPairId::YELLOW_BLACK);

		std::string_view hint = "[ESC] or [SPACE] to close";
		int hintW = ctx.renderer->measure_text(hint);
		int hintX = (screenWidth - hintW) / 2;
		ctx.renderer->draw_text(
			Vector2D{ hintX, screenHeight - UI_PANEL_BORDER + fontOff },
			hint,
			ColorPairId::CYAN_BLACK);

		// Left column: monsters. Right column: items.
		draw_column("MONSTERS", monsterDist, UI_PANEL_BORDER, ctx);
		draw_item_column(
			"ITEMS",
			itemDist,
			screenWidth / 2 + UI_PANEL_BORDER,
			ctx);
	}

	void BalanceViewer::draw_column(
		std::string_view header,
		const std::vector<MonsterPercentage>& dist,
		int pixelX,
		GameContext& ctx)
	{
		const int rowsThatFit = panel_text_rows_that_fit(
			ctx.renderer->get_screen_height(),
			ctx.renderer->get_font_size());
		int row = 0;

		ctx.renderer->draw_text(
			Vector2D{ pixelX, panel_text_row_y(0, row) },
			header,
			ColorPairId::GREEN_BLACK);
		++row;

		for (const auto& entry : dist)
		{
			if (row >= rowsThatFit)
			{
				break;
			}

			std::string line =
				std::format("{}  {:.1f}%", entry.name, entry.percentage);
			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				line,
				ColorPairId::WHITE_BLACK);
			++row;
		}
	}

	void BalanceViewer::draw_item_column(
		std::string_view header,
		const std::vector<ItemPercentage>& dist,
		int pixelX,
		GameContext& ctx)
	{
		const int rowsThatFit = panel_text_rows_that_fit(
			ctx.renderer->get_screen_height(),
			ctx.renderer->get_font_size());
		int row = 0;

		ctx.renderer->draw_text(
			Vector2D{ pixelX, panel_text_row_y(0, row) },
			header,
			ColorPairId::GREEN_BLACK);
		++row;

		for (const auto& entry : dist)
		{
			if (row >= rowsThatFit)
			{
				break;
			}

			std::string line = std::format(
				"{:<24} {:5.1f}%  {}",
				entry.name,
				entry.percentage,
				entry.category);
			ctx.renderer->draw_text(
				Vector2D{ pixelX, panel_text_row_y(0, row) },
				line,
				ColorPairId::WHITE_BLACK);
			++row;
		}
	}

	// end of file: Tools/BalanceViewer.cpp

} // namespace CppRL
