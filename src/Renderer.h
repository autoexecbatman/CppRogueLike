#pragma once

#include <array>
#include <string>
#include <string_view>

#include <raylib.h>

#include "Colors.h"
#include "FighterSheet.h"
#include "PlayerMotion.h"
#include "TileRef.h"
#include "Vector2D.h"

namespace CppRL
{

	class TileConfig;
	class Creature;

	inline constexpr int SPRITE_SIZE = 16; // cell of the smaller sheets
	// Default rendered tile size in pixels
	inline constexpr int DISPLAY_TILE_SIZE = 64;
	// The HUD's outer geometry, here rather than in Gui.cpp because two modules
	// need it: the renderer reserves room for the HUD, and the Gui fills it.
	//
	// Its rows run on a pitch of their own rather than on the map's tile grid.
	// A tile is as tall as the zoom makes it and a row of text is not, so a
	// pitch measured in tiles puts most of a row on nothing at one zoom and
	// overlaps at the next. Pixels between the tops of two rows of UI text
	inline constexpr int UI_TEXT_ROW_PITCH = 32;
	// The size the text and the title face are both loaded at. Every width
	// the interface measures follows from it.
	inline constexpr int UI_FONT_SIZE = 33;
	// What every panel is filled with before its frame and text go over it.
	inline constexpr Color UI_PANEL_FILL{ 30, 23, 21, 255 };
	// Gap below the frame's rule before the first row
	inline constexpr int GUI_TEXT_TOP_INSET = 2;
	inline constexpr int GUI_TEXT_ROWS = 8; // Text rows the HUD lays out

	// The bar sheet's cell. A bar is one text row tall, so a cell of this size
	// is drawn at its own resolution however the zoom moves, and only its width
	// is stretched. The sheet is loaded at this size, which is what keeps the
	// two equal.
	inline constexpr int GUI_BARS_CELL_SIZE = UI_TEXT_ROW_PITCH;

	// Opaque width of a bar's end plate, which is what its cell paints and the
	// rest of that cell leaves clear. A bar's trough runs between the two
	// plates, so this is the inset its contents take at each end.
	// BarSheetGeometryTest reads it back off the sheet, so art that changes the
	// plate fails rather than hiding a sliver of fill.
	inline constexpr int GUI_BAR_PLATE_WIDTH = 13;

	// What a bar is filled with. Its art darkens each of these, and the
	// bar's reading is written on top.
	inline constexpr Color GUI_BAR_GREEN{ 82, 128, 56, 255 };
	inline constexpr Color GUI_BAR_AMBER{ 158, 104, 38, 255 };
	inline constexpr Color GUI_BAR_RED{ 176, 58, 44, 255 };

	// What a panel keeps free of text on its left and on its right, in pixels
	// at every zoom of the map.
	inline constexpr int UI_PANEL_SIDE_BORDER = 64;
	// The same above its first row of text and below its last.
	inline constexpr int UI_PANEL_ROW_BORDER = 64;

	// What the widest menus keep clear at each edge of the window: the death
	// screen, the name, the ability scores and the thief skills.
	inline constexpr int UI_WINDOW_MARGIN = 128;

	// The side of one cell of the frame's art, drawn at its own size at every
	// zoom of the map.
	inline constexpr int GUI_FRAME_CELL_SIZE = 64;

	// A frame edge paints a rule across part of its cell and leaves the rest
	// transparent, so a panel's interior begins where the rule ends and not
	// where the cell does. Measured off assets/GUI/Frame.png at its native
	// cell: the top edge paints rows 1 to 28, the bottom edge rows 33 to 60,
	// the left edge columns 1 to 29, and the divider columns 17 to 46.
	inline constexpr int GUI_FRAME_TOP_RULE_DEPTH = 29;
	inline constexpr int GUI_FRAME_BOTTOM_RULE_DEPTH = 31;
	// Across a vertical rule. The left edge paints its cell's first columns,
	// the right edge its last, and a divider from the point it is aimed at.
	inline constexpr int GUI_FRAME_RULE_WIDTH = 30;

