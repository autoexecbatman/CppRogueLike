// file: PanelRowGeometryTest.cpp
//
// The two directions of one map: a panel text row to its pixel, and a pixel back
// to its row.
//
// Every full-screen panel and menu lays its text out on UI_TEXT_ROW_PITCH.
// panel_text_row_y says where a row is drawn, and panel_text_row_at_y which row
// a mouse click hit. The two are inverses for every row, so the row under the
// pointer is the row the menu selects. Across, panel_text_column says where a
// panel's text begins and ends.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=PanelRowGeometryTest.*

#include <gtest/gtest.h>

#include <array>

#include "src/Renderer.h"

namespace CppRL
{

	namespace
	{
		constexpr int PANEL_TOPS[] = { 0, 64, 193 };
	} // namespace

	// The property: a pixel taken from a row maps back to that row.
	TEST(PanelRowGeometryTest, ARowsTopPixelMapsBackToThatRow)
	{
		for (int panelTop : PANEL_TOPS)
		{
			for (int row = 0; row < 12; ++row)
			{
				const int topPixel = panel_text_row_y(panelTop, row);
				EXPECT_EQ(panel_text_row_at_y(panelTop, topPixel), row)
					<< "panel top " << panelTop << ", row " << row;
			}
		}
	}

	// And so does every pixel inside it, which is what a pointer actually lands
	// on.
	TEST(PanelRowGeometryTest, EveryPixelInsideARowMapsToThatRow)
	{
		for (int row = 0; row < 12; ++row)
		{
			const int topPixel = panel_text_row_y(0, row);
			for (int offset = 0; offset < UI_TEXT_ROW_PITCH; ++offset)
			{
				EXPECT_EQ(panel_text_row_at_y(0, topPixel + offset), row)
					<< "row " << row << ", " << offset << " pixels down";
			}
		}
	}

	// Above the first row the answer is negative, so a caller can tell "not in
	// the list" from "the first entry". Truncating division reports 0 for the
	// pixel just above row 0, which is the whole of this test.
	TEST(PanelRowGeometryTest, APixelAboveTheFirstRowIsNegative)
	{
		const int firstRowTop = panel_text_row_y(0, 0);

		EXPECT_LT(panel_text_row_at_y(0, firstRowTop - 1), 0)
			<< "the pixel one above the first row read as being inside it";
		EXPECT_LT(panel_text_row_at_y(0, 0), 0)
			<< "the top of the panel frame read as a text row";
	}

	// The first row clears the frame's top beam, and the rows after it stand a
	// pitch apart.
	TEST(PanelRowGeometryTest, RowsBeginUnderTheBeamAndStandAPitchApart)
	{
		EXPECT_GE(panel_text_row_y(0, 0), GUI_FRAME_TOP_RULE_DEPTH);
		EXPECT_EQ(
			panel_text_row_y(0, 4) - panel_text_row_y(0, 3),
			UI_TEXT_ROW_PITCH);
	}

	// A panel sized for a number of rows holds that many and not one more.
	TEST(PanelRowGeometryTest, APanelSizedForItsRowsHoldsExactlyThose)
	{
		for (int rows = 1; rows <= 12; ++rows)
		{
			const int height = panel_height_for_rows(rows, UI_FONT_SIZE);
			EXPECT_EQ(panel_text_rows_that_fit(height, UI_FONT_SIZE), rows);
			EXPECT_EQ(
				panel_text_rows_that_fit(height - 1, UI_FONT_SIZE),
				rows - 1);
		}
	}

	// Text of the measured width stands between the two side beams.
	TEST(PanelRowGeometryTest, APanelSizedForItsTextClearsBothSideBeams)
	{
		constexpr int TEXT_WIDTH{ 487 };
		const int width = panel_width_for_text(TEXT_WIDTH);
		const int textRight = UI_PANEL_SIDE_BORDER + TEXT_WIDTH;
		EXPECT_GE(UI_PANEL_SIDE_BORDER, GUI_FRAME_RULE_WIDTH);
		EXPECT_LE(textRight, width - GUI_FRAME_RULE_WIDTH);
		EXPECT_EQ(width - textRight, UI_PANEL_SIDE_BORDER);
	}

	// A panel's text keeps the side border on its left and on its right,
	// wherever the panel begins and however wide it is.
	TEST(PanelRowGeometryTest, TheTextColumnKeepsTheBorderOnBothSides)
	{
		constexpr std::array PANEL_LEFTS{ 0, 128, 391 };
		constexpr std::array PANEL_WIDTHS{ 448, 1024, 1920 };
		for (const int panelLeft : PANEL_LEFTS)
		{
			for (const int panelWidth : PANEL_WIDTHS)
			{
				const TextColumn column =
					panel_text_column(panelLeft, panelWidth);
				const int panelRight = panelLeft + panelWidth;
				EXPECT_EQ(column.left - panelLeft, UI_PANEL_SIDE_BORDER)
					<< "the text begins at " << column.left << " in a panel at "
					<< panelLeft;
				EXPECT_EQ(panelRight - column.right(), UI_PANEL_SIDE_BORDER)
					<< "the text ends at " << column.right()
					<< " in a panel that ends at " << panelRight;
			}
		}
	}

	// A panel made for a text gives that text all the room it asked for.
	TEST(PanelRowGeometryTest, APanelSizedForItsTextHasAColumnThatWide)
	{
		constexpr int TEXT_WIDTH{ 487 };
		const int width = panel_width_for_text(TEXT_WIDTH);
		EXPECT_EQ(panel_text_column(128, width).width, TEXT_WIDTH);
	}

} // namespace CppRL
