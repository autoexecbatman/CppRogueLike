// file: MonsterArrivalTest.cpp
//
// Where a monster that comes to a level in play may appear: never where the
// player can see it, and never within SpawnUtils::MIN_ARRIVAL_STEPS steps'
// walk of the player. When no square qualifies, nobody comes.
//
// Every level here is one row of floor with the player at its left end, so a
// square's column says how many steps away it is.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=MonsterArrivalTest.*

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "src/Creature.h"
#include "src/DungeonRoom.h"
#include "src/EquipmentSlot.h"
#include "src/GameContext.h"
#include "src/Map.h"
#include "src/Player.h"
#include "src/SpawnUtils.h"
#include "src/TileType.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		constexpr int MAP_WIDTH = 60;
		constexpr int MAP_HEIGHT = 20;
		constexpr int ROW = 5;
		constexpr int PLAYER_COL = 2;
		constexpr int LAST_COL = 50;
		constexpr int FAR_COL = PLAYER_COL + SpawnUtils::MIN_ARRIVAL_STEPS;
		// Enough draws that a rule broken for one square in fifty shows.
		constexpr int ARRIVALS = 500;
	} // namespace

	class MonsterArrivalTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			mock.player = std::make_unique<Player>(Vector2D{ PLAYER_COL, ROW });
			ctx = mock.to_game_context();
			ctx.map = &map;
			map.init_tiles();
			carve(PLAYER_COL, LAST_COL);
		}

		void carve(int firstCol, int lastCol)
		{
			for (int col = firstCol; col <= lastCol; ++col)
			{
				map.set_tile(Vector2D{ col, ROW }, TileType::FLOOR);
			}
		}

		// A room of one row, from one column to another, both included.
		void add_room(int firstCol, int lastCol)
		{
			mock.rooms.push_back(
				DungeonRoom{ firstCol, ROW, lastCol - firstCol + 1, 1 });
		}

		// The columns of every newcomer over many rounds, each on an otherwise
		// empty level.
		std::vector<int> arrival_columns()
		{
			map.compute_fov(ctx);
			std::vector<int> columns{};
			for (int arrival = 0; arrival < ARRIVALS; ++arrival)
			{
				mock.creatures.clear();
				mock.creature_mgr.spawn_creatures(ctx);
				for (const auto& creature : mock.creatures)
				{
					columns.push_back(creature->position.x);
				}
			}
			return columns;
		}

		MockGameContext mock{};
		GameContext ctx{};
		Map map{ MAP_WIDTH, MAP_HEIGHT };
	};

	TEST_F(MonsterArrivalTest, NobodyArrivesCloserThanTheLimit)
	{
		add_room(PLAYER_COL, LAST_COL);

		const std::vector<int> columns = arrival_columns();

		EXPECT_EQ(columns.size(), static_cast<size_t>(ARRIVALS));
		for (const int column : columns)
		{
			ASSERT_GE(column, FAR_COL)
				<< "a monster appeared " << column - PLAYER_COL
				<< " steps from the player";
		}
	}

	TEST_F(MonsterArrivalTest, TheLimitItselfIsFarEnough)
	{
		add_room(FAR_COL, FAR_COL);

		EXPECT_EQ(arrival_columns().size(), static_cast<size_t>(ARRIVALS))
			<< "a square exactly at the limit was refused";
	}

	TEST_F(MonsterArrivalTest, OneStepInsideTheLimitIsTooClose)
	{
		add_room(FAR_COL - 1, FAR_COL - 1);

		EXPECT_TRUE(arrival_columns().empty())
			<< "the only square was too close and a monster came to it";
	}

	TEST_F(MonsterArrivalTest, ASquareInViewAcrossAPoolIsRefused)
	{
		// Water cuts the walk and leaves the view, so only sight can refuse.
		const Vector2D pool{ PLAYER_COL + 1, ROW };
		const Vector2D shore{ PLAYER_COL + 2, ROW };
		map.set_tile(pool, TileType::WATER);
		add_room(shore.x, shore.x);

		const std::vector<int> columns = arrival_columns();

		ASSERT_TRUE(map.is_in_fov(shore)) << "the player cannot see the shore";
		EXPECT_TRUE(columns.empty()) << "a monster appeared in plain view";
	}

	TEST_F(MonsterArrivalTest, AnUnseenSquareNobodyCanWalkFromIsAccepted)
	{
		// A single square with rock on both sides, past the player's view.
		const int sealed = PLAYER_COL + 8;
		map.set_tile(Vector2D{ sealed - 1, ROW }, TileType::WALL);
		map.set_tile(Vector2D{ sealed + 1, ROW }, TileType::WALL);
		add_room(sealed, sealed);

		EXPECT_EQ(arrival_columns().size(), static_cast<size_t>(ARRIVALS))
			<< "a square with no way to the player was refused";
	}

	TEST_F(MonsterArrivalTest, AShutDoorIsNoShelterForAPlayerWithHands)
	{
		// The door hides the square and costs two steps, so five are walked.
		mock.player->set_body_plan({ EquipmentSlot::RIGHT_HAND });
		map.set_tile(Vector2D{ PLAYER_COL + 1, ROW }, TileType::CLOSED_DOOR);
		add_room(PLAYER_COL + 4, PLAYER_COL + 4);

		EXPECT_TRUE(arrival_columns().empty())
			<< "a monster appeared behind the door beside the player";
	}

	TEST_F(MonsterArrivalTest, TheNearRoomIsPassedOverForTheFarOne)
	{
		add_room(PLAYER_COL + 1, PLAYER_COL + 4);
		add_room(FAR_COL + 5, FAR_COL + 8);

		const std::vector<int> columns = arrival_columns();

		EXPECT_EQ(columns.size(), static_cast<size_t>(ARRIVALS))
			<< "a round found nowhere with a whole room free";
		for (const int column : columns)
		{
			ASSERT_GE(column, FAR_COL + 5);
		}
	}

} // namespace CppRL