	// Top of one text row inside a panel whose frame begins at panelTopY. Row 0
	// sits directly below the border.
	//
	// Example:
	//
	//   panel_text_row_y(0, 0);    // -> 64,  first row under the border
	//   panel_text_row_y(0, 10);   // -> 384
	[[nodiscard]] inline constexpr int panel_text_row_y(int panelTopY, int row)
	{
		return panelTopY + UI_PANEL_ROW_BORDER + row * UI_TEXT_ROW_PITCH;
	}

	// The row a screen y falls in: the inverse of panel_text_row_y, and what
	// every mouse hit test in a panel or menu asks.
	//
	// It answers negative above the first row rather than clamping, so a caller
	// can tell "the pointer is on the frame" from "the pointer is on the first
	// entry". Division is floored for that reason - truncation rounds toward
	// zero and would report row 0 for a pixel sitting above row 0.
	//
	// Example, a panel at the top of the screen:
	//
	//   panel_text_row_y(0, 3);        // -> 160, the top of row 3
	//   panel_text_row_at_y(0, 160);   // -> 3
	//   panel_text_row_at_y(0, 191);   // -> 3,  still inside row 3
	//   panel_text_row_at_y(0, 63);    // -> -1, on the frame, not in a row
	[[nodiscard]] inline constexpr int panel_text_row_at_y(
		int panelTopY,
		int screenY)
	{
		const int offsetFromFirstRow =
			screenY - panelTopY - UI_PANEL_ROW_BORDER;
		if (offsetFromFirstRow < 0)
		{
			return (offsetFromFirstRow - (UI_TEXT_ROW_PITCH - 1)) /
				UI_TEXT_ROW_PITCH;
		}
		return offsetFromFirstRow / UI_TEXT_ROW_PITCH;
	}

	// How many text rows fit between a panel's top and bottom borders.
	// Callers that can overflow ask this rather than assuming their content
	// fits.
	//
	// Example:
	//
	//   panel_text_rows_that_fit(896, 14);  // -> 24
	[[nodiscard]] inline constexpr int panel_text_rows_that_fit(
		int panelHeight,
		int fontSize)
	{
		const int usablePixels =
			panelHeight - 2 * UI_PANEL_ROW_BORDER - fontSize;
		return usablePixels < 0 ? 0 : usablePixels / UI_TEXT_ROW_PITCH + 1;
	}

	// How tall a panel holding this many text rows is, borders included.
	//
	// Example:
	//
	//   panel_height_for_rows(11, 33);   // -> 481
	[[nodiscard]] inline constexpr int panel_height_for_rows(
		int rows,
		int fontSize)
	{
		return 2 * UI_PANEL_ROW_BORDER + (rows - 1) * UI_TEXT_ROW_PITCH +
			fontSize;
	}

	// How wide a panel holding text of this measured width is, borders
	// included.
	//
	// Example:
	//
	//   panel_width_for_text(487);     // -> 615
	[[nodiscard]] inline constexpr int panel_width_for_text(int textWidth)
	{
		return 2 * UI_PANEL_SIDE_BORDER + textWidth;
	}

	// The part of a panel its text stands in, across, in pixels of the
	// screen.
	struct TextColumn
	{
		// Its first pixel, counted from the left of the window.
		int left{ 0 };
		// How many pixels a line of text may take.
		int width{ 0 };

		// The first pixel past it.
		[[nodiscard]] int right() const;
	};

	// Where a panel's text begins and how wide it may be.
	//
	// Example, a panel 1024 pixels wide that begins at 128:
	//
	//   const TextColumn column = panel_text_column(128, 1024);
	//   column.left;      // -> 192
	//   column.width;     // -> 896
	//   column.right();   // -> 1088
	[[nodiscard]] TextColumn panel_text_column(int panelLeft, int panelWidth);

