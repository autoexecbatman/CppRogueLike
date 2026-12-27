// file: CreatureSightTest.cpp
//
// What the hero sees on ground already explored. A creature is drawn only while
// its square is in view, because it may have walked off since. A thing that
// stays put is drawn where it was seen, and a mimic in disguise passes for one.
// The debug key that reveals the map shows every creature too.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=CreatureSightTest.*

#include <gtest/gtest.h>

#include <memory>

#include <nlohmann/json.hpp>

#include "src/Actor.h"
#include "src/Ai.h"
#include "src/ArmorClass.h"
#include "src/Creature.h"
#include "src/GameContext.h"
#include "src/HealthPool.h"
#include "src/Item.h"
#include "src/ItemCreator.h"
#include "src/Map.h"
#include "src/MonsterCreator.h"
#include "src/MonsterRegistry.h"
#include "src/Player.h"
#include "src/TileType.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		// Two halls side by side with a wall between them.
		constexpr int UPPER_HALL = 5;
		constexpr int LOWER_HALL = 7;
		constexpr int HALL_START = 1;
		constexpr int HALL_END = 14;
		// Where the thing looked at stands, in the upper hall.
		constexpr Vector2D WATCHED_SQUARE{ 6, UPPER_HALL };
		constexpr Vector2D BESIDE_IT{ 5, UPPER_HALL };
		// Two squares from it, and the wall stands between.
		constexpr Vector2D BEHIND_THE_WALL{ 6, LOWER_HALL };
		constexpr int ROUNDS_OF_CONFUSION = 5;
	} // namespace

	class CreatureSightTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			mock.dice.set_test_mode(false);
			mock.player = std::make_unique<Player>(BESIDE_IT);
			mock.player->armorClass = std::make_unique<ArmorClass>(10);
			mock.player->healthPool = std::make_unique<HealthPool>(20);
			ctx = mock.to_game_context();

			mock.map.init_tiles();
			for (int col = HALL_START; col <= HALL_END; ++col)
			{
				mock.map.set_tile({ col, UPPER_HALL }, TileType::FLOOR);
				mock.map.set_tile({ col, LOWER_HALL }, TileType::FLOOR);
			}
			goblin = build(MonsterId::GOBLIN);
		}

		// The hero stands there and looks round, which explores what they see.
		void look_from(Vector2D square)
		{
			mock.player->position = square;
			mock.map.compute_fov(ctx);
			mock.map.update();
		}

		// The hero sees the watched square, then goes behind the wall.
		void explore_and_leave()
		{
			look_from(BESIDE_IT);
			look_from(BEHIND_THE_WALL);
			ASSERT_TRUE(mock.map.is_explored(WATCHED_SQUARE));
			ASSERT_FALSE(mock.map.is_in_fov(WATCHED_SQUARE));
		}

		// A monster built from its record, on the watched square.
		std::unique_ptr<Creature> build(MonsterId monster)
		{
			return MonsterCreator::create(WATCHED_SQUARE, monster, ctx);
		}

		MockGameContext mock{};
		GameContext ctx{};
		std::unique_ptr<Creature> goblin{};
	};

	TEST_F(CreatureSightTest, ACreatureBehindAWallIsNotSeen)
	{
		explore_and_leave();

		EXPECT_FALSE(goblin->is_visible(ctx))
			<< "a goblin is seen through the wall";
	}

	// The hero sees four squares without a torch, and no wall stands between.
	TEST_F(CreatureSightTest, ACreatureIsSeenFourSquaresOffAndNotFive)
	{
		look_from(BESIDE_IT);
		look_from({ WATCHED_SQUARE.x + 4, UPPER_HALL });
		EXPECT_TRUE(goblin->is_visible(ctx)) << "four squares off";

		look_from({ WATCHED_SQUARE.x + 5, UPPER_HALL });
		EXPECT_FALSE(goblin->is_visible(ctx)) << "five squares off";
	}

	TEST_F(CreatureSightTest, AnItemStaysWhereItWasSeen)
	{
		const std::unique_ptr<Item> ration =
			ItemCreator::create("food_ration", WATCHED_SQUARE, ctx);
		EXPECT_FALSE(ration->is_visible(ctx)) << "on ground never explored";

		explore_and_leave();

		EXPECT_TRUE(ration->is_visible(ctx)) << "on explored ground";
	}

	// Items stay on the map out of view, so one that went would be the mimic.
	TEST_F(CreatureSightTest, AMimicInDisguiseStaysAsAnItemDoes)
	{
		const std::unique_ptr<Creature> mimic = build(MonsterId::MIMIC);

		explore_and_leave();

		EXPECT_TRUE(mimic->is_visible(ctx))
			<< "the mimic gave itself away by vanishing";
	}

	TEST_F(CreatureSightTest, AMimicThatShowedItselfIsACreatureAgain)
	{
		const std::unique_ptr<Creature> mimic = build(MonsterId::MIMIC);
		look_from(BESIDE_IT);
		mimic->ai->update(*mimic, ctx);
		ASSERT_EQ(mimic->actorData.name, "mimic") << "it is still disguised";

		explore_and_leave();

		EXPECT_FALSE(mimic->is_visible(ctx))
			<< "a revealed mimic is seen through the wall";
	}

	// Confusion makes it stagger about, looking like an item all the while.
	TEST_F(CreatureSightTest, AConfusedMimicMovesSoItIsNotRemembered)
	{
		const std::unique_ptr<Creature> mimic = build(MonsterId::MIMIC);
		mimic->apply_confusion(ROUNDS_OF_CONFUSION, ctx.gameState->get_time());

		explore_and_leave();

		EXPECT_FALSE(mimic->is_visible(ctx))
			<< "a walking item is seen through the wall";
	}

	TEST_F(CreatureSightTest, AnInvisibleCreatureInViewIsNotSeen)
	{
		goblin->add_state(ActorState::IS_INVISIBLE);

		look_from(BESIDE_IT);

		EXPECT_FALSE(goblin->is_visible(ctx));
	}

	TEST_F(CreatureSightTest, TheHeroIsSeenOnTheirOwnSquare)
	{
		look_from(BESIDE_IT);
		EXPECT_TRUE(mock.player->is_visible(ctx));

		look_from(BEHIND_THE_WALL);
		EXPECT_TRUE(mock.player->is_visible(ctx)) << "after going elsewhere";
	}

	// For debugging: with the whole map revealed, every creature is watched.
	TEST_F(CreatureSightTest, ARevealedMapShowsEveryCreature)
	{
		look_from(BEHIND_THE_WALL);
		ASSERT_FALSE(goblin->is_visible(ctx));

		mock.map.reveal();

		EXPECT_TRUE(goblin->is_visible(ctx))
			<< "the goblin is hidden on a revealed map";
	}

	TEST_F(CreatureSightTest, ANewLevelIsNotRevealed)
	{
		mock.map.reveal();

		mock.map.init_tiles();

		EXPECT_FALSE(goblin->is_visible(ctx))
			<< "the next level started revealed";
	}

	// The save says what was explored, and the creatures there hide again.
	TEST_F(CreatureSightTest, ALoadedLevelIsNotRevealed)
	{
		mock.map.reveal();
		nlohmann::json saved{};
		mock.map.save(saved);

		mock.map.load(saved);

		ASSERT_TRUE(mock.map.is_explored(WATCHED_SQUARE));
		EXPECT_FALSE(goblin->is_visible(ctx))
			<< "the loaded level was still revealed";
	}

	// end of file: CreatureSightTest.cpp

} // namespace CppRL
