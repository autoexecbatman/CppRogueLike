#pragma once

// file: PanelDrawing.h
//
// What the code draws on a panel by itself, from rectangles and gradients,
// with no art: the shadow its beams cast on it, the plate its title stands
// on, and the highlight under the chosen row. The plate itself, in other
// colours, is also the cap of a key in KeyHints.h.
//
// A beam is a piece of the panel's wooden frame: one along each edge, and in
// the panel at the bottom of the screen the two dividers as well. The shadow is
// drawn on the fill and before any text, so it only ever darkens what the text
// stands on.
//
// Usage. Renderer::draw_frame shades every panel it draws, so a menu asks for
// nothing. A panel with a divider shades that itself, before drawing it:
//
//   ctx.renderer->draw_frame(Vector2D{ 0, 580 }, 1280, 320, tileConfig);
//   draw_divider_shadow(Vector2D{ 238, 609 }, 260);
//   // then the divider's art, 30 pixels wide, over columns 238 to 267
//
// A panel with a title draws it after its frame. A menu does that through
// BaseMenu::menu_draw_title:
//
//   draw_panel_title(
//       *ctx.renderer,
//       Vector2D{ 0, 0 }, // the panel's corner
//       1280,             // and its width
//       "INVENTORY",
//       ColorPairId::YELLOW_BLACK);
//
// The chosen row gets its highlight before its text, which is then drawn in
// ColorPairId::HIGHLIGHT_COLOR:
//
//   draw_highlight(Vector2D{ 64, 128 }, 1152);
//   ctx.renderer->draw_text(
//       Vector2D{ 64, text_y_in_row(128, fontSize) },
//       "Load Game",
//       ColorPairId::HIGHLIGHT_COLOR);
//
// Every function named draw_ draws into the frame that is open, so it needs a
// window and belongs between Renderer::begin_frame and Renderer::end_frame.
// text_y_in_row only calculates.

#include <string_view>

#include <raylib.h>

#include "Colors.h"
#include "Vector2D.h"

namespace CppRL
{

	class Renderer;

	// What a title is read on.
	inline constexpr Color TITLE_PLATE_FACE{ 44, 32, 27, 255 };

	// The colours of a flat plate that is lit from its upper left.
	struct PlateColors
	{
		Color lightEdge{};
		Color darkEdge{};
		Color face{};
	};

	// Draws such a plate: an even face with a light edge along its top and its
	// left and a dark one along its bottom and its right, 2 pixels each.
	//
	// Example, for the cap of a key:
	//   draw_plate(Vector2D{ 64, 812 }, 72, 36, colors);
	//   // the face covers 68 by 32 of its pixels, from 66, 814
	void draw_plate(
		Vector2D topLeft,
		int width,
		int height,
		const PlateColors& colors);

	// Shades the open part of a panel along all four of its edges. The shadow
	// is darkest at the edge and gone 48 pixels in.
	//
	// Example, for a panel whose beams leave 440 by 340 pixels open:
	//   draw_panel_shadow(Vector2D{ 67, 82 }, 440, 340);
	//   // the pixel at 67, 200 is less than half as bright as it was
	//   // the pixel at 287, 250 is as it was
	//
	// Refuses, by assertion, an opening narrower or lower than the shadow is
	// deep: the shadow would come out on the other side of the panel.
	void draw_panel_shadow(Vector2D topLeft, int width, int height);

	// Shades a panel on both sides of a divider, as deep as its edges are.
	// topLeft is where the divider's wood begins.
	//
	// Example, for a divider over columns 238 to 267:
	//   draw_divider_shadow(Vector2D{ 238, 609 }, 260);
	//   // columns 237 and 268 are darkest, 189 and 316 are as they were
	void draw_divider_shadow(Vector2D topLeft, int height);

	// Draws a panel's title on a plate that hangs over the middle of the top
	// beam and is as wide as the title needs. topLeft and panelWidth are the
	// panel's own, the ones its frame was drawn with.
	//
	// Example, for a panel that fills a window 1280 wide:
	//   draw_panel_title(
	//       renderer, Vector2D{ 0, 0 }, 1280, "TRADE", ColorPairId::RED_BLACK);
	//   // the plate stands on rows 5 to 44, the first text row is 64
	//
	// Refuses, by assertion, a plate that would cover the panel's corners. A
	// panel as wide as panel_width_for_text gives for the title has room.
	void draw_panel_title(
		const Renderer& renderer,
		Vector2D topLeft,
		int panelWidth,
		std::string_view title,
		ColorPairId colorPair);

	// Draws the highlight under one row of text: a bar as tall as the row,
	// with a gold line along its top and its bottom. topLeft and width are
	// the text's own column, over which the bar is even; past both ends it
	// fades out, inside the border a panel keeps free of text.
	//
	// Example, for a row across a panel that fills a window 1280 wide:
	//   draw_highlight(Vector2D{ 64, 128 }, 1152);
	//   // even over columns 64 to 1215, gone at 32 and at 1247
	void draw_highlight(Vector2D topLeft, int width);

	// Draws a small gold arrowhead that points up or down, 17 pixels wide and
	// 9 high, around a middle.
	//
	// Example, in the right border of a panel in a window 1280 wide:
	//   draw_arrow(Vector2D{ 1233, 144 }, true);
	//   // -> its tip is at 1233, 140
	void draw_arrow(Vector2D middle, bool isPointingUp);

	// Where a line in the text face is drawn so that all its letters stand
	// inside their row, clear of the highlight's two lines. rowTop is the
	// row's first pixel.
	//
	// Example, for the first row of a panel at the top of the window:
	//   text_y_in_row(64, 33);   // -> 61, the letters fill 66 to 93
	[[nodiscard]] int text_y_in_row(int rowTop, int fontSize);

	// end of file: PanelDrawing.h

} // namespace CppRL
