// What a monster does when it cannot see the player.
//
// It acts on what it saw. A monster that lost the player walks to the square it
// last saw them on, looks round for ten rounds and gives up. One that came to
// the level in play walks from room to room; one the level began with keeps to
// its place. Every hunting kind shares this, spiders included, and a spider
// walks to the spot it means to lie in wait on.
//
// The player's real position is moved about while hidden, so a monster that
// reads it goes the wrong way and fails.
//
// To run only these, from build\bin\Debug:
//
//     test_exe.exe --gtest_filter=MonsterSearchTest.*
#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "src/Actor.h"
#include "src/Ai.h"
#include "src/ArmorClass.h"
#include "src/BuffSystem.h"
#include "src/BuffType.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/DamageInfo.h"
#include "src/DungeonRoom.h"
#include "src/ExperienceReward.h"
#include "src/Game.h"
#include "src/GameContext.h"
#include "src/HealthPool.h"
#include "src/Map.h"
#include "src/MonsterAttacker.h"
#include "src/MonsterRegistry.h"
#include "src/Paths.h"
#include "src/Player.h"
#include "src/PlayerAttacker.h"
#include "src/RandomDice.h"
#include "src/TileRef.h"
#include "src/TileType.h"
#include "src/TurnSchedule.h"
#include "src/Vector2D.h"
#include "tests/mocks/TestDice.h"

namespace CppRL
{

	namespace
	{

		constexpr int CORRIDOR_ROW = 5;
		constexpr int CORRIDOR_END = 30;
		// Within the player's sight, which reaches four squares.
		constexpr Vector2D SEEN_AT{ 5, CORRIDOR_ROW };
		constexpr Vector2D MONSTER_START{ 9, CORRIDOR_ROW };
		// Two cells of one square, cut off from the corridor and each other,
		// on opposite sides of the monster.
		constexpr Vector2D WEST_CELL{ 2, 20 };
		constexpr Vector2D EAST_CELL{ 35, 20 };
		// Ten rounds of looking round, and room to walk there first.
		constexpr int LONG_ENOUGH_TO_GIVE_UP = 20;

	} // namespace

	class MonsterSearchTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			game.dataManager.load_all_data(game.messageSystem);
			game.monsterRegistry.load(Paths::MONSTERS);
			game.tileConfig.load(Paths::TILE_CONFIG);
			game.bodyPlanRegistry.load(Paths::BODY_PLANS);

			player->experienceReward = std::make_unique<ExperienceReward>(0);
			player->healthPool = std::make_unique<HealthPool>(1000);
			player->armorClass = std::make_unique<ArmorClass>(10);
			player->attacker = std::make_unique<PlayerAttacker>(*player);
			player->set_strength(10);
			player->set_dexterity(10);
			player->set_constitution(10);

			ctx = game.context();
			ctx.playerOwner = &player;
			ctx.map = &map;
			ctx.creatures = &creatures;
			ctx.rooms = &rooms;

