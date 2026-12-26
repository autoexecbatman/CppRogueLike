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
		// How wide the edges of a plate are, in pixels.
		constexpr int PLATE_EDGE = 2;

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
		constexpr PlateColors TITLE_PLATE_COLORS{
			.lightEdge = Color{ 196, 144, 72, 255 },
			.darkEdge = Color{ 104, 68, 34, 255 },
			.face = TITLE_PLATE_FACE,
		};
		// Of a line of the title face, the pixels above a capital letter and
		// the letter's own height, its faint edge rows included.
		constexpr int CAPITAL_TOP = 5;
		constexpr int CAPITAL_HEIGHT = 18;

		// How far a highlight fades out past each end of its text, and how
		// thick the line along its top and its bottom is, in pixels.
		constexpr int HIGHLIGHT_FADE = 32;
		constexpr int HIGHLIGHT_LINE_THICKNESS = 1;
		constexpr Color HIGHLIGHT_LINE = TITLE_PLATE_COLORS.lightEdge;

		// An arrowhead has this many lines, each a pixel wider on both sides
		// than the one nearer its tip.
		constexpr int ARROW_HEIGHT = 9;

		// The text face's letters stand low in their line, by this much.
		constexpr int TEXT_RAISE = 3;

		// Draws a strip that is even over its width and fades out past both
		// ends.
		void draw_fading_strip(
			Vector2D topLeft,
			int width,
			int height,
			Color color)
		{
			// The same colour, seen through: a fade towards black would show
			// as a dark rim.
			const Color gone{ color.r, color.g, color.b, 0 };
			DrawRectangleGradientH(
				topLeft.x - HIGHLIGHT_FADE,
				topLeft.y,
				HIGHLIGHT_FADE,
				height,
				gone,
				color);
			DrawRectangle(topLeft.x, topLeft.y, width, height, color);
			DrawRectangleGradientH(
				topLeft.x + width,
				topLeft.y,
				HIGHLIGHT_FADE,
				height,
				color,
				gone);
		}
	} // namespace

	void draw_plate(
		Vector2D topLeft,
		int width,
		int height,
		const PlateColors& colors)
	{
		// Three rectangles, each inside the last: what stays uncovered of the
		// first two is the edges.
		DrawRectangle(topLeft.x, topLeft.y, width, height, colors.darkEdge);
		DrawRectangle(
			topLeft.x,
			topLeft.y,
			width - PLATE_EDGE,
			height - PLATE_EDGE,
			colors.lightEdge);
		DrawRectangle(
			topLeft.x + PLATE_EDGE,
			topLeft.y + PLATE_EDGE,
			width - 2 * PLATE_EDGE,
			height - 2 * PLATE_EDGE,
			colors.face);
	}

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
		draw_plate(plate, plateWidth, TITLE_PLATE_HEIGHT, TITLE_PLATE_COLORS);

		renderer.draw_title(
			Vector2D{
				plate.x + TITLE_PLATE_MARGIN,
				plate.y + (TITLE_PLATE_HEIGHT - CAPITAL_HEIGHT) / 2 -
					CAPITAL_TOP,
			},
			title,
			colorPair);
	}

	void draw_highlight(Vector2D topLeft, int width)
	{
		draw_fading_strip(
			topLeft,
			width,
			UI_TEXT_ROW_PITCH,
			Renderer::get_color_pair(ColorPairId::HIGHLIGHT_COLOR).background);

		const int lowerLine =
			topLeft.y + UI_TEXT_ROW_PITCH - HIGHLIGHT_LINE_THICKNESS;
		for (const int lineTop : { topLeft.y, lowerLine })
		{
			draw_fading_strip(
				Vector2D{ topLeft.x, lineTop },
				width,
				HIGHLIGHT_LINE_THICKNESS,
				HIGHLIGHT_LINE);
		}
	}

	void draw_arrow(Vector2D middle, bool isPointingUp)
	{
		const int top = middle.y - ARROW_HEIGHT / 2;
		for (int line = 0; line < ARROW_HEIGHT; ++line)
		{
			const int fromTheTip =
				isPointingUp ? line : ARROW_HEIGHT - 1 - line;
			DrawRectangle(
				middle.x - fromTheTip,
				top + line,
				2 * fromTheTip + 1,
				1,
				HIGHLIGHT_LINE);
		}
	}

	int text_y_in_row(int rowTop, int fontSize)
	{
		return rowTop + (UI_TEXT_ROW_PITCH - fontSize) / 2 - TEXT_RAISE;
	}

	// end of file: PanelDrawing.cpp

} // namespace CppRL
