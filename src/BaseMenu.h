#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "Colors.h"
#include "InputSystem.h"

namespace CppRL
{

	class Renderer;
	class TileConfig;
	struct GameContext;
	struct KeyHint;
	struct TextColumn;

	class BaseMenu
	{
	protected:
		Renderer* renderer{ nullptr };
		InputSystem* inputSystem{ nullptr };
		const TileConfig* tileConfig{ nullptr };
		// The panel's size and top left corner, in pixels of the screen.
		int menuWidth{ 0 };
		int menuHeight{ 0 };
		int menuStartX{ 0 };
		int menuStartY{ 0 };
		GameKey lastKey{ GameKey::NONE };
		int lastChar{ 0 };
		bool isHighlighted{ false };

		// Where this menu's text begins and how wide it may be: its panel less
		// the border on both sides.
		//
		// Example, a menu 1024 wide whose corner is at (128, 104):
		//   menu_text_column().left;    // -> 192
		//   menu_text_column().width;   // -> 896
		[[nodiscard]] TextColumn menu_text_column() const;

		// Paints one row at an already-resolved pixel column, with the
		// highlight bar when one is on. Both menu_print forms end here so a row
		// is drawn one way.
		void menu_draw_row(int pixelX, int row, const std::string& text);

		// Which text row of this menu a pointer at this screen pixel sits on,
		// or nothing when it is outside the panel. rowCount is how many rows
		// the menu is showing, so a pointer below the last one answers nothing
		// rather than a row that is not drawn.
		//
		// Example, a menu 512 wide whose corner is at (256, 104):
		//   menu_row_at(300, 200, 5);   // -> 1
		//   menu_row_at(900, 200, 5);   // -> nothing, right of the panel
		//   menu_row_at(300, 120, 5);   // -> nothing, on the frame above row 0
		[[nodiscard]] std::optional<size_t> menu_row_at(
			int pixelX,
			int pixelY,
			size_t rowCount) const;

		// True only on a frame where the pointer actually moved. A menu that
		// re-seats its cursor from a stationary pointer overwrites it every
		// frame, and the arrow keys then look broken while the pointer rests
		// inside the panel.
		[[nodiscard]] bool menu_pointer_moved() const;

		// Whether this frame carries a click. Asked through InputSystem rather
		// than Raylib: menu_key_listen calls poll(), which consumes the press
		// transition, so a raw IsMouseButtonPressed in the same frame sees prev
		// == curr and answers false.
		[[nodiscard]] bool menu_left_clicked() const;
		[[nodiscard]] bool menu_right_clicked() const;

	public:
		bool run{ true };
		bool back{ false };

		BaseMenu() = default;
		virtual ~BaseMenu() = default;
		BaseMenu(const BaseMenu&) = delete;
		BaseMenu& operator=(const BaseMenu&) = delete;
		BaseMenu(BaseMenu&&) = delete;
		BaseMenu& operator=(BaseMenu&&) = delete;

		// Takes the menu's place on the screen, in pixels, and the parts of the
		// context it draws and reads keys with.
		void menu_new(
			int width,
			int height,
			int startX,
			int startY,
			GameContext& ctx);
		// The same for a menu in the middle of the window. One larger than the
		// window starts at its corner.
		//
		// Example, in a window of 1280 by 900:
		//   menu_new_centred(400, 300, ctx);
		//   // -> the corner is at (440, 300)
		void menu_new_centred(int width, int height, GameContext& ctx);
		// Draws one text row inside the menu, from its left border. Row 0 sits
		// just below the top border.
		void menu_print(int row, const std::string& text);
		// The shop screens' column header, on row 0.
		void menu_print_header();

		void menu_highlight_on() { isHighlighted = true; }

		void menu_highlight_off() { isHighlighted = false; }

		void menu_key_listen();

		void menu_set_run_true() { run = true; }

		void menu_set_run_false() { run = false; }

		void menu_draw_box();
		// Draws the menu's title on a plate over the middle of the top beam.
		void menu_draw_title(
			std::string_view title,
			ColorPairId colorPair) const;
		// Draws the menu's key hints under its text, over the bottom beam.
		void menu_draw_key_hints(std::span<const KeyHint> hints) const;

		virtual void menu(GameContext& ctx) = 0;

		virtual void draw_content() {}

		virtual void on_key(GameContext& ctx);
	};

} // namespace CppRL