	// Map-tile rows reserved at the bottom for the HUD.
	//
	// Derived rather than fixed. The HUD holds a constant amount of text, so
	// the pixels it needs do not change with zoom; the number of tile rows
	// covering them therefore must. A fixed count is right at one tile size and
	// wrong at every other: at a smaller tile the rows it fails to cover draw
	// off the bottom of the screen, and at a larger one it takes map rows the
	// text has no use for.
	//
	// Example:
	//
	//   gui_reserve_rows(64, 33);   // -> 5, the size the game ships at
	//   gui_reserve_rows(16, 33);   // -> 20
	//   gui_reserve_rows(96, 33);   // -> 4
	[[nodiscard]] inline constexpr int gui_reserve_rows(
		int tileSize,
		int fontSize)
	{
		// The frame's two rules, then the rows between them; the last row needs
		// only the font's height. The rules are reserved as drawn, since a
		// whole cell at each end wastes two rows at 64px.
		const int neededPixels = GUI_FRAME_TOP_RULE_DEPTH + GUI_TEXT_TOP_INSET +
			(GUI_TEXT_ROWS - 1) * UI_TEXT_ROW_PITCH + fontSize +
			GUI_FRAME_BOTTOM_RULE_DEPTH;
		return (neededPixels + tileSize - 1) / tileSize;
	}

	struct ScreenMetrics
	{
		int tile_w{};
		int tile_h{};
		int map_cols{};
		int map_rows{};
		int gui_rows{};
		int window_w{};
		int window_h{};
	};

	struct ColorPair
	{
		Color foreground{};
		Color background{};
	};

	// Holds one sprite sheet (optionally two frames for animation).
	struct SpriteSheet
	{
		Texture2D frame0{};
		Texture2D frame1{};
		// source pixel size of one cell in this sheet
		int cellSize{ SPRITE_SIZE };
		int tilesPerRow{ 0 };
		int tilesPerCol{ 0 };
		bool animated{ false };
		bool loaded{ false };
		std::string_view name{};
	};

	class Renderer
	{
		bool initialized{ false };

		int tileSize{ DISPLAY_TILE_SIZE };

		Vector2D camera{};

		float shakeTrauma{ 0.0f };
		Vector2D shakeOffset{};

		RenderTexture2D lightMask{};
		bool lightMaskLoaded{ false };
		// The layered sheet every class draws from; see AdventurerLayer.h.
		Texture2D adventurer{};
		// The player's facing, walk and current action.
		PlayerMotion motion{};
		// The fighter's sheets in FighterSheet's order, first the padded
		// coat's and then plate mail's; fighter_texture reads them.
		std::array<Texture2D, 2 * FIGHTER_SHEET_COUNT> fighterSheets{};
		// The loaded sheet for the armour worn.
		//
		// Example:
		//   fighter_texture(FighterSheet::CAST, true);
		//   // -> the texture of HumanPlateCast.png
		[[nodiscard]] const Texture2D& fighter_texture(
			FighterSheet sheet,
			bool isPlate) const;
		// Draws a human or dwarf fighter into destination, the figure's
		// tile: its walk, swing, shot or cast, and what it wears.
		// draw_adventurer calls it; see FighterSprite.cpp.
		//
		// Example, a human fighter in plate with a sword, facing east:
		//   draw_fighter(player, tileRectangle, WalkFrame{}, GetTime());
		//   // -> the plate sheet's standing pose, two tiles wide, centred
		void draw_fighter(
			const Creature& player,
			Rectangle destination,
			WalkFrame walk,
			double now) const;

		std::array<SpriteSheet, static_cast<std::size_t>(TileSheet::COUNT)>
			sheets{};
		// Set by the first call to load a sheet.
		bool sheetsLoaded{ false };
		// The sheet a size is read from. Refuses, by assertion, a sheet nobody
		// loaded, whose size would read as 0.
		//
		// Example:
		//   loaded_sheet(TileSheet::SHEET_FRAME).tilesPerRow;   // -> 3
		[[nodiscard]] const SpriteSheet& loaded_sheet(TileSheet sheet) const;

		Font textFont{};
		Font titleFont{};
		int fontSize{ 0 };

		int currentAnimFrame{ 0 };
		double lastAnimToggle{ 0.0 };

