// file: AttackRollTest.cpp
// What decides whether an attack lands (Player's Handbook, combat chapter): the
// die against the number needed, except that a natural 20 always hits, a
// natural 1 always misses, and a sleeping or held defender is always hit.
//
// The first tests count the faces of the die that hit, which the book's rule
// fixes for any number needed. The rest make real attacks, by the player and by
// a monster, in melee and at range.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     cd build/bin/Debug
//     ./test_exe.exe --gtest_filter=AttackRollTest.*

#include <gtest/gtest.h>

#include <memory>
#include <string>

#include "src/ArmorClass.h"
#include "src/AttackKind.h"
#include "src/AttackResult.h"
#include "src/Attacker.h"
#include "src/BuffType.h"
#include "src/Creature.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/HealthPool.h"
#include "src/MonsterCreator.h"
#include "src/Player.h"
#include "src/PlayerAttacker.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		constexpr int MANY_HIT_POINTS = 10000;
		constexpr int LONG_SPELL_ROUNDS = 500;
		constexpr int DIE_FACES = 20;

		int faces_that_hit(int rollNeeded, bool isTargetHelpless)
		{
			int hits = 0;
			for (int face = 1; face <= DIE_FACES; ++face)
			{
				hits += AttackRoll::decide(face, rollNeeded, isTargetHelpless)
							.isHit ?
					1 :
					0;
			}
			return hits;
		}
	} // namespace

	// Needing 11, the faces 11 to 20 hit.
	TEST(AttackRollRuleTest, AnOrdinaryNumberIsMetOrBeaten)
	{
		EXPECT_FALSE(AttackRoll::decide(10, 11, false).isHit);
		EXPECT_TRUE(AttackRoll::decide(11, 11, false).isHit);
		EXPECT_EQ(faces_that_hit(11, false), 10);
	}

	// However good the armour, one face in twenty still hits.
	TEST(AttackRollRuleTest, OnlyTheTwentyHitsWhatCannotBeReached)
	{
		for (const int rollNeeded : { 20, 21, 25, 40 })
		{
			EXPECT_EQ(faces_that_hit(rollNeeded, false), 1) << rollNeeded;
			EXPECT_TRUE(AttackRoll::decide(20, rollNeeded, false).isHit);
		}
	}

	// However skilled the attacker, one face in twenty still misses.
	TEST(AttackRollRuleTest, OnlyTheOneMissesWhatCannotBeMissed)
	{
		for (const int rollNeeded : { 2, 1, 0, -10 })
		{
			EXPECT_EQ(faces_that_hit(rollNeeded, false), 19) << rollNeeded;
			EXPECT_FALSE(AttackRoll::decide(1, rollNeeded, false).isHit);
		}
	}

	TEST(AttackRollRuleTest, EveryFaceHitsTheHelpless)
	{
		for (const int rollNeeded : { -10, 1, 11, 20, 40 })
		{
			EXPECT_EQ(faces_that_hit(rollNeeded, true), DIE_FACES)
				<< rollNeeded;
		}
	}

	// The message names a rule only where it overturned the numbers.
	TEST(AttackRollRuleTest, TheMessageNamesTheRuleThatOverturnedTheNumbers)
	{
		const auto text = [](int face, int rollNeeded, bool isTargetHelpless)
		{
			return AttackRoll::describe(
				AttackRoll::decide(face, rollNeeded, isTargetHelpless).rule,
				rollNeeded);
		};

		EXPECT_EQ(text(12, 11, false), " vs 11");
		EXPECT_EQ(text(20, 11, false), " vs 11");
		EXPECT_EQ(text(1, 11, false), " vs 11");
		EXPECT_EQ(text(12, 11, true), " vs 11");
		EXPECT_EQ(text(20, 25, false), " vs 25, but a natural 20 always hits");
		EXPECT_EQ(text(1, -5, false), " vs -5, but a natural 1 always misses");
		EXPECT_EQ(text(3, 11, true), " vs 11, but the target is helpless");
		EXPECT_EQ(text(1, -5, true), " vs -5, but the target is helpless");
	}

	class AttackRollTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			mock.player = std::make_unique<Player>(Vector2D{ 10, 10 });
			hero().experienceReward = std::make_unique<ExperienceReward>(0);
			hero().armorClass = std::make_unique<ArmorClass>(10);
			hero().healthPool = std::make_unique<HealthPool>(MANY_HIT_POINTS);
			hero().attacker = std::make_unique<PlayerAttacker>(hero());
			hero().set_strength(10);
			hero().set_dexterity(10);
			hero().set_constitution(10);
			hero().set_wisdom(10);

			mock.creatures.push_back(
				MonsterCreator::create_from_params(
					Vector2D{ 11, 10 },
					mock.monsterRegistry.get_params("goblin"),
					ctx));
			goblin().set_max_hp(MANY_HIT_POINTS);
			goblin().set_hp(MANY_HIT_POINTS);
			goblin().set_strength(10);
			goblin().set_dexterity(10);
			mock.dice.set_test_mode(true);
		}

		void TearDown() override { mock.dice.clear_fixed_rolls(); }

		Player& hero() { return *mock.player; }

		Creature& goblin() { return *mock.creatures.front(); }

		// One attack with the d20 showing this face. The rolls behind it are
		// ones, so none of them could pass for the d20 and hit.
		AttackResult strike(
			Creature& attacker,
			Creature& target,
			AttackKind kind,
			int face)
		{
			mock.dice.clear_fixed_rolls();
			mock.dice.set_next_d20(face);
			mock.dice.set_next_roll(1);
			mock.dice.set_next_roll(1);
			return attacker.attacker->attack(target, kind, ctx);
		}

		void lay_under(Creature& target, BuffType spell)
		{
			mock.buffs.add_buff(
				target,
				spell,
				0,
				LONG_SPELL_ROUNDS,
				BuffApplication::ADD,
				ctx.gameState->get_time());
		}

		std::string last_message()
		{
			std::string line{};
			const size_t count = mock.messages.get_stored_message_count();
			if (count == 0)
			{
				return line;
			}
			for (
				const auto& part :
				mock.messages.get_attack_message_at(count - 1))
			{
				line += part.text;
			}
			return line;
		}

		MockGameContext mock{};
		GameContext ctx{ mock.to_game_context() };
	};

	// THAC0 20 against armour class -5 needs a 25.
	TEST_F(AttackRollTest, ATwentyPiercesArmourNoRollCanReach)
	{
		hero().set_thaco(20);
		goblin().set_thaco(20);
		hero().armorClass->set_armor_class(-5);
		goblin().armorClass->set_armor_class(-5);

		for (const AttackKind kind : { AttackKind::MELEE, AttackKind::RANGED })
		{
			EXPECT_EQ(strike(hero(), goblin(), kind, 20), AttackResult::LANDED);
			EXPECT_EQ(strike(hero(), goblin(), kind, 19), AttackResult::MISSED);
		}
		EXPECT_EQ(
			strike(goblin(), hero(), AttackKind::MELEE, 20),
			AttackResult::LANDED);
		EXPECT_EQ(
			strike(goblin(), hero(), AttackKind::MELEE, 19),
			AttackResult::MISSED);
	}

	// THAC0 5 against armour class 10 needs a -5.
	TEST_F(AttackRollTest, AOneMissesWhateverTheSkill)
	{
		hero().set_thaco(5);
		goblin().set_thaco(5);
		hero().armorClass->set_armor_class(10);
		goblin().armorClass->set_armor_class(10);

		for (const AttackKind kind : { AttackKind::MELEE, AttackKind::RANGED })
		{
			EXPECT_EQ(strike(hero(), goblin(), kind, 1), AttackResult::MISSED);
			EXPECT_EQ(strike(hero(), goblin(), kind, 2), AttackResult::LANDED);
		}
		EXPECT_EQ(
			strike(goblin(), hero(), AttackKind::MELEE, 1),
			AttackResult::MISSED);
	}

	// Asleep, under Hold Person or in the Web spell, on the worst roll there
	// is.
	TEST_F(AttackRollTest, ASleepingOrHeldTargetIsAlwaysHit)
	{
		hero().set_thaco(20);
		goblin().armorClass->set_armor_class(-5);

		for (
			const BuffType spell : {
				BuffType::SLEEP,
				BuffType::HOLD_PERSON,
				BuffType::WEBBED,
			})
		{
			ASSERT_EQ(
				strike(hero(), goblin(), AttackKind::MELEE, 2),
				AttackResult::MISSED);
			lay_under(goblin(), spell);
			ASSERT_TRUE(goblin().is_helpless());
			for (
				const AttackKind kind :
				{ AttackKind::MELEE, AttackKind::RANGED })
			{
				EXPECT_EQ(
					strike(hero(), goblin(), kind, 1),
					AttackResult::LANDED)
					<< "spell " << static_cast<int>(spell);
			}
			mock.buffs.remove_buff(goblin(), spell);
		}
	}

	// The state asked about is the target's. An attacker's own is no help.
	TEST_F(AttackRollTest, AHelplessAttackerGainsNothing)
	{
		goblin().set_thaco(20);
		hero().armorClass->set_armor_class(-5);
		lay_under(goblin(), BuffType::HOLD_PERSON);

		EXPECT_EQ(
			strike(goblin(), hero(), AttackKind::MELEE, 2),
			AttackResult::MISSED);
	}

	TEST_F(AttackRollTest, TheMessageSaysWhyTheNumbersWereOverturned)
	{
		hero().set_thaco(20);
		goblin().armorClass->set_armor_class(-5);

		strike(hero(), goblin(), AttackKind::MELEE, 20);
		EXPECT_NE(
			last_message().find("20 vs 25, but a natural 20 always hits. Hit!"),
			std::string::npos)
			<< last_message();

		hero().set_thaco(5);
		goblin().armorClass->set_armor_class(10);
		strike(hero(), goblin(), AttackKind::MELEE, 1);
		EXPECT_NE(
			last_message().find(
				"1 vs -5, but a natural 1 always misses. Miss!"),
			std::string::npos)
			<< last_message();

		hero().set_thaco(20);
		lay_under(goblin(), BuffType::SLEEP);
		strike(hero(), goblin(), AttackKind::MELEE, 3);
		EXPECT_NE(
			last_message().find("3 vs 10, but the target is helpless. Hit!"),
			std::string::npos)
			<< last_message();
	}

	// end of file: AttackRollTest.cpp

} // namespace CppRL
