// file: TurningTableTest.cpp
// The turning table cell by cell, and one roll read against three kinds of
// undead.
//
// Expected values are written out below, never read from the table under test.
// They stand in twelve columns, three of which cover more than one priest
// level, so the test knows which levels a column covers rather than assuming
// one column is one level.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=TurningTableTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "src/TurningTable.h"

namespace CppRL
{

	namespace
	{
		// The table's columns: one for each priest level from 1 to 9, one for
		// 10 and 11, one for 12 and 13, and one for 14 and up.
		constexpr int TABLE_COLUMNS = 12;

		// The priest levels one column covers. Two columns cover two levels
		// each, which is the reason this exists; the last covers 14 and up, and
		// is checked here at 14.
		struct ColumnSpan
		{
			int firstLevel{ 0 };
			int lastLevel{ 0 };
		};

		constexpr std::array<ColumnSpan, TABLE_COLUMNS> COLUMN_SPANS = { {
			{ 1, 1 },
			{ 2, 2 },
			{ 3, 3 },
			{ 4, 4 },
			{ 5, 5 },
			{ 6, 6 },
			{ 7, 7 },
			{ 8, 8 },
			{ 9, 9 },
			{ 10, 11 },
			{ 12, 13 },
			{ 14, 14 },
		} };

		struct ExpectedRow
		{
			int hitDice{ 0 };
			std::array<std::string_view, TABLE_COLUMNS> cells{};
		};

		// One row's twelve cells from its two halves: levels 1 to 7, then 8 and
		// up.
		constexpr std::array<std::string_view, TABLE_COLUMNS> cells_of(
			const std::array<std::string_view, 7>& levelsOneToSeven,
			const std::array<std::string_view, 5>& levelsEightUp)
		{
			std::array<std::string_view, TABLE_COLUMNS> cells{};
			// The first seven columns, then the five after them.
			std::ranges::copy(levelsOneToSeven, cells.begin());
			std::ranges::copy(levelsEightUp, cells.begin() + 7);
			return cells;
		}

		// One row for each count of Hit Dice from 1 to 11. A cell is the d20
		// roll needed, "T" for turned without a roll, "D" for destroyed, or
		// "--" where the attempt cannot work.
		constexpr std::array<ExpectedRow, 11> EXPECTED_TABLE = { {
			// Each row: hit dice, the cells for priest levels 1 to 7, then the
			// cells for 8, 9, 10 and 11, 12 and 13, and 14 and up.
			{
				1,
				cells_of(
					{ "10", "7", "4", "T", "T", "D", "D" },
					{ "D", "D", "D", "D", "D" }),
			},
			{
				2,
				cells_of(
					{ "16", "13", "10", "7", "4", "T", "T" },
					{ "D", "D", "D", "D", "D" }),
			},
			{
				3,
				cells_of(
					{ "19", "16", "13", "10", "7", "4", "T" },
					{ "T", "D", "D", "D", "D" }),
			},
			{
				4,
				cells_of(
					{ "19", "16", "13", "10", "7", "4", "T" },
					{ "T", "D", "D", "D", "D" }),
			},
			{
				5,
				cells_of(
					{ "20", "19", "16", "13", "10", "7", "4" },
					{ "T", "T", "D", "D", "D" }),
			},
			{
				6,
				cells_of(
					{ "--", "--", "20", "19", "16", "13", "10" },
					{ "7", "4", "T", "T", "D" }),
			},
			{
				7,
				cells_of(
					{ "--", "--", "--", "20", "19", "16", "13" },
					{ "10", "7", "4", "T", "T" }),
			},
			{
				8,
				cells_of(
					{ "--", "--", "--", "--", "20", "19", "16" },
					{ "13", "10", "7", "4", "T" }),
			},
			{
				9,
				cells_of(
					{ "--", "--", "--", "--", "--", "20", "19" },
					{ "16", "13", "10", "7", "4" }),
			},
			{
				10,
				cells_of(
					{ "--", "--", "--", "--", "--", "--", "20" },
					{ "19", "16", "13", "10", "7" }),
			},
			{
				11,
				cells_of(
					{ "--", "--", "--", "--", "--", "--", "--" },
					{ "20", "19", "16", "13", "10" }),
			},
		} };

		// Reads one cell - a dash, a letter or a d20 target - into what the
		// lookup owes for it.
		TurningResult expected_from_cell(std::string_view cell)
		{
			if (cell == "--")
			{
				return TurningResult{ TurningOutcome::BEYOND_POWER, 0 };
			}
			if (cell == "T")
			{
				return TurningResult{ TurningOutcome::ALWAYS_TURNED, 0 };
			}
			if (cell == "D")
			{
				return TurningResult{ TurningOutcome::DESTROYED, 0 };
			}
			return TurningResult{
				TurningOutcome::ROLL_REQUIRED,
				std::stoi(std::string(cell)),
			};
		}
	} // namespace

	// Every cell of the table, against every priest level the cell's column
	// covers. The test below checks one column; this checks all twelve, and it
	// is the only test that can see a column heading being read as a single
	// level.
	TEST(TurningTableTest, EveryCellIsReadAtEveryLevelItCovers)
	{
		for (const ExpectedRow& row : EXPECTED_TABLE)
		{
			for (size_t column = 0; column < TABLE_COLUMNS; ++column)
			{
				const ColumnSpan span = COLUMN_SPANS[column];
				const std::string_view cell = row.cells[column];
				const TurningResult expected = expected_from_cell(cell);

				for (
					int level = span.firstLevel; level <= span.lastLevel;
					++level)
				{
					const TurningResult actual =
						look_up_turning(row.hitDice, level);

					EXPECT_EQ(actual.outcome, expected.outcome)
						<< row.hitDice << " HD against a level " << level
						<< " priest: expected " << cell;
					EXPECT_EQ(actual.rollNeeded, expected.rollNeeded)
						<< row.hitDice << " HD against a level " << level
						<< " priest: expected " << cell;
				}
			}
		}
	}

