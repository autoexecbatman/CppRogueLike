// How often monsters come to a level in play, and how many may live there.
//
// The pace is data, in data/content/encounters.json: a check every so many
// rounds, a chance in a hundred that it brings a monster, and a limit that
// counts newcomers alone. The checks are owed by the rounds that pass, so a
// player who acts twice in a round draws no more monsters than one who acts
// once.
//
// To run only these, from build\bin\Debug:
//
//     test_exe.exe --gtest_filter=NewcomerPaceTest.*
#include <gtest/gtest.h>

#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "src/Actor.h"
#include "src/ArmorClass.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/CreatureManager.h"
#include "src/DungeonRoom.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/HealthPool.h"
#include "src/Map.h"
#include "src/Paths.h"
#include "src/Player.h"
#include "src/TileRef.h"
#include "src/TileType.h"
#include "src/TurnSchedule.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"
#include "tests/mocks/TempTestPath.h"

namespace CppRL
{

	namespace
	{

		constexpr int ROW = 5;
		constexpr int PLAYER_COL = 2;
		constexpr int LAST_COL = 40;

	} // namespace

	class NewcomerPaceTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			rulesFile = temp_test_path("encounters.json");
			mock.dice.set_test_mode(false);
			mock.player = std::make_unique<Player>(Vector2D{ PLAYER_COL, ROW });
			mock.player->experienceReward =
				std::make_unique<ExperienceReward>(0);
			mock.player->armorClass = std::make_unique<ArmorClass>(10);
			mock.player->healthPool = std::make_unique<HealthPool>(100);
			ctx = mock.to_game_context();
			ctx.map = &map;
			map.init_tiles();
			for (int col = PLAYER_COL; col <= LAST_COL; ++col)
			{
				map.set_tile(Vector2D{ col, ROW }, TileType::FLOOR);
			}
			mock.rooms.push_back(
				DungeonRoom{ PLAYER_COL, ROW, LAST_COL - PLAYER_COL + 1, 1 });
		}

		void TearDown() override { std::filesystem::remove(rulesFile); }

		// Loads a pace of the test's own through the file the game would read.
		void use_rules(int roundsBetweenChecks, int chancePercent, int limit)
		{
			write_rules(
				nlohmann::json{
					{ "roundsBetweenChecks", roundsBetweenChecks },
					{ "chancePercent", chancePercent },
					{ "limit", limit },
				});
			mock.creature_mgr.load_newcomer_rules(rulesFile.string());
		}

		void write_rules(const nlohmann::json& newcomers)
		{
			std::ofstream out(rulesFile);
			out << nlohmann::json{ { "newcomers", newcomers } }.dump(2);
		}

		// What loading a file with one field changed, or erased by a null,
		// threw. Empty when it was accepted.
		std::string refusal_of(
			const std::string& field,
			const nlohmann::json& value)
		{
			nlohmann::json newcomers{
				{ "roundsBetweenChecks", 10 },
				{ "chancePercent", 10 },
				{ "limit", 10 },
			};
			if (value.is_null())
			{
				newcomers.erase(field);
			}
			else
			{
				newcomers[field] = value;
			}
			write_rules(newcomers);
			try
			{
				mock.creature_mgr.load_newcomer_rules(rulesFile.string());
			}
			catch (const std::exception& refusal)
			{
				return refusal.what();
			}
			return "";
		}

		// Runs the checks owed as the round count goes from one to the other.
		void pass_rounds(int roundsBefore, int roundsAfter)
		{
			ctx.gameState->set_rounds_run(roundsAfter);
			mock.creature_mgr.check_for_newcomers(roundsBefore, ctx);
		}

		void add_resident(int index)
		{
			auto resident = std::make_unique<Creature>(
				Vector2D{ index, ROW + 2 },
				ActorData{ TileRef{}, "resident", ColorPairId::WHITE_BLACK });
			resident->healthPool = std::make_unique<HealthPool>(10);
			mock.creatures.push_back(std::move(resident));
		}

		// Newcomers over a span of rounds played through the game's own turn,
		// each taken off the level as it comes.
		size_t newcomers_in_play(int rounds, int timePerAction)
		{
			ctx.gameState->set_time(0);
			ctx.gameState->set_rounds_run(0);
			size_t came = 0;
			while (ctx.gameState->get_time() < rounds * TIME_UNITS_PER_ROUND)
			{
				ctx.gameState->advance_clock(timePerAction);
				ctx.gameState->set_game_status(GameStatus::NEW_TURN);
				ctx.gameLoopCoordinator->update(ctx);
				came += mock.creatures.size();
				mock.creatures.clear();
			}
			return came;
		}

		std::filesystem::path rulesFile{};
		MockGameContext mock{};
		GameContext ctx{};
		Map map{ DEFAULT_MAP_WIDTH, DEFAULT_MAP_HEIGHT };
	};

	// The owner's pace: one newcomer every 100 rounds on average, as the DMG
	// has it for a dangerous part of a dungeon, and at most 10 of them alive.
	TEST_F(NewcomerPaceTest, TheGamesFileHoldsTheOwnersPace)
	{
		mock.creature_mgr.load_newcomer_rules(Paths::ENCOUNTERS);

		const NewcomerRules& rules = mock.creature_mgr.get_newcomer_rules();
		EXPECT_EQ(rules.roundsBetweenChecks, 10);
		EXPECT_EQ(rules.chancePercent, 10);
		EXPECT_EQ(rules.limit, 10);
	}

	TEST_F(NewcomerPaceTest, AMissingFileIsRefusedByName)
	{
		try
		{
			mock.creature_mgr.load_newcomer_rules("data/content/no_such.json");
			FAIL() << "a file that does not exist was accepted";
		}
		catch (const std::exception& refusal)
		{
			EXPECT_NE(
				std::string{ refusal.what() }.find("no_such.json"),
				std::string::npos)
				<< refusal.what();
		}
	}

	TEST_F(NewcomerPaceTest, AMissingFieldIsRefused)
	{
		for (
			const char* field :
			{ "roundsBetweenChecks", "chancePercent", "limit" })
		{
			EXPECT_NE(refusal_of(field, nullptr), "") << field;
		}
	}

	TEST_F(NewcomerPaceTest, ANumberThatIsNoPaceIsRefused)
	{
		EXPECT_NE(refusal_of("roundsBetweenChecks", 0), "");
		EXPECT_NE(refusal_of("chancePercent", -1), "");
		EXPECT_NE(refusal_of("chancePercent", 101), "");
		EXPECT_NE(refusal_of("limit", -1), "");
	}

	// A fraction would lose its part after the point, so a chance of 0.5
	// would play as never.
	TEST_F(NewcomerPaceTest, ANumberThatIsNotWholeIsRefusedByName)
	{
		for (
			const char* field :
			{ "roundsBetweenChecks", "chancePercent", "limit" })
		{
			for (
				const nlohmann::json& value :
				{ nlohmann::json(1.5), nlohmann::json(true) })
			{
				EXPECT_NE(
					refusal_of(field, value).find(field),
					std::string::npos)
					<< field << " " << value;
			}
		}
	}

	// The ends of each range are a pace: always, never, and nobody at all.
	TEST_F(NewcomerPaceTest, TheEndsOfEachRangeAreAccepted)
	{
		EXPECT_EQ(refusal_of("roundsBetweenChecks", 1), "");
		EXPECT_EQ(refusal_of("chancePercent", 0), "");
		EXPECT_EQ(refusal_of("chancePercent", 100), "");
		EXPECT_EQ(refusal_of("limit", 0), "");
	}

	TEST_F(NewcomerPaceTest, ACheckIsOwedOnlyWhenItsRoundIsReached)
	{
		use_rules(10, 100, 10);

		pass_rounds(0, 9);
		EXPECT_EQ(mock.creatures.size(), 0u) << "nine rounds, no check yet";
		pass_rounds(9, 10);
		EXPECT_EQ(mock.creatures.size(), 1u) << "the tenth round owes one";
		pass_rounds(10, 10);
		EXPECT_EQ(mock.creatures.size(), 1u)
			<< "a second action in the same round owes nothing";
	}

	TEST_F(NewcomerPaceTest, ALongActionOwesEveryCheckItCrosses)
	{
		use_rules(10, 100, 10);

		pass_rounds(5, 35);

		EXPECT_EQ(mock.creatures.size(), 3u) << "rounds 10, 20 and 30";
	}

	TEST_F(NewcomerPaceTest, TheChanceDecidesWhetherOneComes)
	{
		use_rules(10, 10, 10);

		mock.dice.set_next_roll(11);
		pass_rounds(0, 10);
		EXPECT_EQ(mock.creatures.size(), 0u) << "11 is over 10 in a hundred";

		mock.dice.set_next_roll(10);
		pass_rounds(10, 20);
		EXPECT_EQ(mock.creatures.size(), 1u) << "10 is within it";
	}

	TEST_F(NewcomerPaceTest, TheMonstersALevelBeganWithLeaveTheLimitAlone)
	{
		constexpr int RESIDENTS = 30;
		use_rules(10, 100, 3);
		for (int index = 0; index < RESIDENTS; ++index)
		{
			add_resident(index);
		}

		pass_rounds(0, 100);

		EXPECT_EQ(mock.creatures.size(), RESIDENTS + 3u)
			<< "ten checks, and three newcomers are the limit";
		for (size_t index = 0; index < mock.creatures.size(); ++index)
		{
			EXPECT_EQ(mock.creatures[index]->is_newcomer(), index >= RESIDENTS)
				<< "creature " << index;
		}
	}

	// A newcomer killed in the round leaves its place before the dead are
	// swept off the level.
	TEST_F(NewcomerPaceTest, ADeadNewcomerLeavesItsPlaceFree)
	{
		use_rules(10, 100, 1);
		pass_rounds(0, 10);
		ASSERT_EQ(mock.creatures.size(), 1u);

		mock.creatures.front()->healthPool->set_hp(0);
		ASSERT_TRUE(mock.creatures.front()->is_dead());
		pass_rounds(10, 20);

		EXPECT_EQ(mock.creatures.size(), 2u);
	}

	// Without this the limit would start again from nobody on every load.
	TEST_F(NewcomerPaceTest, ANewcomerIsStillOneAfterSaveAndLoad)
	{
		use_rules(10, 100, 10);
		pass_rounds(0, 10);
		ASSERT_EQ(mock.creatures.size(), 1u);

		nlohmann::json saved{};
		mock.creatures.front()->save(saved);
		Creature loaded{
			Vector2D{ 0, 0 },
			ActorData{ TileRef{}, "blank", ColorPairId::WHITE_BLACK },
		};
		ASSERT_FALSE(loaded.is_newcomer());
		loaded.load(saved);

		EXPECT_TRUE(loaded.is_newcomer());
	}

	// 0515: acting twice a round used to double the monsters.
	TEST_F(NewcomerPaceTest, TwoActionsARoundDrawAsManyAsOne)
	{
		constexpr int ROUNDS = 200;
		use_rules(10, 100, 10);

		EXPECT_EQ(newcomers_in_play(ROUNDS, TIME_UNITS_PER_ROUND), 20u);
		EXPECT_EQ(newcomers_in_play(ROUNDS, TIME_UNITS_PER_ROUND / 2), 20u);
	}

} // namespace CppRL
