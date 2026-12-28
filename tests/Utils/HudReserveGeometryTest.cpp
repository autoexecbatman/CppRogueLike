// file: HudReserveGeometryTest.cpp
//
// What the HUD reserves at the bottom of the screen, against what it then draws
// inside that reservation.
//
// The panel is framed on all four sides and its text sits between the two
// horizontal rules. Those rules are art: a frame tile is 64 pixels and paints only
// part of itself, so the pixels a panel must clear are a fraction of the tile and
// not the whole of it. Reserving a whole tile for each rule silently costs the
// panel two rows of text at the shipping zoom, and reserving too little puts the
// last row under the bottom rule where it cannot be read.
//
// The property below is what makes either impossible to reintroduce: whatever
// gui_reserve_rows hands back has to be tall enough for every row GUI_TEXT_ROWS
// claims, at every zoom.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=HudReserveGeometryTest.*

#include <gtest/gtest.h>

#include <algorithm>

#include <raylib.h>

#include "src/Paths.h"
#include "src/Renderer.h"

namespace CppRL
{

	namespace
	{
		// The zooms the renderer actually offers, smallest to largest.
		constexpr int TILE_SIZES[] = { 16, 24, 32, 48, 64, 96 };

		// The font is loaded once at a fixed size and does not follow the zoom,
		// so these are sizes the HUD has shipped at rather than a function of
		// the tile.
		constexpr int FONT_SIZES[] = { 14, 16, 30, UI_FONT_SIZE };

		// Bottom of the last row of text the HUD lays out, measured from the
		// panel's top.
		int last_text_row_bottom(int fontSize)
		{
			return GUI_FRAME_TOP_RULE_DEPTH + GUI_TEXT_TOP_INSET +
				(GUI_TEXT_ROWS - 1) * UI_TEXT_ROW_PITCH + fontSize;
		}

		// Which pixels of one cell of the frame's sheet are painted, as the
		// first and the last column and row. The sheet is read off the disk,
		// which needs no window.
		struct PaintedCell
		{
			int firstCol{ GUI_FRAME_CELL_SIZE };
			int lastCol{ -1 };
			int firstRow{ GUI_FRAME_CELL_SIZE };
			int lastRow{ -1 };
		};

		// Example:
		//   painted_cell(1, 0).lastRow;   // -> 28, the top beam's last row
		PaintedCell painted_cell(int cellCol, int cellRow)
		{
			const Image sheet = LoadImage(
				Paths::resolve("assets/GUI/Frame.png").string().c_str());
			PaintedCell painted{};
			for (int row = 0; row < GUI_FRAME_CELL_SIZE; ++row)
			{
				for (int col = 0; col < GUI_FRAME_CELL_SIZE; ++col)
				{
					const Color pixel = GetImageColor(
						sheet,
						cellCol * GUI_FRAME_CELL_SIZE + col,
						cellRow * GUI_FRAME_CELL_SIZE + row);
					if (pixel.a > 0)
					{
						painted.firstCol = std::min(painted.firstCol, col);
						painted.lastCol = std::max(painted.lastCol, col);
						painted.firstRow = std::min(painted.firstRow, row);
						painted.lastRow = std::max(painted.lastRow, row);
					}
				}
			}
			UnloadImage(sheet);
			return painted;
		}
	} // namespace

	// The property: every row the HUD claims to lay out lands above the bottom
	// rule.
	TEST(HudReserveGeometryTest, EveryTextRowClearsTheBottomRule)
	{
		for (int tileSize : TILE_SIZES)
		{
			for (int fontSize : FONT_SIZES)
			{
				const int reservedPixels =
					gui_reserve_rows(tileSize, fontSize) * tileSize;
				const int firstPixelOfBottomRule =
					reservedPixels - GUI_FRAME_BOTTOM_RULE_DEPTH;

				EXPECT_LE(
					last_text_row_bottom(fontSize),
					firstPixelOfBottomRule)
					<< "the last of " << GUI_TEXT_ROWS
					<< " rows ran under the bottom rule, at tile " << tileSize
					<< " and font " << fontSize;
			}
		}
	}

	// And the reservation is a ceiling rather than merely enough: one tile row
	// fewer has to be too few. Without this the test above passes on a panel
	// that reserves half the screen, since a reservation that is too large
	// satisfies every row.
	TEST(HudReserveGeometryTest, OneTileRowFewerWouldNotFit)
	{
		for (int tileSize : TILE_SIZES)
		{
			for (int fontSize : FONT_SIZES)
			{
				const int neededPixels = last_text_row_bottom(fontSize) +
					GUI_FRAME_BOTTOM_RULE_DEPTH;
				const int oneRowFewer =
					(gui_reserve_rows(tileSize, fontSize) - 1) * tileSize;

				EXPECT_LT(oneRowFewer, neededPixels)
					<< "the HUD reserved a tile row it does not need, at tile "
					<< tileSize << " and font " << fontSize;
			}
		}
	}

	// The top edge is the sheet's middle cell in the first row, the bottom edge
	// the one in the last. Text placed against a beam clears these depths, so
	// art that changes a beam fails here rather than running text over it.
	TEST(HudReserveGeometryTest, TheRuleDepthsAreWhatTheArtPaints)
	{
		EXPECT_EQ(painted_cell(1, 0).lastRow + 1, GUI_FRAME_TOP_RULE_DEPTH);
		EXPECT_EQ(
			GUI_FRAME_CELL_SIZE - painted_cell(1, 2).firstRow,
			GUI_FRAME_BOTTOM_RULE_DEPTH);
	}

	// The left edge, the right edge and the divider all reach as far in as the
	// one width says.
	TEST(HudReserveGeometryTest, TheRuleIsAsWideAsTheArtPaintsIt)
	{
		EXPECT_EQ(painted_cell(0, 1).lastCol + 1, GUI_FRAME_RULE_WIDTH);
		EXPECT_EQ(
			GUI_FRAME_CELL_SIZE - painted_cell(2, 1).firstCol,
			GUI_FRAME_RULE_WIDTH);
		const PaintedCell divider = painted_cell(1, 1);
		EXPECT_EQ(divider.lastCol - divider.firstCol + 1, GUI_FRAME_RULE_WIDTH);
	}

	// A rule is a fraction of its cell, so reserving a whole cell for each one
	// wastes the rest. This pins the size the game ships at: five tile rows
	// hold eight rows of text, where reserving two whole tiles holds six.
	TEST(
		HudReserveGeometryTest,
		TheShippingZoomReservesFiveRowsForEightLinesOfText)
	{
		EXPECT_EQ(gui_reserve_rows(64, UI_FONT_SIZE), 5);
		EXPECT_EQ(GUI_TEXT_ROWS, 8);

		const int wholeTileReserve = 64 + GUI_TEXT_TOP_INSET +
			(GUI_TEXT_ROWS - 1) * UI_TEXT_ROW_PITCH + 30 + 64;
		EXPECT_GT(wholeTileReserve, 5 * 64)
			<< "a whole tile an edge still fits, so this test no longer measures anything";
	}

} // namespace CppRL