		// Between begin_frame and end_frame. Game::tick is the one caller of
		// both.
		bool frameOpen{ false };

		void load_sheet(
			TileSheet id,
			std::string_view name,
			std::string_view path0,
			std::string_view path1,
			int cellSize);
		void load_sheet_static(
			TileSheet id,
			std::string_view name,
			std::string_view path,
			int cellSize);

	public:
		Renderer() = default;
		~Renderer() = default;

		Renderer(const Renderer&) = delete;
		Renderer& operator=(const Renderer&) = delete;
		Renderer(Renderer&&) = delete;
		Renderer& operator=(Renderer&&) = delete;

		void init();
		void shutdown();

		// Loads every picture the game draws: the sheets of tiles and the
		// player's figures. Refuses, by assertion, a folder without the
		// fighter's pictures.
		//
		// Example:
		//   renderer.load_art(Paths::ASSETS_DIR);
		//   renderer.sheet_is_loaded(TileSheet::SHEET_WALL);   // -> true
		void load_art(std::string_view artFolder);

		// Loads one sheet of tiles and nothing else. Refuses, by assertion, a
		// sheet that has no file of its own.
		//
		// Example:
		//   const std::string_view folder = Paths::ASSETS_DIR;
		//   renderer.load_tile_sheet(folder, TileSheet::SHEET_FRAME);
		//   renderer.get_loaded_sheet_count();   // -> 1
		//   renderer.load_tile_sheet(folder, TileSheet::SHEET_GUI1);
		//   // aborts: GUI1 is the second frame of GUI0
		void load_tile_sheet(std::string_view artFolder, TileSheet sheet);

		// Loads the face text is drawn in and the face titles are drawn in,
		// both at one size.
		//
		// Example:
		//   renderer.load_fonts(
		//       Paths::TEXT_FONT,
		//       Paths::TITLE_FONT,
		//       UI_FONT_SIZE);
		//   renderer.get_font_size();   // -> UI_FONT_SIZE
		void load_fonts(
			std::string_view textFontPath,
			std::string_view titleFontPath,
			int size);

		// Opens the one frame of a game tick: everything drawn until end_frame
		// lands on it. Game::tick owns the pair, so a menu or a view only
		// draws. Refuses, by assertion, a frame opened while one is already
		// open.
		//
		// Example:
		//   renderer.begin_frame(); // the screen is cleared to black
		//   renderer.begin_frame();
		//   // aborts: "begin_frame: a frame is already open"
		void begin_frame();

		// Closes the frame and moves input on, so a press read during it is
		// past for the next tick's reader. Refuses, by assertion, a close with
		// no frame open.
		//
		// Example:
		//   renderer.begin_frame();
		//   renderer.end_frame();
		//   // drawn, shown, and IsKeyPressed is false for a held key
		//   renderer.end_frame(); // aborts: "end_frame: no frame is open"
		void end_frame();

		// Points drawing at the whole screen again after an error left it in
		// the middle: drawing into a picture, cutting to a part of the screen,
		// or mixing colours. The frame stays open. Refuses, by assertion, a
		// call with no frame open.
		//
		// Example:
		//   renderer.begin_light_mask(); // everything lands on the mask
		//   renderer.reset_drawing_modes();
		//   // everything lands on the screen
		void reset_drawing_modes();

