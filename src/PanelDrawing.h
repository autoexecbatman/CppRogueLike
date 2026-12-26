#pragma once

// file: PanelDrawing.h
//
// What the code draws on a panel by itself, from rectangles and gradients,
// with no art: the shadow its beams cast on it.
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
// Both functions draw into the frame that is open, so they need a window and
// belong between Renderer::begin_frame and Renderer::end_frame.

#include "Vector2D.h"

namespace CppRL
{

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

	// end of file: PanelDrawing.h

} // namespace CppRL
