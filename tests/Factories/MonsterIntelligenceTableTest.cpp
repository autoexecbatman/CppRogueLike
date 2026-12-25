// file: MonsterIntelligenceTableTest.cpp
// A monster's Intelligence for a 3d6 roll, by its Intelligence rating. Each
// expectation is a row typed in by hand, in the column order Animal, Semi-,
// Low, Average, Very, High, Exceptional, Genius, Supra-genius, Godlike.
//
// A non-intelligent creature has no column. Its Intelligence is 0, and its
// Wisdom and Charisma are read from the Animal column, the lowest there is.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=MonsterIntelligenceTableTest.*

#include <gtest/gtest.h>

#include <array>

#include "src/IntelligenceRating.h"
#include "src/MonsterAbilityTables.h"

namespace CppRL
{

	namespace
	{
		// The ratings with a column of their own: every one after NON.
		void expect_row(int roll, std::array<int, 10> expected)
		{
			for (std::size_t column = 0; column < expected.size(); ++column)
			{
				const IntelligenceRating rating =
					ALL_INTELLIGENCE_RATING.at(column + 1);
				EXPECT_EQ(
					monster_intelligence_score(roll, rating),
					expected.at(column))
					<< "roll " << roll << ", "
					<< encode_intelligence_rating(rating);
			}
		}
	} // namespace

	// Every row, 3 to 18, with 9 to 12 as one row.
	TEST(MonsterIntelligenceTableTest, EveryRowHoldsItsScores)
	{
		expect_row(3, { { 1, 1, 3, 6, 7, 9, 10, 13, 15, 17 } });
		expect_row(4, { { 1, 1, 3, 7, 7, 10, 11, 14, 16, 18 } });
		expect_row(5, { { 1, 1, 4, 7, 8, 11, 13, 15, 17, 19 } });
		expect_row(6, { { 1, 1, 4, 8, 8, 11, 13, 16, 17, 19 } });
		expect_row(7, { { 1, 2, 5, 8, 9, 12, 14, 16, 18, 20 } });
		expect_row(8, { { 1, 2, 5, 9, 9, 12, 14, 17, 18, 20 } });
		for (int roll = 9; roll <= 12; ++roll)
		{
			expect_row(roll, { { 1, 3, 6, 9, 11, 13, 15, 17, 19, 21 } });
		}
		expect_row(13, { { 1, 3, 6, 10, 11, 13, 15, 18, 19, 21 } });
		expect_row(14, { { 2, 4, 7, 10, 12, 14, 16, 19, 20, 22 } });
		expect_row(15, { { 2, 4, 7, 11, 12, 15, 17, 20, 21, 22 } });
		expect_row(16, { { 3, 5, 8, 11, 13, 16, 18, 21, 22, 23 } });
		expect_row(17, { { 3, 5, 8, 12, 14, 17, 19, 22, 23, 24 } });
		expect_row(18, { { 4, 6, 9, 13, 15, 19, 20, 23, 24, 25 } });
	}

	// A non-intelligent creature has no column; its Intelligence is 0.
	TEST(
		MonsterIntelligenceTableTest,
		ANonIntelligentCreatureHasIntelligenceZero)
	{
		for (int roll = 3; roll <= 18; ++roll)
		{
			EXPECT_EQ(
				monster_intelligence_score(roll, IntelligenceRating::NON),
				0)
				<< "roll " << roll;
		}
	}

	// end of file: MonsterIntelligenceTableTest.cpp

} // namespace CppRL
