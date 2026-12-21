// file: BestiarySheetTest.cpp
// The bestiary sheet's facing and frame choice. Expected cells come from
// tools/monsters: pack.py gives each monster a block of 16 frames across and 8
// facings down, and render.py keys the motion for 12 frames a second.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=BestiarySheetTest.*

#include <gtest/gtest.h>

#include "src/BestiarySheet.h"
#include "src/Facing.h"
#include "src/TileRef.h"

namespace CppRL
{
	namespace
	{
		// A block away from the sheet's corner, so a lost offset shows.
		constexpr TileRef BLOCK{ TileSheet::SHEET_BESTIARY, 32, 24 };
	} // namespace

	TEST(BestiarySheetTest, EachFacingDrawsItsOwnRowOfTheBlock)
	{
		for (int turns = 0; turns < 8; ++turns)
		{
			const TileRef cell = bestiary_cell(BLOCK, Facing{ turns }, 0.0, 0);

			EXPECT_EQ(cell.sheet, TileSheet::SHEET_BESTIARY);
			EXPECT_EQ(cell.col, 32);
			EXPECT_EQ(cell.row, 24 + turns);
		}
	}

	TEST(BestiarySheetTest, TheIdleAdvancesTwelveFramesASecond)
	{
		EXPECT_EQ(bestiary_cell(BLOCK, Facing{}, 0.5, 0).col, 32 + 6);
		EXPECT_EQ(bestiary_cell(BLOCK, Facing{}, 1.0, 0).col, 32 + 12);
	}

	TEST(BestiarySheetTest, TheIdleWrapsInsideTheBlock)
	{
		// 1.25 seconds is frame 15, the last; 1.5 is frame 18, which wraps.
		EXPECT_EQ(bestiary_cell(BLOCK, Facing{}, 1.25, 0).col, 32 + 15);
		EXPECT_EQ(bestiary_cell(BLOCK, Facing{}, 1.5, 0).col, 32 + 2);
	}

	TEST(BestiarySheetTest, TheIdShiftsTheCycleAndWraps)
	{
		EXPECT_EQ(bestiary_cell(BLOCK, Facing{}, 0.0, 5).col, 32 + 5);
		EXPECT_EQ(bestiary_cell(BLOCK, Facing{}, 0.0, 21).col, 32 + 5);
		// Frame 15 shifted by two passes the end of the block.
		EXPECT_EQ(bestiary_cell(BLOCK, Facing{}, 1.25, 2).col, 32 + 1);
	}
} // namespace CppRL