	// One roll of 12 by a 7th-level priest, read against undead of 1, 5 and 8
	// Hit Dice: the first is destroyed, the second needed a 4 and is turned,
	// and the third needed a 16 and comes on.
	TEST(TurningTableTest, OneRollDestroysTurnsAndFails)
	{
		constexpr int priestLevel = 7;
		constexpr int roll = 12;

		const TurningResult skeleton = look_up_turning(1, priestLevel);
		EXPECT_EQ(skeleton.outcome, TurningOutcome::DESTROYED)
			<< "skeletons are destroyed";

		const TurningResult wight = look_up_turning(5, priestLevel);
		EXPECT_EQ(wight.outcome, TurningOutcome::ROLL_REQUIRED);
		EXPECT_EQ(wight.rollNeeded, 4) << "a 4 is enough";
		EXPECT_GE(roll, wight.rollNeeded) << "so the wight is turned";

		const TurningResult spectre = look_up_turning(8, priestLevel);
		EXPECT_EQ(spectre.outcome, TurningOutcome::ROLL_REQUIRED);
		EXPECT_EQ(spectre.rollNeeded, 16) << "a 16 is needed";
		EXPECT_LT(roll, spectre.rollNeeded) << "so the spectre comes on";
	}

	// A first-level priest against the weakest undead: the table's top-left
	// corner.
	TEST(TurningTableTest, NovicePriestNeedsTenAgainstASkeleton)
	{
		const TurningResult result = look_up_turning(1, 1);

		EXPECT_EQ(result.outcome, TurningOutcome::ROLL_REQUIRED);
		EXPECT_EQ(result.rollNeeded, 10);
	}

	// Where the table holds a dash the attempt cannot work at all.
	TEST(TurningTableTest, WeakPriestCannotTouchPowerfulUndead)
	{
		EXPECT_EQ(look_up_turning(11, 1).outcome, TurningOutcome::BEYOND_POWER)
			<< "lich vs level 1";
		EXPECT_EQ(look_up_turning(6, 2).outcome, TurningOutcome::BEYOND_POWER)
			<< "6 HD vs level 2";
	}

	// Turning improves monotonically with level: a priest never does worse
	// against the same undead by gaining a level.
	TEST(TurningTableTest, TurningNeverWorsensWithLevel)
	{
		// Ordered from least to most effective, so a later column never ranks
		// lower.
		const auto rank = [](TurningResult result)
		{
			switch (result.outcome)
			{
			case TurningOutcome::BEYOND_POWER:
			{
				return 0;
			}
			case TurningOutcome::ROLL_REQUIRED:
			{
				// A lower target is better, so rank rises as the target falls.
				return 21 - result.rollNeeded;
			}
			case TurningOutcome::ALWAYS_TURNED:
			{
				return 100;
			}
			case TurningOutcome::DESTROYED:
			{
				return 200;
			}
			}
			return 0;
		};

		for (
			int hitDice = TURNING_MIN_HIT_DICE; hitDice <= TURNING_MAX_HIT_DICE;
			++hitDice)
		{
			for (int level = 1; level < TURNING_MAX_PRIEST_LEVEL; ++level)
			{
				EXPECT_LE(
					rank(look_up_turning(hitDice, level)),
					rank(look_up_turning(hitDice, level + 1)))
					<< "got worse at " << hitDice << " HD going from level "
					<< level << " to " << level + 1;
			}
		}
	}

	// Tougher undead are never easier to turn at a fixed priest level.
	TEST(TurningTableTest, TougherUndeadAreNeverEasier)
	{
		for (int level = 1; level <= TURNING_MAX_PRIEST_LEVEL; ++level)
		{
			for (
				int hitDice = TURNING_MIN_HIT_DICE;
				hitDice < TURNING_MAX_HIT_DICE;
				++hitDice)
			{
				const TurningResult easier = look_up_turning(hitDice, level);
				const TurningResult harder =
					look_up_turning(hitDice + 1, level);

				if (easier.outcome == TurningOutcome::ROLL_REQUIRED &&
					harder.outcome == TurningOutcome::ROLL_REQUIRED)
				{
					EXPECT_LE(easier.rollNeeded, harder.rollNeeded)
						<< hitDice + 1 << " HD was easier than " << hitDice
						<< " at level " << level;
				}
			}
		}
	}

	// Past the table's edges the last row and the last column serve, and a
	// priest below 1st level turns nothing.
	TEST(TurningTableTest, BeyondTheTableEdgesClamp)
	{
		EXPECT_EQ(
			look_up_turning(40, 14).rollNeeded,
			look_up_turning(11, 14).rollNeeded)
			<< "a 40 HD undead turns as the hardest row";
		EXPECT_EQ(
			look_up_turning(11, 99).rollNeeded,
			look_up_turning(11, 14).rollNeeded)
			<< "a level 99 priest turns as the last column";
		EXPECT_EQ(look_up_turning(1, 0).outcome, TurningOutcome::BEYOND_POWER)
			<< "level 0 can turn nothing";
	}

} // namespace CppRL