		// World-space tile drawing (camera offset applied)
		void draw_tile(Vector2D gridPos, TileRef tile, Color tint) const;
		// Draws the player in its current pose with what it wears, and
		// advances its walk. False, with the motion reset, asks the caller
		// to draw the ordinary tile: a display tile outside the four
		// classes' human and dwarf cells, or no adventurer sheet loaded.
		//
		// Example:
		//   renderer.draw_adventurer(player);   // a fighter, sheet loaded
		//   // -> true
		//   renderer.draw_adventurer(polymorphed);   // another sheet's tile
		//   // -> false
		bool draw_adventurer(const Creature& player);
		// Starts an action from tile from toward tile to, read at the next
		// draw. A target on the same tile keeps the facing. Combat never
		// waits for the frames.
		//
		// Example:
		//   renderer.play_action(PlayerAction::SHOOT, { 2, 2 }, { 6, 2 });
		//   // -> the shot plays, facing east
		void play_action(PlayerAction action, Vector2D from, Vector2D to);
		// The player's current action and facing, as play_action and the
		// walk left them.
		//
		// Example:
		//   renderer.play_action(PlayerAction::CAST, { 2, 2 }, { 2, 5 });
		//   renderer.get_player_motion().action;   // -> PlayerAction::CAST
		//   renderer.get_player_motion().facing.row();   // -> 0, south
		[[nodiscard]] const PlayerMotion& get_player_motion() const;
		// World-space tile drawing with a sub-tile pixel offset (e.g. open
		// doors pushed to side)
		void draw_tile_offset(
			Vector2D gridPos,
			int pixelOffsetX,
			int pixelOffsetY,
			TileRef tile,
			Color tint) const;
		// World-space, always frame0 (no animation)
		void draw_tile_static(Vector2D gridPos, TileRef tile, Color tint) const;

		// Screen-space drawing (no camera offset)
		void draw_tile_screen(Vector2D screenPos, TileRef tile) const;
		void draw_tile_screen_color(
			Vector2D screenPos,
			TileRef tile,
			Color tint) const;
		void draw_tile_screen_color_sized(
			Vector2D screenPos,
			int size,
			TileRef tile,
			Color tint) const;
		// One tile stretched to fill a rectangle, in a tint. The HUD's bars use
		// it: their height is a text row and their width is whatever the panel
		// leaves, so a bar's art is drawn at its own height and stretched
		// across.
		void draw_tile_screen_color_rect(
			Vector2D screenPos,
			int width,
			int height,
			TileRef tile,
			Color tint) const;

		// Screen-space drawing at an explicit pixel size (used by tile picker).
		void draw_tile_screen_sized(
			Vector2D screenPos,
			TileRef tile,
			int displaySize) const;
		void draw_text(
			Vector2D screenPos,
			std::string_view text,
			ColorPairId colorPair) const;
		void draw_text_color(
			Vector2D screenPos,
			std::string_view text,
			Color color) const;
		// Draws words in the title face, such as the pack's tabs. Their width
		// is measure_title's; measure_text answers for the other face. A
		// panel's title goes through draw_panel_title, which gives it a plate.
		//
		// Example:
		//   renderer.draw_title(
		//       Vector2D{ 128, 64 },
		//       "Equipment",
		//       ColorPairId::HIGHLIGHT_COLOR);
		void draw_title(
			Vector2D screenPos,
			std::string_view title,
			ColorPairId colorPair) const;

		// Draws a panel: the dark fill, the wooden frame round it, and the
		// shadow the frame casts on the fill. The corners are set against the
		// edges and the runs between them are tiled, so the frame closes on
		// any rectangle.
		void draw_frame(
			Vector2D screenPos,
			int width,
			int height,
			const TileConfig& tileConfig) const;

		void set_camera_center(
			int world_tile_x,
			int world_tile_y,
			int map_w,
			int map_h);
		void zoom_in();
		void zoom_out();

		// Screen shake: add trauma [0..1]. Decays automatically each frame.
		void add_trauma(float amount);

		// Dynamic lighting: fill darkness then punch light cones, multiply onto
		// screen.
		void begin_light_mask();
		void add_light_quad(int screenX, int screenY, Color tileColor);
		void apply_light_mask();

