// file: DarknessTest.cpp
//
// Where a level is lit: the lights hanging on its walls, how far each reaches,
// and the question a rule asks of a creature standing somewhere.
//
// The Player's Handbook, under Light (PDF page 233): "In totally lightless
// conditions, normal vision is impossible, unless a source of light is carried
// by the party." Table 63 gives a torch a 15-foot radius, which this game holds
// as Vision::TORCH_SIGHT_RADIUS.
//
// A light's column depends on the map's seed, so nothing here names one. A case
// either counts lights along a wall, where one column in four holds whatever
// the seed, or asks probe_light_column which column a row's lights fall on.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=DarknessTest.*

#include <gtest/gtest.h>

#include <memory>
#include <utility>

#include <nlohmann/json.hpp>

#include "src/Actor.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/InventoryOperations.h"
#include "src/Item.h"
#include "src/Map.h"
#include "src/TileRef.h"
#include "src/TileType.h"
#include "src/Vector2D.h"
#include "src/Vision.h"

namespace CppRL
{

	class DarknessTest : public ::testing::Test
	{
	protected:
		static constexpr int MAP_WIDTH{ 20 };
		static constexpr int MAP_HEIGHT{ 12 };
		// The wall row the shaft's light hangs on; the shaft runs south of it.
		static constexpr int LIGHT_ROW{ 2 };

		void SetUp() override { map.init_tiles(); }

		// A corridor running east along a row, walled above and below.
		static void dig_row(Map& target, int row)
		{
			for (int col = 1; col < MAP_WIDTH - 1; ++col)
			{
				target.set_tile(Vector2D{ col, row }, TileType::FLOOR);
			}
		}

		// Which of four neighbouring columns holds a light on LIGHT_ROW. A
		// lone floor tile under a wall is a light only on the row's own column.
		[[nodiscard]] static int probe_light_column()
		{
			for (int col = 8; col < 12; ++col)
			{
				Map probe{ MAP_WIDTH, MAP_HEIGHT };
				probe.init_tiles();
				probe.set_tile(Vector2D{ col, LIGHT_ROW + 1 }, TileType::FLOOR);
				if (probe.is_wall_light(Vector2D{ col, LIGHT_ROW }))
				{
					return col;
				}
			}
			ADD_FAILURE() << "no column in four holds a light";
			return 8;
		}

		// A shaft south from the row below the light, which is then the only
		// light on the map: no other wall has open ground to its south.
		[[nodiscard]] int dig_shaft_under_a_light(int lastRow)
		{
			const int col = probe_light_column();
			for (int row = LIGHT_ROW + 1; row <= lastRow; ++row)
			{
				map.set_tile(Vector2D{ col, row }, TileType::FLOOR);
			}
			return col;
		}

		// Open ground along the map's top edge has no wall to its north, so no
		// wall can carry a light over it.
		void dig_unlit_strip()
		{
			for (int col = 1; col < MAP_WIDTH - 1; ++col)
			{
				map.set_tile(Vector2D{ col, 0 }, TileType::FLOOR);
			}
		}

		void pack_torch()
		{
			auto torch = std::make_unique<Item>(
				Vector2D{ 0, 0 },
				ActorData{ TileRef{}, "torch", ColorPairId::WHITE_BLACK });
			torch->itemKey = Vision::TORCH_ITEM_KEY;
			const auto added = InventoryOperations::add_item(
				viewer.inventoryData,
				std::move(torch));
			ASSERT_TRUE(added.has_value())
				<< "the fixture could not put a torch in the pack";
		}

		Map map{ MAP_WIDTH, MAP_HEIGHT };
		Creature viewer{
			Vector2D{ 2, 0 },
			ActorData{ TileRef{}, "viewer", ColorPairId::WHITE_BLACK },
		};
	};

	// Any four neighbouring columns of a wall hold exactly one light, whatever
	// the seed, and so twelve hold three.
	TEST_F(DarknessTest, OneColumnInFourAlongACorridorWallCarriesALight)
	{
		dig_row(map, 5);

		int inFour = 0;
		for (int col = 4; col < 8; ++col)
		{
			inFour += map.is_wall_light(Vector2D{ col, 4 }) ? 1 : 0;
		}
		EXPECT_EQ(inFour, 1);

		int inTwelve = 0;
		for (int col = 4; col < 16; ++col)
		{
			inTwelve += map.is_wall_light(Vector2D{ col, 4 }) ? 1 : 0;
		}
		EXPECT_EQ(inTwelve, 3);
	}

