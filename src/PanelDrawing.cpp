// file: PanelDrawing.cpp

#include <cassert>

#include <raylib.h>

#include "PanelDrawing.h"
#include "Renderer.h"
#include "Vector2D.h"

namespace CppRL
{

	namespace
	{
		// How far a beam's shadow reaches into the panel, in pixels.
		constexpr int SHADOW_DEPTH = 48;
		// Beside the beam it takes six tenths of the light, at its end none.
		constexpr Color SHADOW_AT_THE_BEAM{ 0, 0, 0, 153 };
		constexpr Color SHADOW_AT_ITS_END{ 0, 0, 0, 0 };
	} // namespace

	void draw_panel_shadow(Vector2D topLeft, int width, int height)
	{
		assert(
			width >= SHADOW_DEPTH && height >= SHADOW_DEPTH &&
			"draw_panel_shadow: the opening is smaller than the shadow");

		DrawRectangleGradientV(
			topLeft.x,
			topLeft.y,
			width,
			SHADOW_DEPTH,
			SHADOW_AT_THE_BEAM,
			SHADOW_AT_ITS_END);
		DrawRectangleGradientV(
			topLeft.x,
			topLeft.y + height - SHADOW_DEPTH,
			width,
			SHADOW_DEPTH,
			SHADOW_AT_ITS_END,
			SHADOW_AT_THE_BEAM);
		DrawRectangleGradientH(
			topLeft.x,
			topLeft.y,
			SHADOW_DEPTH,
			height,
			SHADOW_AT_THE_BEAM,
			SHADOW_AT_ITS_END);
		DrawRectangleGradientH(
			topLeft.x + width - SHADOW_DEPTH,
			topLeft.y,
			SHADOW_DEPTH,
			height,
			SHADOW_AT_ITS_END,
			SHADOW_AT_THE_BEAM);
	}

	void draw_divider_shadow(Vector2D topLeft, int height)
	{
		DrawRectangleGradientH(
			topLeft.x - SHADOW_DEPTH,
			topLeft.y,
			SHADOW_DEPTH,
			height,
			SHADOW_AT_ITS_END,
			SHADOW_AT_THE_BEAM);
		DrawRectangleGradientH(
			topLeft.x + GUI_FRAME_RULE_WIDTH,
			topLeft.y,
			SHADOW_DEPTH,
			height,
			SHADOW_AT_THE_BEAM,
			SHADOW_AT_ITS_END);
	}

	// end of file: PanelDrawing.cpp

} // namespace CppRL