			map.init_tiles();
			open_ground(
				Vector2D{ 1, CORRIDOR_ROW },
				Vector2D{ CORRIDOR_END, CORRIDOR_ROW });
			open_ground(WEST_CELL, WEST_CELL);
			open_ground(EAST_CELL, EAST_CELL);
			hunts_as(AiType::MONSTER);
			map.compute_fov(ctx);
		}

		void TearDown() override
		{
			game.dice.set_test_mode(false);
			game.dice.clear_fixed_rolls();
		}

		void open_ground(Vector2D topLeft, Vector2D bottomRight)
		{
			for (int row = topLeft.y; row <= bottomRight.y; ++row)
			{
				for (int col = topLeft.x; col <= bottomRight.x; ++col)
				{
					map.set_tile(Vector2D{ col, row }, TileType::FLOOR);
				}
			}
		}

		// A fresh monster of that kind at its start.
		void hunts_as(AiType kind)
		{
			auto made = std::make_unique<Creature>(
				MONSTER_START,
				ActorData{ TileRef{}, "hunter", ColorPairId::WHITE_BLACK });
			made->experienceReward = std::make_unique<ExperienceReward>(0);
			made->healthPool = std::make_unique<HealthPool>(100);
			made->armorClass = std::make_unique<ArmorClass>(10);
			made->attacker = std::make_unique<MonsterAttacker>(
				*made,
				DamageInfo{ "1d4", DamageType::PHYSICAL });
			made->set_thaco(20);
			made->set_strength(8);
			made->set_dexterity(10);
			made->set_natural_attack("bite");
			made->set_monster_key("goblin");
			made->set_body_plan(game.bodyPlanRegistry.get("humanoid"));
			made->ai = Ai::make(kind);
			creatures.clear();
			creatures.push_back(std::move(made));
		}

		Creature& monster() { return *creatures.front(); }

		void put_player(Vector2D where)
		{
			player->position = where;
			map.compute_fov(ctx);
		}

		// Every die shows its highest: nobody drifts, no spider chooses an
		// ambush, and a random step points at the corridor's wall.
		void quiet_dice()
		{
			for (int queued = 0; queued < 2000; ++queued)
			{
				game.dice.set_next_roll(RandomDice::HIGHEST);
			}
		}

		// Where the monster stood after each of its turns, a round apart.
		std::vector<Vector2D> take_turns(int count)
		{
			std::vector<Vector2D> stood{};
			for (int turn = 0; turn < count; ++turn)
			{
				monster().ai->update(monster(), ctx);
				ctx.gameState->advance_clock(TIME_UNITS_PER_ROUND);
				stood.push_back(monster().position);
			}
			return stood;
		}

		// One turn in sight of the player at SEEN_AT, who then goes to a cell.
		void see_then_lose_the_player(Vector2D hidden)
		{
			put_player(SEEN_AT);
			take_turns(1);
			put_player(hidden);
			ASSERT_FALSE(map.is_in_fov(monster().position));
		}

		bool reached(const std::vector<Vector2D>& stood, Vector2D square)
		{
			for (const Vector2D& at : stood)
			{
				if (at == square)
				{
					return true;
				}
			}
			return false;
		}

		nlohmann::json saved_mind()
		{
			nlohmann::json saved{};
			monster().ai->save(saved);
			return saved;
		}

		Game game{ TEST_DICE_SEED };
		GameContext ctx{};
		Map map{ 40, 25 };
		std::unique_ptr<Player> player{ std::make_unique<Player>(SEEN_AT) };
		std::vector<std::unique_ptr<Creature>> creatures{};
		std::vector<DungeonRoom> rooms{};
	};

	// The two hiding places pull a monster that knows them opposite ways.
	TEST_F(MonsterSearchTest, EveryKindWalksToTheSquareItLastSaw)
	{
		for (
			const AiType kind : {
				AiType::MONSTER,
				AiType::RANGED_MONSTER,
				AiType::SPIDER,
				AiType::WEB_SPINNER,
			})
		{
			for (const Vector2D& hidden : { WEST_CELL, EAST_CELL })
			{
				quiet_dice();
				hunts_as(kind);
				see_then_lose_the_player(hidden);

				EXPECT_TRUE(reached(take_turns(8), SEEN_AT))
					<< encode_ai_type(kind) << ", player hidden at column "
					<< hidden.x << ", stands at column "
					<< monster().position.x;
				game.dice.clear_fixed_rolls();
			}
		}
	}

	// It holds the square while it looks round, then the square is gone.
	TEST_F(MonsterSearchTest, ItLooksRoundForTenRoundsAndGivesUp)
	{
		quiet_dice();
		see_then_lose_the_player(EAST_CELL);

		// Three squares left after the turn in sight, and one more turn that
		// finds itself there and starts the ten rounds.
		take_turns(3);
		ASSERT_EQ(monster().position, SEEN_AT);
		take_turns(10);
		EXPECT_TRUE(saved_mind().contains("lastSeenAt"))
			<< "gave up inside ten rounds";
		take_turns(1);
		EXPECT_FALSE(saved_mind().contains("lastSeenAt"))
			<< "still searching after ten rounds";
	}

	// Looking round is moving about, on ground that lets it.
	TEST_F(MonsterSearchTest, LookingRoundMovesIt)
	{
		game.dice.set_test_mode(false);
		open_ground(Vector2D{ 2, 3 }, Vector2D{ 9, 7 });
		see_then_lose_the_player(EAST_CELL);

		const std::vector<Vector2D> stood = take_turns(13);

		ASSERT_TRUE(reached(stood, SEEN_AT));
		int moves = 0;
		for (size_t turn = 4; turn < stood.size(); ++turn)
		{
			moves += stood[turn] != stood[turn - 1];
		}
		EXPECT_GE(moves, 4) << "stood still instead of looking round";
	}

	// Every die shows a 1, which used to send it at the player through rock.
	TEST_F(MonsterSearchTest, AMonsterThatNeverSawThePlayerIsNotDrawnToThem)
	{
		for (int queued = 0; queued < 200; ++queued)
		{
			game.dice.set_next_roll(1);
		}
		put_player(WEST_CELL);
		monster().position = Vector2D{ 4, CORRIDOR_ROW };

		take_turns(10);

		EXPECT_EQ(monster().position, (Vector2D{ 4, CORRIDOR_ROW }));
	}

	// It saw them go invisible: the square stays where they stood then, though
	// they walk about in plain view.
	TEST_F(MonsterSearchTest, AnInvisiblePlayerIsSoughtWhereTheyVanished)
	{
		quiet_dice();
		put_player(SEEN_AT);
		take_turns(1);
		player->add_state(ActorState::IS_INVISIBLE);
		put_player(Vector2D{ 12, CORRIDOR_ROW });

		EXPECT_TRUE(reached(take_turns(6), SEEN_AT));
	}

	// A failed save against Sanctuary ends the hunt.
	TEST_F(MonsterSearchTest, AWardedPlayerIsForgotten)
	{
		quiet_dice();
		put_player(SEEN_AT);
		take_turns(1);
		game.dice.clear_fixed_rolls();
		ctx.buffSystem->add_buff(
			*player,
			BuffType::SANCTUARY,
			0,
			50,
			BuffApplication::ADD,
			ctx.gameState->get_time());
		game.dice.set_next_roll(1);
		ASSERT_TRUE(ctx.buffSystem
				->is_turned_away_by_sanctuary(monster(), *player, ctx));
		quiet_dice();
		const Vector2D stood = monster().position;

		take_turns(3);

		EXPECT_EQ(monster().position, stood);
		EXPECT_FALSE(saved_mind().contains("lastSeenAt"));
	}

	// An archer that broke does not walk back to look for the player.
	TEST_F(MonsterSearchTest, ARoutedArcherDoesNotSearch)
	{
		quiet_dice();
		hunts_as(AiType::RANGED_MONSTER);
		see_then_lose_the_player(EAST_CELL);
		monster().add_state(ActorState::IS_FLEEING);
		const Vector2D stood = monster().position;

		take_turns(5);

		EXPECT_EQ(monster().position, stood);
	}

	TEST_F(MonsterSearchTest, TheSearchSurvivesASaveAndALoad)
	{
		quiet_dice();
		see_then_lose_the_player(EAST_CELL);

		monster().ai = Ai::create(saved_mind());
		take_turns(3);
		ASSERT_EQ(monster().position, SEEN_AT) << "the square was not kept";

		// Part way through its look round, it has only the rest to go.
		take_turns(5);
		monster().ai = Ai::create(saved_mind());
		take_turns(6);
		EXPECT_FALSE(saved_mind().contains("lastSeenAt"))
			<< "the look round began again";
	}

	class NewcomerWanderTest : public MonsterSearchTest
	{
	protected:
		void SetUp() override
		{
			MonsterSearchTest::SetUp();
			game.dice.set_test_mode(false);
			put_player(WEST_CELL);
			rooms.push_back(DungeonRoom{ 1, CORRIDOR_ROW, 3, 1 });
			rooms.push_back(DungeonRoom{ 26, CORRIDOR_ROW, 3, 1 });
			monster().position = Vector2D{ 15, CORRIDOR_ROW };
		}

		std::optional<int> goal_column()
		{
			const nlohmann::json saved = saved_mind();
			if (!saved.contains("wanderGoal"))
			{
				return std::nullopt;
			}
			return saved.at("wanderGoal").at("x").get<int>();
		}
	};

	// Two rooms at the corridor's ends: it reaches both, a step every turn.
	TEST_F(NewcomerWanderTest, ANewcomerWalksFromRoomToRoom)
	{
		monster().set_newcomer(true);

		const std::vector<Vector2D> stood = take_turns(120);

		bool sawWest = false;
		bool sawEast = false;
		for (const Vector2D& at : stood)
		{
			sawWest = sawWest || rooms[0].contains(at.x, at.y);
			sawEast = sawEast || rooms[1].contains(at.x, at.y);
		}
		EXPECT_TRUE(sawWest);
		EXPECT_TRUE(sawEast);
	}

	TEST_F(NewcomerWanderTest, TheRoomIsKeptUntilItIsReached)
	{
		monster().set_newcomer(true);
		take_turns(1);
		const std::optional<int> goal = goal_column();
		ASSERT_TRUE(goal);

		for (int turn = 0; monster().position.x != *goal; ++turn)
		{
			ASSERT_LT(turn, 20) << "never arrived";
			ASSERT_EQ(goal_column(), goal) << "changed its mind on the way";
			monster().ai = Ai::create(saved_mind());
			take_turns(1);
		}
	}

	TEST_F(NewcomerWanderTest, AResidentKeepsToItsPlace)
	{
		take_turns(120);

		EXPECT_FALSE(goal_column());
		EXPECT_FALSE(rooms[0].contains(monster().position.x, CORRIDOR_ROW));
		EXPECT_FALSE(rooms[1].contains(monster().position.x, CORRIDOR_ROW));
	}

	// No hands, and a shut door before the east room.
	TEST_F(NewcomerWanderTest, OnlyARoomItCanReachIsChosen)
	{
		monster().set_newcomer(true);
		monster().set_body_plan(game.bodyPlanRegistry.get("beast"));
		map.set_tile(Vector2D{ 20, CORRIDOR_ROW }, TileType::CLOSED_DOOR);

		for (int choice = 0; choice < 40; ++choice)
		{
			monster().ai = Ai::make(AiType::MONSTER);
			monster().position = Vector2D{ 15, CORRIDOR_ROW };
			take_turns(1);
			ASSERT_TRUE(goal_column());
			ASSERT_LE(*goal_column(), 3) << "chose the room behind the door";
		}
	}

	// A spider on its walk does not stop to lie in wait for nobody.
	TEST_F(NewcomerWanderTest, ANewcomerSpiderKeepsWalking)
	{
		hunts_as(AiType::SPIDER);
		monster().position = Vector2D{ 15, CORRIDOR_ROW };
		monster().set_newcomer(true);

		for (int turn = 0; turn < 60; ++turn)
		{
			const Vector2D before = monster().position;
			take_turns(1);
			ASSERT_NE(monster().position, before) << "stood still";
		}
	}

	TEST_F(NewcomerWanderTest, SeeingThePlayerEndsTheWalk)
	{
		monster().set_newcomer(true);
		take_turns(1);
		ASSERT_TRUE(goal_column());

		put_player(Vector2D{ monster().position.x - 3, CORRIDOR_ROW });
		take_turns(1);

		EXPECT_FALSE(goal_column());
	}

	class SpiderWalkTest : public MonsterSearchTest
	{
	protected:
		void SetUp() override
		{
			MonsterSearchTest::SetUp();
			game.dice.set_test_mode(false);
			hunts_as(AiType::SPIDER);
		}

		// Two closed chambers with an unbroken wall between them.
		void two_chambers()
		{
			map.init_tiles();
			open_ground(Vector2D{ 10, 8 }, Vector2D{ 14, 14 });
			open_ground(Vector2D{ 16, 8 }, Vector2D{ 20, 14 });
		}
	};

	// 0479: it used to be put on its ambush spot at once, up to eight squares
	// off, through walls.
	TEST_F(SpiderWalkTest, ASpiderWalksToItsAmbushAndNeverPassesAWall)
	{
		two_chambers();
		put_player(Vector2D{ 18, 11 });
		int layInWait = 0;

		for (int spider = 0; spider < 60; ++spider)
		{
			hunts_as(AiType::SPIDER);
			monster().position = Vector2D{ 12, 11 };
			Vector2D before = monster().position;
			for (const Vector2D& at : take_turns(20))
			{
				ASSERT_LE(before.chebyshev_distance_to(at), 1) << "it leapt";
				ASSERT_LE(at.x, 14) << "it passed the wall";
				before = at;
			}
			layInWait += saved_mind().at("isAmbushing").get<bool>();
		}
		EXPECT_GT(layInWait, 10) << "hardly any spider lay in wait";
	}

	// The other chamber begins three squares off, and there is no way there.
	TEST_F(SpiderWalkTest, ASpotItCannotWalkToIsNotPicked)
	{
		two_chambers();
		put_player(Vector2D{ 18, 11 });

		for (int spider = 0; spider < 100; ++spider)
		{
			hunts_as(AiType::SPIDER);
			monster().position = Vector2D{ 13, 11 };
			take_turns(1);
			const nlohmann::json saved = saved_mind();
			if (saved.contains("ambushSpot"))
			{
				ASSERT_LE(saved.at("ambushSpot").at("x").get<int>(), 14);
			}
		}
	}

	// Along the corridor every square serves, so where it settles is the
	// distance rule: 3 to 12 from the square it last saw the player on.
	TEST_F(SpiderWalkTest, ALostPlayerIsAwaitedNearWhereTheyWereSeen)
	{
		int laidInWait = 0;
		for (int spider = 0; spider < 40; ++spider)
		{
			hunts_as(AiType::SPIDER);
			monster().position = Vector2D{ 8, CORRIDOR_ROW };
			see_then_lose_the_player(EAST_CELL);

			for (
				int turn = 0;
				turn < 12 && !saved_mind().at("isAmbushing").get<bool>();
				++turn)
			{
				take_turns(1);
			}
			if (!saved_mind().at("isAmbushing").get<bool>())
			{
				continue;
			}
			++laidInWait;
			const int distance = monster().position.x - SEEN_AT.x;
			ASSERT_GE(distance < 0 ? -distance : distance, 3);

			// Nobody came: five rounds later it stops looking.
			take_turns(5);
			ASSERT_FALSE(saved_mind().contains("lastSeenAt"));
		}
		EXPECT_GT(laidInWait, 20);
	}

	// 30 in 100 a turn, 50 while it looks for a player it lost.
	TEST_F(SpiderWalkTest, ALostPlayerMakesAnAmbushLikelier)
	{
		const auto lies_in_wait_on = [this](int roll, bool hasLostPlayer)
		{
			quiet_dice();
			hunts_as(AiType::SPIDER);
			put_player(hasLostPlayer ? SEEN_AT : EAST_CELL);
			take_turns(1);
			put_player(EAST_CELL);
			game.dice.clear_fixed_rolls();
			game.dice.set_next_roll(roll);
			quiet_dice();
			take_turns(1);
			game.dice.clear_fixed_rolls();
			return saved_mind().at("isAmbushing").get<bool>();
		};

		EXPECT_TRUE(lies_in_wait_on(30, false));
		EXPECT_FALSE(lies_in_wait_on(31, false));
		EXPECT_TRUE(lies_in_wait_on(50, true));
		EXPECT_FALSE(lies_in_wait_on(51, true));
	}

	TEST_F(SpiderWalkTest, SeeingThePlayerDropsTheSpot)
	{
		two_chambers();
		put_player(Vector2D{ 18, 11 });
		monster().position = Vector2D{ 12, 11 };
		for (int turn = 0; !saved_mind().contains("ambushSpot"); ++turn)
		{
			ASSERT_LT(turn, 60);
			take_turns(1);
		}

		put_player(Vector2D{ 12, 13 });
		ASSERT_TRUE(map.is_in_fov(monster().position));
		take_turns(1);

		EXPECT_FALSE(saved_mind().contains("ambushSpot"));
	}

	// The spot is kept over a save: with the dice quiet it chooses no other.
	TEST_F(SpiderWalkTest, TheAmbushSpotSurvivesASaveAndALoad)
	{
		two_chambers();
		put_player(Vector2D{ 18, 11 });
		monster().position = Vector2D{ 12, 11 };
		for (int turn = 0; !saved_mind().contains("ambushSpot"); ++turn)
		{
			ASSERT_LT(turn, 60) << "never chose a spot more than a step off";
			take_turns(1);
		}
		const nlohmann::json spot = saved_mind().at("ambushSpot");
		monster().ai = Ai::create(saved_mind());
		quiet_dice();

		take_turns(10);

		EXPECT_EQ(monster().position.x, spot.at("x").get<int>());
		EXPECT_EQ(monster().position.y, spot.at("y").get<int>());
	}

	// 0479: a straight step at the player is stopped by the pool's bend; the
	// way round is in plain view.
	TEST_F(SpiderWalkTest, ASpiderGoesRoundWhatStandsInItsWay)
	{
		quiet_dice();
		open_ground(Vector2D{ 10, 8 }, Vector2D{ 18, 16 });
		for (int row = 10; row <= 14; ++row)
		{
			map.set_tile(Vector2D{ 14, row }, TileType::WATER);
		}
		for (const int row : { 10, 14 })
		{
			map.set_tile(Vector2D{ 13, row }, TileType::WATER);
		}
		put_player(Vector2D{ 16, 12 });
		monster().position = Vector2D{ 13, 12 };
		ASSERT_TRUE(map.is_in_fov(monster().position));

		take_turns(12);

		EXPECT_EQ(monster().get_tile_distance(player->position), 1);
	}

} // namespace CppRL