	// A light faces south, so the corridor's floor and the wall below it hold
	// none on any column.
	TEST_F(DarknessTest, OnlyAWallWithGroundToItsSouthCarriesALight)
	{
		dig_row(map, 5);

		for (int col = 0; col < MAP_WIDTH; ++col)
		{
			EXPECT_FALSE(map.is_wall_light(Vector2D{ col, 5 }))
				<< "floor at column " << col;
			EXPECT_FALSE(map.is_wall_light(Vector2D{ col, 6 }))
				<< "south wall at column " << col;
		}
	}

	// One wall per column in four, so whichever column the row's lights fall
	// on is one of these: a wall with open ground beside it holds no light.
	TEST_F(DarknessTest, AWallAtACornerCarriesNoLight)
	{
		for (const int col : { 2, 7, 12, 17 })
		{
			map.set_tile(Vector2D{ col, 5 }, TileType::FLOOR);
			map.set_tile(Vector2D{ col + 1, 4 }, TileType::FLOOR);
		}
		for (const int col : { 2, 7, 12, 17 })
		{
			EXPECT_FALSE(map.is_wall_light(Vector2D{ col, 4 }))
				<< "open ground to the east at column " << col;
		}

		Map westward{ MAP_WIDTH, MAP_HEIGHT };
		westward.init_tiles();
		for (const int col : { 2, 7, 12, 17 })
		{
			westward.set_tile(Vector2D{ col, 5 }, TileType::FLOOR);
			westward.set_tile(Vector2D{ col - 1, 4 }, TileType::FLOOR);
		}
		for (const int col : { 2, 7, 12, 17 })
		{
			EXPECT_FALSE(westward.is_wall_light(Vector2D{ col, 4 }))
				<< "open ground to the west at column " << col;
		}
	}

	TEST_F(DarknessTest, APositionOffTheMapIsNoLight)
	{
		EXPECT_FALSE(map.is_wall_light(Vector2D{ -1, 0 }));
		EXPECT_FALSE(map.is_wall_light(Vector2D{ MAP_WIDTH, 0 }));
		EXPECT_FALSE(map.is_wall_light(Vector2D{ 0, MAP_HEIGHT }));
		EXPECT_FALSE(map.is_lit_by_wall_light(Vector2D{ 0, 0 }));
	}

	// The seed is saved, so a level keeps its lights; a different seed moves
	// them on at least one of these rows.
	TEST_F(DarknessTest, TheSeedPlacesTheLightsAndASaveKeepsThem)
	{
		for (const int row : { 2, 4, 6, 8, 10 })
		{
			dig_row(map, row);
		}
		nlohmann::json saved;
		map.save(saved);

		saved["seed"] = 1;
		Map first{ MAP_WIDTH, MAP_HEIGHT };
		first.load(saved);
		saved["seed"] = 2;
		Map second{ MAP_WIDTH, MAP_HEIGHT };
		second.load(saved);
		saved["seed"] = 1;
		Map reloaded{ MAP_WIDTH, MAP_HEIGHT };
		reloaded.load(saved);

		int differing = 0;
		for (const int row : { 1, 3, 5, 7, 9 })
		{
			for (int col = 0; col < MAP_WIDTH; ++col)
			{
				const Vector2D wall{ col, row };
				if (first.is_wall_light(wall) != second.is_wall_light(wall))
				{
					++differing;
				}
				EXPECT_EQ(
					first.is_wall_light(wall),
					reloaded.is_wall_light(wall))
					<< "column " << col << " row " << row;
			}
		}
		EXPECT_GT(differing, 0);
	}

	// A torch's radius is 6 tiles: the sixth is lit and the seventh is not.
	TEST_F(DarknessTest, ALightReachesATorchsRadiusAndNoFurther)
	{
		const int col = dig_shaft_under_a_light(LIGHT_ROW + 7);

		EXPECT_TRUE(map.is_lit_by_wall_light(Vector2D{ col, LIGHT_ROW + 1 }));
		EXPECT_TRUE(map.is_lit_by_wall_light(Vector2D{ col, LIGHT_ROW + 6 }));
		EXPECT_FALSE(map.is_lit_by_wall_light(Vector2D{ col, LIGHT_ROW + 7 }));
	}

