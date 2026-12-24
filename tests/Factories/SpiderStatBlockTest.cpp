// file: SpiderStatBlockTest.cpp
// The three spiders in monsters.json, by the owner's mapping: spider_small is a
// hairy spider, spider_giant a huge spider and spider_weaver a giant spider.
//
// Hit dice are eight-sided with the bonus added once to the total, so 1-1 is
// 1d8-1. The huge spider's poison waits 15 minutes, which is 15 rounds.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=SpiderStatBlockTest.*

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <string_view>

#include "src/Actor.h"
#include "src/Ai.h"
#include "src/Creature.h"
#include "src/CreatureSize.h"
#include "src/DamageInfo.h"
#include "src/DiceExpr.h"
#include "src/IntelligenceRating.h"
#include "src/MonsterCreator.h"
#include "src/MonsterHitDice.h"
#include "src/MonsterPoison.h"
#include "src/MonsterRegistry.h"
#include "src/Paths.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		struct ExpectedSpider
		{
			std::string_view key{};
			int armorClass{ 0 };
			int hitDiceCount{ 0 };
			int hitDiceBonus{ 0 };
			int thaco{ 0 };
			std::string_view damage{};
			int morale{ 0 };
			int xp{ 0 };
			CreatureSize size{ CreatureSize::MEDIUM };
			IntelligenceRating rating{ IntelligenceRating::AVERAGE };
			AiType ai{ AiType::SPIDER };
			MonsterPoison poison{};
		};

		constexpr ExpectedSpider EXPECTED_SPIDERS[] = {
			{
				.key = "spider_small",
				.armorClass = 8,
				.hitDiceCount = 1,
				.hitDiceBonus = -1,
				.thaco = 20,
				.damage = "1",
				.morale = 10,
				.xp = 65,
				.size = CreatureSize::TINY,
				.rating = IntelligenceRating::LOW,
				.ai = AiType::SPIDER,
				.poison = { 2, false, 1, 0, PoisonPenalty{ 1, { 1, 4, 1 } } },
			},
			{
				.key = "spider_giant",
				.armorClass = 6,
				.hitDiceCount = 2,
				.hitDiceBonus = 2,
				.thaco = 19,
				.damage = "1d6",
				.morale = 8,
				.xp = 270,
				.size = CreatureSize::MEDIUM,
				.rating = IntelligenceRating::ANIMAL,
				.ai = AiType::SPIDER,
				.poison = { 1, false, 15, 15, std::nullopt },
			},
			{
				.key = "spider_weaver",
				.armorClass = 4,
				.hitDiceCount = 3,
				.hitDiceBonus = 3,
				.thaco = 17,
				.damage = "1d8",
				.morale = 13,
				.xp = 420,
				.size = CreatureSize::LARGE,
				.rating = IntelligenceRating::LOW,
				.ai = AiType::WEB_SPINNER,
				.poison = { 0, true, 0, 0, std::nullopt },
			},
		};
	} // namespace

	class SpiderStatBlockTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			monsters.load(Paths::MONSTERS);
			ctx = mock.to_game_context();
			ctx.monsterRegistry = &monsters;
		}

		MonsterRegistry monsters{};
		MockGameContext mock{};
		GameContext ctx{};
	};

	TEST_F(SpiderStatBlockTest, EachRecordHoldsItsSpidersNumbers)
	{
		for (const ExpectedSpider& expected : EXPECTED_SPIDERS)
		{
			const MonsterParams& spider =
				monsters.get_params(std::string{ expected.key });
			EXPECT_EQ(spider.ac, expected.armorClass) << expected.key;
			ASSERT_EQ(spider.hitDice.counts.size(), 1u) << expected.key;
			EXPECT_EQ(spider.hitDice.sides, 8) << expected.key;
			EXPECT_EQ(
				spider.hitDice.counts.front().count,
				expected.hitDiceCount)
				<< expected.key;
			EXPECT_EQ(spider.hitDice.bonus, expected.hitDiceBonus)
				<< expected.key;
			EXPECT_EQ(spider.thaco, expected.thaco) << expected.key;
			EXPECT_EQ(spider.damage.displayRoll, expected.damage)
				<< expected.key;
			EXPECT_EQ(spider.morale, expected.morale) << expected.key;
			EXPECT_EQ(spider.hitDice.counts.front().xp, expected.xp)
				<< expected.key;
			EXPECT_EQ(spider.size, expected.size) << expected.key;
			EXPECT_EQ(spider.intelligence, expected.rating) << expected.key;
		}
	}

	// The hairy spider's bite is a fixed point: no die is rolled, and it is
	// worth exactly 1 before Strength and damage reduction.
	TEST_F(SpiderStatBlockTest, TheHairySpidersBiteIsExactlyOne)
	{
		const DamageInfo& bite = monsters.get_params("spider_small").damage;

		EXPECT_EQ(bite.dice.num, 0) << "the bite rolls a die";
		EXPECT_EQ(bite.minDamage, 1);
		EXPECT_EQ(bite.maxDamage, 1);
	}

	TEST_F(SpiderStatBlockTest, EachRecordHoldsItsSpidersPoison)
	{
		for (const ExpectedSpider& expected : EXPECTED_SPIDERS)
		{
			const std::optional<MonsterPoison>& poison =
				monsters.get_params(expected.key).poison;
			ASSERT_TRUE(poison.has_value()) << expected.key;
			EXPECT_EQ(poison->saveBonus, expected.poison.saveBonus)
				<< expected.key;
			EXPECT_EQ(poison->onsetRounds, expected.poison.onsetRounds)
				<< expected.key;
			EXPECT_EQ(poison->isDeadly, expected.poison.isDeadly)
				<< expected.key;
			EXPECT_EQ(poison->hitPointsLost, expected.poison.hitPointsLost)
				<< expected.key;
			ASSERT_EQ(
				poison->penalty.has_value(),
				expected.poison.penalty.has_value())
				<< expected.key;
			if (expected.poison.penalty.has_value())
			{
				EXPECT_EQ(
					poison->penalty->amount,
					expected.poison.penalty->amount)
					<< expected.key;
				EXPECT_EQ(
					to_text(poison->penalty->rounds),
					to_text(expected.poison.penalty->rounds))
					<< expected.key;
			}
		}
	}

	// Spiders walk on water and cross webs, theirs or another's.
	TEST_F(SpiderStatBlockTest, ASpiderBuiltFromDataWalksWebsAndSwims)
	{
		for (const ExpectedSpider& expected : EXPECTED_SPIDERS)
		{
			const auto spider =
				MonsterCreator::create(Vector2D{ 0, 0 }, expected.key, ctx);

			EXPECT_TRUE(spider->has_state(ActorState::CAN_WALK_WEBS))
				<< expected.key;
			EXPECT_TRUE(spider->has_state(ActorState::CAN_SWIM))
				<< expected.key;
			ASSERT_TRUE(spider->ai) << expected.key;
			EXPECT_EQ(spider->ai->get_ai_type(), expected.ai) << expected.key;
		}
	}

	// end of file: SpiderStatBlockTest.cpp

} // namespace CppRL
