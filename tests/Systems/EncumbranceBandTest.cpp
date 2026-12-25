// file: EncumbranceBandTest.cpp
// The encumbrance bands of the Strength rows the game loads.
//
// A row with bands has five of them, by name, and their widths follow no one
// fraction of the maximum: above its allowance Strength 10-11 splits 18/18/20
// where Strength 18 splits 39/39/39. So the boundaries are read from the row,
// and no formula can produce them.
//
// Strength 1 and every score above 18/00 have no bands at all.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=EncumbranceBandTest.*

#include <gtest/gtest.h>

#include <array>

#include "src/DataManager.h"
#include "src/Encumbrance.h"
#include "src/StrengthAttributes.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		// One row: the score that reads it, the four boundaries and the maximum
		// the Severe band runs up to.
		struct BandRow
		{
			int strength{ 0 };
			int exceptional{ 0 };
			int unencumberedTo{ 0 };
			int lightTo{ 0 };
			int moderateTo{ 0 };
			int heavyTo{ 0 };
			int maxCarried{ 0 };
		};

		// Every score with bands, and one percentile from each exceptional band
		// below 18/00. Scores from 4 to 15 share their numbers in pairs.
		constexpr std::array<BandRow, 21> ROWS_WITH_BANDS{ {
			{ 2, 0, 1, 2, 3, 4, 6 },
			{ 3, 0, 5, 6, 7, 9, 10 },
			{ 4, 0, 10, 13, 16, 19, 25 },
			{ 5, 0, 10, 13, 16, 19, 25 },
			{ 6, 0, 20, 29, 38, 46, 55 },
			{ 7, 0, 20, 29, 38, 46, 55 },
			{ 8, 0, 35, 50, 65, 80, 90 },
			{ 9, 0, 35, 50, 65, 80, 90 },
			{ 10, 0, 40, 58, 76, 96, 110 },
			{ 11, 0, 40, 58, 76, 96, 110 },
			{ 12, 0, 45, 69, 93, 117, 140 },
			{ 13, 0, 45, 69, 93, 117, 140 },
			{ 14, 0, 55, 85, 115, 145, 170 },
			{ 15, 0, 55, 85, 115, 145, 170 },
			{ 16, 0, 70, 100, 130, 160, 195 },
			{ 17, 0, 85, 121, 157, 193, 220 },
			{ 18, 0, 110, 149, 188, 227, 255 },
			{ 18, 25, 135, 174, 213, 252, 280 },
			{ 18, 60, 160, 199, 238, 277, 305 },
			{ 18, 80, 185, 224, 263, 302, 330 },
			{ 18, 95, 235, 274, 313, 352, 380 },
		} };

		// The last exceptional band, 18/00, which the game stores as a
		// percentile of 100.
		constexpr BandRow EIGHTEEN_HUNDRED{ 18, 100, 335, 374, 413, 452, 480 };
	} // namespace

	class EncumbranceBandTest : public ::testing::Test
	{
	protected:
		MockGameContext mock{};
	};

	// The four boundaries of every row, read off the table rather than
	// computed.
	TEST_F(EncumbranceBandTest, EveryRowWithBandsCarriesItsFourBoundaries)
	{
		const auto check = [this](const BandRow& expected)
		{
			const StrengthAttributes row = mock.data_manager.strength_for(
				expected.strength,
				expected.exceptional);
			ASSERT_TRUE(row.encumbrance.has_value())
				<< "Strength " << expected.strength << "/"
				<< expected.exceptional;
			EXPECT_EQ(row.encumbrance->unencumberedTo, expected.unencumberedTo)
				<< expected.strength;
			EXPECT_EQ(row.encumbrance->lightTo, expected.lightTo)
				<< expected.strength;
			EXPECT_EQ(row.encumbrance->moderateTo, expected.moderateTo)
				<< expected.strength;
			EXPECT_EQ(row.encumbrance->heavyTo, expected.heavyTo)
				<< expected.strength;
			EXPECT_EQ(row.maxCarried, expected.maxCarried) << expected.strength;
		};

		for (const BandRow& expected : ROWS_WITH_BANDS)
		{
			check(expected);
		}
		check(EIGHTEEN_HUNDRED);
	}

	// Each boundary is the last pound its band holds, and one more moves to the
	// next.
	TEST_F(EncumbranceBandTest, EachBoundaryIsTheLastPoundOfItsBand)
	{
		const StrengthAttributes row = mock.data_manager.strength_for(10, 0);

		EXPECT_EQ(encumbrance_band(0, row), EncumbranceBand::UNENCUMBERED);
		EXPECT_EQ(encumbrance_band(40, row), EncumbranceBand::UNENCUMBERED);
		EXPECT_EQ(encumbrance_band(41, row), EncumbranceBand::LIGHT);
		EXPECT_EQ(encumbrance_band(58, row), EncumbranceBand::LIGHT);
		EXPECT_EQ(encumbrance_band(59, row), EncumbranceBand::MODERATE);
		EXPECT_EQ(encumbrance_band(76, row), EncumbranceBand::MODERATE);
		EXPECT_EQ(encumbrance_band(77, row), EncumbranceBand::HEAVY);
		EXPECT_EQ(encumbrance_band(96, row), EncumbranceBand::HEAVY);
		EXPECT_EQ(encumbrance_band(97, row), EncumbranceBand::SEVERE);
	}

	// The maximum is the last pound of Severe, and one pound more is past it.
	TEST_F(EncumbranceBandTest, TheMaximumIsTheLastPoundOfSevere)
	{
		const StrengthAttributes row = mock.data_manager.strength_for(10, 0);

		EXPECT_EQ(encumbrance_band(110, row), EncumbranceBand::SEVERE);
		EXPECT_EQ(encumbrance_band(111, row), EncumbranceBand::OVERLOADED);
		EXPECT_EQ(encumbrance_band(1000, row), EncumbranceBand::OVERLOADED);
	}

	// Exceptional Strength reads its own row: an 18/00 fighter is unencumbered
	// under a load that would be Severe for a plain 18.
	TEST_F(EncumbranceBandTest, ExceptionalStrengthReadsItsOwnBands)
	{
		const StrengthAttributes plain = mock.data_manager.strength_for(18, 0);
		const StrengthAttributes exceptional =
			mock.data_manager.strength_for(18, 100);

		EXPECT_EQ(encumbrance_band(240, plain), EncumbranceBand::SEVERE);
		EXPECT_EQ(
			encumbrance_band(240, exceptional),
			EncumbranceBand::UNENCUMBERED);
	}

	// Bands start at Strength 2 and stop at 18/00, and a score outside that has
	// none. Two pounds is under every one of these rows' maxima, the lowest
	// being Strength 1's three: a heavier probe would be Overloaded, which is
	// what the test below asks.
	TEST_F(EncumbranceBandTest, AScoreOutsideTheBandsHasNoGradedBand)
	{
		for (const int score : { 1, 19, 20, 21, 22, 23, 24, 25 })
		{
			const StrengthAttributes row =
				mock.data_manager.strength_for(score, 0);
			EXPECT_FALSE(row.encumbrance.has_value()) << "Strength " << score;
			EXPECT_FALSE(encumbrance_band(2, row).has_value())
				<< "Strength " << score;
		}
	}

	// The names the panel shows.
	TEST_F(EncumbranceBandTest, EachBandGoesByItsName)
	{
		EXPECT_EQ(
			encumbrance_band_name(EncumbranceBand::UNENCUMBERED),
			"Unencumbered");
		EXPECT_EQ(encumbrance_band_name(EncumbranceBand::LIGHT), "Light");
		EXPECT_EQ(encumbrance_band_name(EncumbranceBand::MODERATE), "Moderate");
		EXPECT_EQ(encumbrance_band_name(EncumbranceBand::HEAVY), "Heavy");
		EXPECT_EQ(encumbrance_band_name(EncumbranceBand::SEVERE), "Severe");
		EXPECT_EQ(
			encumbrance_band_name(EncumbranceBand::OVERLOADED),
			"Overloaded");
	}

	// The bands rise, so no load can fall in two of them and none is
	// unreachable.
	TEST_F(EncumbranceBandTest, EveryRowsBoundariesRiseToItsMaximum)
	{
		for (const BandRow& expected : ROWS_WITH_BANDS)
		{
			const StrengthAttributes row = mock.data_manager.strength_for(
				expected.strength,
				expected.exceptional);
			ASSERT_TRUE(row.encumbrance.has_value());
			EXPECT_LT(row.encumbrance->unencumberedTo, row.encumbrance->lightTo)
				<< expected.strength;
			EXPECT_LT(row.encumbrance->lightTo, row.encumbrance->moderateTo)
				<< expected.strength;
			EXPECT_LT(row.encumbrance->moderateTo, row.encumbrance->heavyTo)
				<< expected.strength;
			EXPECT_LT(row.encumbrance->heavyTo, row.maxCarried)
				<< expected.strength;
		}
	}

	// Every row has a maximum, the ones with no bands included, so a load past
	// it is Overloaded at any Strength.
	TEST_F(EncumbranceBandTest, ARowWithNoBandsStillNamesALoadPastItsMaximum)
	{
		const StrengthAttributes weakest = mock.data_manager.strength_for(1, 0);
		EXPECT_EQ(weakest.maxCarried, 3);
		EXPECT_EQ(encumbrance_band(4, weakest), EncumbranceBand::OVERLOADED);

		const StrengthAttributes hillGiant =
			mock.data_manager.strength_for(19, 0);
		EXPECT_EQ(hillGiant.maxCarried, 640);
		EXPECT_EQ(
			encumbrance_band(641, hillGiant),
			EncumbranceBand::OVERLOADED);

		const StrengthAttributes titan = mock.data_manager.strength_for(25, 0);
		EXPECT_EQ(titan.maxCarried, 1750);
		EXPECT_EQ(encumbrance_band(1751, titan), EncumbranceBand::OVERLOADED);
	}

	// is_overloaded reads the same maximum, so the word the panel shows and the
	// rule that refuses to pick anything up cannot disagree about a score with
	// no bands.
	TEST_F(EncumbranceBandTest, TheBandAgreesWithTheCarryingRuleOnEveryScore)
	{
		for (const int score : { 1, 2, 10, 18, 19, 25 })
		{
			const StrengthAttributes row =
				mock.data_manager.strength_for(score, 0);
			EXPECT_EQ(
				encumbrance_band(row.maxCarried + 1, row),
				EncumbranceBand::OVERLOADED)
				<< "Strength " << score;
			EXPECT_NE(
				encumbrance_band(row.maxCarried, row),
				EncumbranceBand::OVERLOADED)
				<< "Strength " << score;
		}
	}

} // namespace CppRL