	// A staircase of floor running south-east: each step's wall has open ground
	// to its west, so the shaft's light is the only one. Three across and four
	// down is 5 tiles; four across and five down is 6.4, inside a square of 6
	// and outside the disc a torch lights.
	TEST_F(DarknessTest, ALightsReachIsADiscAndNotASquare)
	{
		const int col = dig_shaft_under_a_light(LIGHT_ROW + 1);
		for (int step = 1; step <= 4; ++step)
		{
			map.set_tile(
				Vector2D{ col + step, LIGHT_ROW + 1 + step },
				TileType::FLOOR);
		}

		EXPECT_TRUE(
			map.is_lit_by_wall_light(Vector2D{ col + 3, LIGHT_ROW + 4 }));
		EXPECT_FALSE(
			map.is_lit_by_wall_light(Vector2D{ col + 4, LIGHT_ROW + 5 }));
	}

	// Four tiles from the light, so only the door can make the difference.
	TEST_F(DarknessTest, AShutDoorStopsALightAndAnOpenOneDoesNot)
	{
		const int col = dig_shaft_under_a_light(LIGHT_ROW + 4);
		const Vector2D beyond{ col, LIGHT_ROW + 4 };
		const Vector2D door{ col, LIGHT_ROW + 3 };

		map.set_tile(door, TileType::CLOSED_DOOR);
		EXPECT_FALSE(map.is_lit_by_wall_light(beyond));

		map.set_tile(door, TileType::OPEN_DOOR);
		EXPECT_TRUE(map.is_lit_by_wall_light(beyond));
	}

	// Light falls from the wall into the corridor and runs along it, so the
	// wall it hangs on does not stop it: with one light every four columns,
	// no tile of a long corridor is dark.
	TEST_F(DarknessTest, ALightRunsAlongTheCorridorBelowIt)
	{
		dig_row(map, 5);

		for (int col = 1; col < MAP_WIDTH - 1; ++col)
		{
			EXPECT_TRUE(map.is_lit_by_wall_light(Vector2D{ col, 5 }))
				<< "column " << col;
		}
	}

	TEST_F(DarknessTest, NoTorchAndNoWallLightIsTotalDarkness)
	{
		dig_unlit_strip();

		EXPECT_TRUE(Vision::is_in_total_darkness(viewer, map));
	}

	TEST_F(DarknessTest, ACarriedTorchEndsTheDarkness)
	{
		dig_unlit_strip();
		pack_torch();

		EXPECT_FALSE(Vision::is_in_total_darkness(viewer, map));
	}

	TEST_F(DarknessTest, AWallLightEndsTheDarknessWithNoTorch)
	{
		dig_row(map, 5);
		viewer.position = Vector2D{ 8, 5 };

		EXPECT_FALSE(Vision::is_in_total_darkness(viewer, map));
	}

	// A door in the wall beside a light, leading north. Opening it changes no
	// wall, so the light must stay where it hangs.
	TEST_F(DarknessTest, OpeningADoorBesideALightKeepsTheLight)
	{
		const int col = dig_shaft_under_a_light(LIGHT_ROW + 3);
		const Vector2D light{ col, LIGHT_ROW };
		const Vector2D door{ col + 1, LIGHT_ROW };
		map.set_tile(Vector2D{ col + 1, LIGHT_ROW - 1 }, TileType::FLOOR);
		map.set_tile(door, TileType::CLOSED_DOOR);
		ASSERT_TRUE(map.is_wall_light(light)) << "lit with the door closed";

		map.set_tile(door, TileType::OPEN_DOOR);

		EXPECT_TRUE(map.is_wall_light(light)) << "the open door put it out";
	}

	// A door directly under a light. Closing it changes no wall either.
	TEST_F(DarknessTest, ClosingADoorUnderALightKeepsTheLight)
	{
		const int col = probe_light_column();
		const Vector2D light{ col, LIGHT_ROW };
		const Vector2D door{ col, LIGHT_ROW + 1 };
		map.set_tile(Vector2D{ col, LIGHT_ROW + 2 }, TileType::FLOOR);
		map.set_tile(door, TileType::OPEN_DOOR);
		ASSERT_TRUE(map.is_wall_light(light)) << "lit with the door open";

		map.set_tile(door, TileType::CLOSED_DOOR);

		EXPECT_TRUE(map.is_wall_light(light)) << "the closed door put it out";
	}

} // namespace CppRL
