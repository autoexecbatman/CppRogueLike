// file: BalanceViewer.cpp
#include <array>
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
#include "KeyHints.h"
#include "MonsterFactory.h"
#include "PanelDrawing.h"
#include "Renderer.h"

namespace CppRL
{

	namespace
	{
		constexpr std::array HINTS{
			KeyHint{ KeyName::ESCAPE_OR_SPACE, "close" },
		};
	} // namespace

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
		assert(
			ctx.renderer && "BalanceViewer::menu: called without a renderer");

		ctx.inputSystem->poll();
		GameKey key = ctx.inputSystem->get_key();
		if (key == GameKey::ESCAPE || key == GameKey::SPACE)
		{
			menu_set_run_false();
			return;
		}

		const int screenWidth = ctx.renderer->get_screen_width();
		const int screenHeight = ctx.renderer->get_screen_height();

		ctx.renderer->draw_frame(
			Vector2D{ 0, 0 },
			screenWidth,
			screenHeight,
			*ctx.tileConfig);

		draw_panel_title(
			*ctx.renderer,
			Vector2D{ 0, 0 },
			screenWidth,
			std::format("BALANCE VIEWER  --  Dungeon Level {}", dungeonLevel),
			ColorPairId::YELLOW_BLACK);

		draw_key_caps(
			*ctx.renderer,
			panel_key_caps(
				*ctx.renderer,
				HINTS,
				Vector2D{ 0, 0 },
				screenWidth,
				screenHeight));

		// The monsters begin at the left, the items as far in from the middle.
		const int textLeft = window_text_column(*ctx.renderer).left;
		draw_column("MONSTERS", monsterDist, textLeft, ctx);
		draw_item_column("ITEMS", itemDist, screenWidth / 2 + textLeft, ctx);
	}

	void BalanceViewer::draw_column(
		std::string_view header,
		const std::vector<MonsterPercentage>& dist,
		int pixelX,
		GameContext& ctx)
	{
		const int rowsThatFit = panel_rows_above_hints(
			*ctx.renderer,
			HINTS,
			ctx.renderer->get_screen_width(),
			ctx.renderer->get_screen_height());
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
		const int rowsThatFit = panel_rows_above_hints(
			*ctx.renderer,
			HINTS,
			ctx.renderer->get_screen_width(),
			ctx.renderer->get_screen_height());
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
