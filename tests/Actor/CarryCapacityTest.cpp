// file: CarryCapacityTest.cpp
// What a creature can carry, in pounds, by its Strength.
//
// Strength 2 to 18/00 each have a carrying limit of their own. Strength 1 and
// 19 to 25, which a girdle of giant strength reaches, have none, and take what
// they can press overhead instead. A score with both uses the carrying limit:
// Strength 2 carries 6 pounds and presses 5, and 10 and 11 carry 110 and press
// 115.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=CarryCapacityTest.*

#include <gtest/gtest.h>

#include "src/Actor.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/InventoryOperations.h"
#include "src/TileRef.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	class CarryCapacityTest : public ::testing::Test
	{
	protected:
		void SetUp() override { ctx = mock.to_game_context(); }

		// The capacity of a carrier at this Strength, with no exceptional
		// percentile.
		int capacity_at(int strength)
		{
			carrier.set_strength(strength);
			carrier.set_exceptional_strength(0);
			return InventoryOperations::get_max_weight(
				carrier,
				*ctx.dataManager);
		}

		MockGameContext mock{};
		GameContext ctx{ mock.to_game_context() };
		Creature carrier{
			Vector2D{ 0, 0 },
			ActorData{ TileRef{}, "carrier", ColorPairId::WHITE_BLACK },
		};
	};

	TEST_F(CarryCapacityTest, AnAverageStrengthCarriesTheTablesHundredAndTen)
	{
		// Strength 10 and 11 share a limit of 110 pounds.
		EXPECT_EQ(capacity_at(10), 110);
		EXPECT_EQ(capacity_at(11), 110);
	}

	TEST_F(CarryCapacityTest, EachRowCarriesItsOwnNumber)
	{
		// Six rows between Strength 3 and 18, each with a limit of its own.
		EXPECT_EQ(capacity_at(3), 10);
		EXPECT_EQ(capacity_at(5), 25);
		EXPECT_EQ(capacity_at(9), 90);
		EXPECT_EQ(capacity_at(14), 170);
		EXPECT_EQ(capacity_at(16), 195);
		EXPECT_EQ(capacity_at(18), 255);
	}

	TEST_F(CarryCapacityTest, ExceptionalStrengthIsAnsweredFromItsOwnBand)
	{
		carrier.set_strength(18);

		// 18/50 carries 280 pounds, and 18/00 carries 480.
		carrier.set_exceptional_strength(50);
		EXPECT_EQ(
			InventoryOperations::get_max_weight(carrier, *ctx.dataManager),
			280);

		carrier.set_exceptional_strength(100);
		EXPECT_EQ(
			InventoryOperations::get_max_weight(carrier, *ctx.dataManager),
			480);
	}

	TEST_F(CarryCapacityTest, GiantStrengthCarriesWhatItCanPress)
	{
		// Above 18/00 the limit is what the score can press overhead: 640
		// pounds at 19 and 1,750 at 25.
		EXPECT_EQ(capacity_at(19), 640);
		EXPECT_EQ(capacity_at(25), 1750);
	}

} // namespace CppRL