		// The two colours of a pair, read from the one table that holds them.
		//
		// Example:
		//   Renderer::get_color_pair(ColorPairId::WHITE_BLACK).foreground;
		//   // -> the ivory most text is drawn in
		[[nodiscard]] static ColorPair get_color_pair(ColorPairId pair);
		[[nodiscard]] ScreenMetrics metrics() const;
		[[nodiscard]] int measure_text(std::string_view text) const;
		// How wide draw_title draws a title, in pixels.
		[[nodiscard]] int measure_title(std::string_view title) const;
		// The longest prefix of text that fits in maxWidth pixels, cut at a
		// space when there is one so a word is not split across a boundary.
		// Text that already fits comes back unchanged, trailing space included,
		// because that space separates it from whatever is drawn beside it.
		//
		// Example at a width of 300 pixels. A round number on purpose: a real
		// panel's width quoted here is wrong as soon as that panel moves.
		//
		//   fit_text_to_width("You are now Well Fed.", 300);
		//   // -> "You are now Well Fed."
		//   // fits, so it is returned whole
		//
		//   fit_text_to_width(
		//       "mail, long sword, shield, long bow, fireball scroll.",
		//       300);
		//   // -> "mail, long sword,"
		//   // cut at a space, never mid-word
		//
		// The log panel wraps rather than truncating - see draw_log_part in
		// Gui.cpp - so a long message there runs onto the next row instead of
		// losing its tail.
		//
		// The cut lands on a space, so a caller that needs the tail of a string
		// rather than its head - an input field showing what was just typed -
		// wants to limit what it accepts instead of truncating what it draws.
		[[nodiscard]] std::string fit_text_to_width(
			std::string_view text,
			int maxWidth) const;

		[[nodiscard]] bool is_initialized() const { return initialized; }

		[[nodiscard]] int get_tile_size() const { return tileSize; }

		[[nodiscard]] int get_font_size() const { return fontSize; }

		// Tile rows the HUD needs at the current zoom. Everything that splits
		// the screen between map and HUD asks this rather than assuming a
		// number.
		[[nodiscard]] int get_gui_reserve_rows() const
		{
			return gui_reserve_rows(tileSize, fontSize);
		}

		// The window's size as raylib reports it, which can be smaller than the
		// size asked for; the tile counts are the whole tiles that fit in it.
		[[nodiscard]] int get_screen_width() const { return GetScreenWidth(); }

		[[nodiscard]] int get_screen_height() const
		{
			return GetScreenHeight();
		}

		[[nodiscard]] int get_viewport_cols() const
		{
			return get_screen_width() / tileSize;
		}

		[[nodiscard]] int get_viewport_rows() const
		{
			return get_screen_height() / tileSize;
		}

		[[nodiscard]] int get_camera_x() const
		{
			return camera.x + shakeOffset.x;
		}

		[[nodiscard]] int get_camera_y() const
		{
			return camera.y + shakeOffset.y;
		}

		// A loaded sheet's size in cells. Both refuse, by assertion, a sheet
		// nobody loaded.
		//
		// Example:
		//   renderer.get_sheet_cols(TileSheet::SHEET_FRAME);   // -> 3
		//   Renderer{}.get_sheet_cols(TileSheet::SHEET_FRAME);
		//   // aborts: "the sheet was never loaded"
		[[nodiscard]] int get_sheet_cols(TileSheet sheet) const;
		[[nodiscard]] int get_sheet_rows(TileSheet sheet) const;
		// Source pixel size of one cell in this sheet, 16 or 64. It refuses
		// what the two above refuse.
		// Editors use it to draw tiles at an integer scale.
		[[nodiscard]] int get_sheet_cell_size(TileSheet sheet) const;
		[[nodiscard]] bool sheet_is_loaded(TileSheet sheet) const;
		[[nodiscard]] std::string_view get_sheet_name(TileSheet sheet) const;
		[[nodiscard]] int get_loaded_sheet_count() const;
	};

	// The text column of a panel that fills the window.
	//
	// Example, in a window 1280 pixels wide:
	//
	//   window_text_column(renderer).width;   // -> 1152
	[[nodiscard]] TextColumn window_text_column(const Renderer& renderer);

	// Where a line of text begins on a panel that fills the window. The rows
	// count from 0 at the top.
	//
	// Example:
	//
	//   renderer.draw_text(
	//       window_text_place(renderer, 3), // -> 64, 160
	//       "Name: Player",
	//       ColorPairId::WHITE_BLACK);
	[[nodiscard]] Vector2D window_text_place(const Renderer& renderer, int row);

} // namespace CppRL
