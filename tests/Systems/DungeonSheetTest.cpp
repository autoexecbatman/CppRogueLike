// file: DungeonSheetTest.cpp
// The dungeon sheet's variant and frame choice. Expected cells come from
// tools/dungeon/generate.py, which draws the sheet: walls in rows 0-2 as two
// sets of six columns, floor in rows 3-5 as five sets of three, the corridor
// in row 6 as 16 variants, water from row 7 with 16 frames a row, and a second
// copy of the water 16 columns right and 16 rows down for the odd quadrants.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=DungeonSheetTest.*

#include <gtest/gtest.h>

#include <set>

#include "src/DungeonSheet.h"
#include "src/TileRef.h"
#include "src/Vector2D.h"

namespace CppRL
{
	namespace
	{
		constexpr int SCANNED_SIDE{ 32 };

		// Every column the tile draws from over a square of world positions.
		std::set<int> columns_drawn(TileRef tile)
		{
			std::set<int> columns{};
			for (int row = 0; row < SCANNED_SIDE; ++row)
			{
				for (int col = 0; col < SCANNED_SIDE; ++col)
				{
					columns.insert(
						dungeon_cell(tile, Vector2D{ col, row }, 0.0).col);
				}
			}
			return columns;
		}

		TileRef dungeon(int col, int row)
		{
			return TileRef{ TileSheet::SHEET_DUNGEON, col, row };
		}
	} // namespace

	TEST(DungeonSheetTest, AWallJunctionComesFromBothSets)
	{
		// Column 4 of each six-column set, on the middle and last wall rows.
		EXPECT_EQ(columns_drawn(dungeon(4, 1)), (std::set<int>{ 4, 10 }));
		EXPECT_EQ(columns_drawn(dungeon(4, 2)), (std::set<int>{ 4, 10 }));
	}

	TEST(DungeonSheetTest, AFloorEdgeComesFromAllFiveSets)
	{
		// Column 0 of each three-column set, on the first and last floor rows.
		const std::set<int> westEdges{ 0, 3, 6, 9, 12 };
		EXPECT_EQ(columns_drawn(dungeon(0, 3)), westEdges);
		EXPECT_EQ(columns_drawn(dungeon(0, 5)), westEdges);
	}

	TEST(DungeonSheetTest, TheCorridorUsesAllSixteenVariants)
	{
		std::set<int> expected{};
		for (int variant = 0; variant < 16; ++variant)
		{
			expected.insert(variant);
		}
		EXPECT_EQ(columns_drawn(dungeon(0, 6)), expected);
	}

	TEST(DungeonSheetTest, StoneKeepsItsRowAndIgnoresTheClock)
	{
		const Vector2D somewhere{ 7, 11 };
		const TileRef early = dungeon_cell(dungeon(2, 5), somewhere, 0.0);
		const TileRef late = dungeon_cell(dungeon(2, 5), somewhere, 3.7);

		EXPECT_EQ(early, late);
		EXPECT_EQ(early.row, 5);
		EXPECT_EQ(early.col % 3, 2);
	}

	TEST(DungeonSheetTest, WaterAdvancesEightFramesASecondAndWraps)
	{
		const Vector2D evenCell{ 0, 0 };

		EXPECT_EQ(dungeon_cell(dungeon(0, 7), evenCell, 0.0).col, 0);
		EXPECT_EQ(dungeon_cell(dungeon(0, 7), evenCell, 0.125).col, 1);
		EXPECT_EQ(dungeon_cell(dungeon(0, 7), evenCell, 1.0).col, 8);
		EXPECT_EQ(dungeon_cell(dungeon(0, 7), evenCell, 2.0).col, 0);
	}

	TEST(DungeonSheetTest, WaterKeepsItsShorelineRow)
	{
		EXPECT_EQ(dungeon_cell(dungeon(0, 12), Vector2D{ 0, 0 }, 0.0).row, 12);
	}

	TEST(DungeonSheetTest, AnOddColumnDrawsTheRightQuadrant)
	{
		const TileRef cell =
			dungeon_cell(dungeon(0, 12), Vector2D{ 3, 2 }, 1.0);

		EXPECT_EQ(cell.col, 8 + 16);
		EXPECT_EQ(cell.row, 12);
	}

	TEST(DungeonSheetTest, AnOddRowDrawsTheLowerQuadrant)
	{
		const TileRef cell =
			dungeon_cell(dungeon(0, 7), Vector2D{ 0, 1 }, 0.25);

		EXPECT_EQ(cell.col, 2);
		EXPECT_EQ(cell.row, 7 + 16);
	}
} // namespace CppRL
