// file: MonsterConstitutionTableTest.cpp
// A monster's Constitution for a 3d6 roll, by its size. Each expectation is a
// row typed in by hand, in the column order Tiny, Small, Man-sized, Large,
// Huge, Gargantuan.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=MonsterConstitutionTableTest.*

#include <gtest/gtest.h>

#include <array>

#include "src/CreatureSize.h"
#include "src/MonsterAbilityTables.h"

namespace CppRL
{

	namespace
	{
		void expect_row(int roll, std::array<int, 6> expected)
		{
			for (
				std::size_t column = 0; column < ALL_CREATURE_SIZE.size();
				++column)
			{
				EXPECT_EQ(
					monster_constitution_score(
						roll,
						ALL_CREATURE_SIZE.at(column)),
					expected.at(column))
					<< "roll " << roll << ", "
					<< encode_creature_size(ALL_CREATURE_SIZE.at(column));
			}
		}
	} // namespace

	TEST(MonsterConstitutionTableTest, TheLowestRowHoldsItsScores)
	{
		expect_row(3, { 3, 5, 7, 9, 11, 13 });
	}

	TEST(MonsterConstitutionTableTest, TheRowBeforeTheMiddleHoldsItsScores)
	{
		expect_row(8, { 8, 10, 12, 14, 16, 18 });
	}

	// 9 to 12 are one row, so every roll in it reads the same scores.
	TEST(MonsterConstitutionTableTest, NineToTwelveAreOneRow)
	{
		for (int roll = 9; roll <= 12; ++roll)
		{
			expect_row(roll, { 9, 11, 13, 15, 17, 19 });
		}
	}

	TEST(MonsterConstitutionTableTest, TheRowAfterTheMiddleHoldsItsScores)
	{
		expect_row(13, { 10, 12, 14, 16, 18, 20 });
	}

	TEST(MonsterConstitutionTableTest, TheFifteenRowHoldsItsScores)
	{
		expect_row(15, { 12, 14, 16, 18, 20, 22 });
	}

	TEST(MonsterConstitutionTableTest, TheHighestRowHoldsItsScores)
	{
		expect_row(18, { 15, 17, 19, 21, 23, 25 });
	}

	// end of file: MonsterConstitutionTableTest.cpp

} // namespace CppRL
