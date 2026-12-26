// file: PanelDrawing.cpp

#include <cassert>
#include <string_view>

#include <raylib.h>

#include "Colors.h"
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

		// Where a title's plate begins below the top of its panel, how tall it
		// is, and how far it reaches past the title on each side, in pixels.
		constexpr int TITLE_PLATE_TOP = 5;
		constexpr int TITLE_PLATE_HEIGHT = 40;
		constexpr int TITLE_PLATE_MARGIN = 24;
		// The light falls on its top and left edge.
		constexpr int TITLE_PLATE_EDGE = 2;
		constexpr Color TITLE_PLATE_LIGHT_EDGE{ 196, 144, 72, 255 };
		constexpr Color TITLE_PLATE_DARK_EDGE{ 104, 68, 34, 255 };
		// Of a line of the title face, the pixels above a capital letter and
		// the letter's own height, its faint edge rows included.
		constexpr int CAPITAL_TOP = 5;
		constexpr int CAPITAL_HEIGHT = 18;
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

	void draw_panel_title(
		const Renderer& renderer,
		Vector2D topLeft,
		int panelWidth,
		std::string_view title,
		ColorPairId colorPair)
	{
		const int plateWidth =
			renderer.measure_title(title) + 2 * TITLE_PLATE_MARGIN;
		assert(
			plateWidth <= panelWidth - 2 * GUI_FRAME_RULE_WIDTH &&
			"draw_panel_title: the plate is wider than the top beam");

		const Vector2D plate{
			topLeft.x + (panelWidth - plateWidth) / 2,
			topLeft.y + TITLE_PLATE_TOP,
		};
		// Three rectangles, each inside the last: what stays uncovered of the
		// first two is the edges.
		DrawRectangle(
			plate.x,
			plate.y,
			plateWidth,
			TITLE_PLATE_HEIGHT,
			TITLE_PLATE_DARK_EDGE);
		DrawRectangle(
			plate.x,
			plate.y,
			plateWidth - TITLE_PLATE_EDGE,
			TITLE_PLATE_HEIGHT - TITLE_PLATE_EDGE,
			TITLE_PLATE_LIGHT_EDGE);
		DrawRectangle(
			plate.x + TITLE_PLATE_EDGE,
			plate.y + TITLE_PLATE_EDGE,
			plateWidth - 2 * TITLE_PLATE_EDGE,
			TITLE_PLATE_HEIGHT - 2 * TITLE_PLATE_EDGE,
			TITLE_PLATE_FACE);

		renderer.draw_title(
			Vector2D{
				plate.x + TITLE_PLATE_MARGIN,
				plate.y + (TITLE_PLATE_HEIGHT - CAPITAL_HEIGHT) / 2 -
					CAPITAL_TOP,
			},
			title,
			colorPair);
	}

	// end of file: PanelDrawing.cpp

} // namespace CppRL
