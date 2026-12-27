// file: WaterSpawnTest.cpp
//
// That nothing is placed standing in water, and that water never closes a way.
//
// What it is for. The hero a game starts with cannot swim, so an item in
// water is out of reach, and a puddle across the only way ends the run. A
// monster's tile is picked before the monster is, so no placement can ask
// whether this one swims.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=WaterSpawnTest.*

#include <gtest/gtest.h>

#include <cassert>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "src/Actor.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/Decoration.h"
#include "src/DungeonRoom.h"
#include "src/HealthPool.h"
#include "src/Map.h"
#include "src/Player.h"
#include "src/SpawnUtils.h"
#include "src/TileRef.h"
#include "src/TileType.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		// A room small enough that a water-filled one leaves only a couple of
		// dry tiles, so a picker that ignores water lands on one almost every
		// draw.
		constexpr int ROOM_COL = 2;
		constexpr int ROOM_ROW = 2;
		constexpr int ROOM_SIZE = 4;
		constexpr int DRAWS = 200;

		// The square a picture of three rows by three is asked about: its
		// middle.
		constexpr Vector2D MIDDLE{ 10, 10 };

		// The ground round one square, and whether that square may turn to
		// water. In a picture '.' is floor, '~' water, '+' a shut door and '#'
		// rock.
		struct Surroundings
		{
			std::string name{};
			std::vector<std::string> rows{};
			bool canHoldWater{ false };
		};

		TileType ground_drawn_as(char symbol)
		{
			switch (symbol)
			{
			case '.':
			{
				return TileType::FLOOR;
			}
			case '~':
			{
				return TileType::WATER;
			}
			case '+':
			{
				return TileType::CLOSED_DOOR;
			}
			default:
			{
				assert(symbol == '#' && "a picture holds an unknown symbol");
				return TileType::WALL;
			}
			}
		}

		// spawn_water rolls the map's own dice, which are protected; a derived
		// class scripts them without widening the real interface.
		class MapWithScriptedDice : public Map
		{
		public:
			using Map::Map;
			using Map::spawn_water;

			void script_next_roll(int value) { mapRng.set_next_roll(value); }
		};
	} // namespace

	class WaterSpawnTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			ctx = mock.to_game_context();
			ctx.playerOwner = &player;
			ctx.creatures = &creatures;
			ctx.map = &map;

			map.init_tiles();
			for (int column = ROOM_COL; column < ROOM_COL + ROOM_SIZE; ++column)
			{
				for (int row = ROOM_ROW; row < ROOM_ROW + ROOM_SIZE; ++row)
				{
					map.set_tile(Vector2D{ column, row }, TileType::FLOOR);
				}
			}
		}

		// Floods every tile of the room but the one named, so a picker that
		// ignores water has fifteen chances in sixteen of answering wrongly.
		void flood_all_but(Vector2D dryTile)
		{
			for (int column = ROOM_COL; column < ROOM_COL + ROOM_SIZE; ++column)
			{
				for (int row = ROOM_ROW; row < ROOM_ROW + ROOM_SIZE; ++row)
				{
					const Vector2D here{ column, row };
					if (!(here == dryTile))
					{
						map.set_tile(here, TileType::WATER);
					}
				}
			}
		}

		// Lays the picture round MIDDLE and rolls water for that square alone.
		bool turns_to_water(const std::vector<std::string>& rows)
		{
			map.init_tiles();
			for (int row = 0; row < 3; ++row)
			{
				for (int col = 0; col < 3; ++col)
				{
					map.set_tile(
						Vector2D{ MIDDLE.x - 1 + col, MIDDLE.y - 1 + row },
						ground_drawn_as(rows.at(static_cast<size_t>(row))
								.at(static_cast<size_t>(col))));
				}
			}
			map.script_next_roll(1);
			map.spawn_water(DungeonRoom{ MIDDLE.x, MIDDLE.y, 1, 1 }, ctx);
			return map.is_water(MIDDLE);
		}

		MockGameContext mock{};
		GameContext ctx{};
		MapWithScriptedDice map{ 20, 20 };
		std::vector<std::unique_ptr<Creature>> creatures{};
		std::unique_ptr<Player> player{};
		DungeonRoom room{ ROOM_COL, ROOM_ROW, ROOM_SIZE, ROOM_SIZE };
	};

	// The one question every generation site asks: open floor answers yes;
	// water, rock, a shut door, a creature's tile and a barrel's tile each
	// answer no.
	TEST_F(WaterSpawnTest, GenerationPlacesOnlyOnDryUnobstructedTiles)
	{
		std::vector<std::unique_ptr<Decoration>> decorations{};
		ctx.decorations = &decorations;
		const Vector2D floorTile{ ROOM_COL, ROOM_ROW };
		const Vector2D pool{ ROOM_COL + 1, ROOM_ROW };
		const Vector2D shutDoor{ ROOM_COL + 2, ROOM_ROW };
		const Vector2D creatureTile{ ROOM_COL, ROOM_ROW + 1 };
		const Vector2D barrelTile{ ROOM_COL + 1, ROOM_ROW + 1 };
		const Vector2D rock{ 0, 0 };
		map.set_tile(pool, TileType::WATER);
		map.set_tile(shutDoor, TileType::CLOSED_DOOR);
		auto orc = std::make_unique<Creature>(
			creatureTile,
			ActorData{ TileRef{}, "orc", ColorPairId::WHITE_BLACK });
		orc->healthPool = std::make_unique<HealthPool>(8);
		creatures.push_back(std::move(orc));
		decorations.push_back(
			std::make_unique<Decoration>(
				Decoration{ .position = barrelTile, .name = "barrel" }));

		EXPECT_TRUE(map.can_place_at(floorTile, ctx));
		EXPECT_FALSE(map.can_place_at(pool, ctx))
			<< "a non-swimmer could never reach it";
		EXPECT_FALSE(map.can_place_at(rock, ctx));
		EXPECT_FALSE(map.can_place_at(shutDoor, ctx));
		EXPECT_FALSE(map.can_place_at(creatureTile, ctx));
		EXPECT_FALSE(map.can_place_at(barrelTile, ctx));
	}

	TEST_F(WaterSpawnTest, ADryRoomStillAnswers)
	{
		// The other half: the exclusion must not refuse every tile it is
		// offered.
		const auto position = SpawnUtils::find_random_room_position(room, ctx);

		ASSERT_TRUE(position.has_value())
			<< "a room of dry floor gave no spawn tile at all";
		EXPECT_FALSE(map.is_water(*position));
	}

	TEST_F(WaterSpawnTest, NoSpawnTileIsEverWater)
	{
		const Vector2D onlyDryTile{ ROOM_COL, ROOM_ROW };
		flood_all_but(onlyDryTile);

		for (int draw = 0; draw < DRAWS; ++draw)
		{
			const auto position =
				SpawnUtils::find_random_room_position(room, ctx);
			ASSERT_TRUE(position.has_value())
				<< "the one dry tile was never offered";
			ASSERT_FALSE(map.is_water(*position))
				<< "draw " << draw << " put a creature in the water at "
				<< position->x << "," << position->y;
		}
	}

	// A tile turns to water on a 5 percent chance: 1d100 at or under 5, five
	// faces in a hundred. The highest of them is the one an off-by-one drops.
	TEST_F(WaterSpawnTest, TheFifthFaceOfTheDieMakesWater)
	{
		const Vector2D tile{ ROOM_COL + 1, ROOM_ROW + 1 };
		map.script_next_roll(5);

		map.spawn_water(DungeonRoom{ tile.x, tile.y, 1, 1 }, ctx);

		EXPECT_TRUE(map.is_water(tile)) << "a roll of 5 left the floor dry";
	}

	// The face above the chance is the first that stays dry.
	TEST_F(WaterSpawnTest, TheSixthFaceOfTheDieLeavesFloor)
	{
		const Vector2D tile{ ROOM_COL + 1, ROOM_ROW + 1 };
		map.script_next_roll(6);

		map.spawn_water(DungeonRoom{ tile.x, tile.y, 1, 1 }, ctx);

		EXPECT_FALSE(map.is_water(tile)) << "a roll of 6 made water";
	}

	// A square turns to water only where the dry squares beside it stay joined
	// round it, so whoever cannot swim can always walk past. Squares that touch
	// at a corner alone are not joined.
	TEST_F(WaterSpawnTest, WaterNeverClosesAWay)
	{
		const std::vector<Surroundings> surroundings{
			{ "open floor", { "...", "...", "..." }, true },
			{ "along a wall", { "###", "...", "..." }, true },
			{ "in a corner", { "###", "#..", "#.." }, true },
			{ "beside a puddle", { "...", "..~", "..." }, true },
			{ "the end of a dead end", { "###", "#..", "###" }, true },
			{ "a passage", { "###", "...", "###" }, false },
			{ "a passage running down", { "#.#", "#.#", "#.#" }, false },
			{ "a bend", { "###", "#..", "#.#" }, false },
			{ "a crossing", { "#.#", "...", "#.#" }, false },
			{ "in front of a door", { "#+#", "...", "..." }, false },
			{ "beside a puddle by a wall", { "###", "...", ".~." }, false },
		};

		for (const Surroundings& place : surroundings)
		{
			EXPECT_EQ(turns_to_water(place.rows), place.canHoldWater)
				<< place.name;
		}
	}

} // namespace CppRL
