#pragma once

#include <string>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "Colors.h"
#include "LogMessage.h"

namespace CppRL
{

	class Renderer;
	struct GameContext;

	// Where the HUD's three columns stand, in pixels from the left of the
	// screen: bars, stats, and the log that takes what the two leave.
	struct HudColumns
	{
		int barLeft{ 0 }; // Left edge of both bars, clear of their icons
		int barWidth{ 0 }; // Bar with its two end plates
		int firstDivider{ 0 }; // Between the bars and the stats
		int statLeft{ 0 }; // Where every label starts
		int statWidth{ 0 }; // From a label's start to its value's end
		int secondDivider{ 0 }; // Between the stats and the log
		int logLeft{ 0 }; // Where every message starts
	};

	// Top edge of the HUD, in pixels of the screen. The shops' panels end here.
	// The HUD is a whole number of map tiles tall, so the zoom moves this edge.
	//
	// Example, in a window 900 pixels tall:
	//   hud_top(renderer);   // -> 580 at a tile of 64, 516 at one of 96
	[[nodiscard]] int hud_top(const Renderer& renderer);

	// The HUD's columns, each as wide as the widest line it has to hold in the
	// loaded text face. The screen's width changes none of them.
	//
	// Example:
	//   const HudColumns columns = hud_columns(renderer);
	//   renderer.draw_text(
	//       Vector2D{ columns.statLeft, rowY },
	//       "Level",
	//       ColorPairId::WHITE_BLACK);
	[[nodiscard]] HudColumns hud_columns(const Renderer& renderer);

	class Gui
	{
	private:
		ColorPairId guiMessageColor{ ColorPairId::WHITE_BLACK };
		std::string guiMessage{};
		std::vector<std::vector<LogMessage>> displayMessages;

	protected:
		void render_hp_bar(const GameContext& ctx);
		void render_hunger_status(const GameContext& ctx);

	public:
		bool guiInit{ false };

		void gui_init() noexcept;
		void gui_shutdown() noexcept;
		void gui_update(GameContext& ctx);
		void gui_render(const GameContext& ctx);

		void render_player_status(const GameContext& ctx);

		void gui_print_stats(const GameContext& ctx) noexcept;
		void gui_print_log(const GameContext& ctx);

		void load(const nlohmann::json& savedState);
		void save(nlohmann::json& savedState) const;

		void add_display_message(const std::vector<LogMessage>& message);
		void render_messages() noexcept;

		void set_message(const std::string& msg) { guiMessage = msg; }

		void set_message_color(ColorPairId color) { guiMessageColor = color; }

		const std::string& get_message() const { return guiMessage; }

		ColorPairId get_message_color() const { return guiMessageColor; }
	};

} // namespace CppRL
