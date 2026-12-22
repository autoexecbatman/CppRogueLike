// file: UnableToActTest.cpp
// A creature that is asleep or held takes no action, whatever kind it is. The
// question is asked once, in Creature::update, before any behaviour runs, so no
// behaviour can forget it.
//
// Every monster in monsters.json is put beside the player and four tiles off,
// asleep and then held, and given thirty turns. It may not move, wound the
// player or spin a web. The same turns are given to the attackers awake, which
// shows the turns are enough for each of them to act.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     cd build/bin/Debug
//     ./test_exe.exe --gtest_filter=UnableToActTest.*

#include <gtest/gtest.h>

#include <memory>
#include <string>

#include "src/ArmorClass.h"
#include "src/Attacker.h"
#include "src/BuffType.h"
#include "src/Creature.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/HealthPool.h"
#include "src/MonsterCreator.h"
#include "src/Player.h"
#include "src/PlayerAttacker.h"
#include "src/TileType.h"
#include "src/TurnSchedule.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		constexpr Vector2D HERO_TILE{ 10, 10 };
		constexpr int BESIDE = 1;
		constexpr int WITHIN_BOWSHOT = 4;
		constexpr int TURNS = 30;
		// No blow or spell in a test ends the player's life.
		constexpr int MANY_HIT_POINTS = 10000;
		// Longer than any test runs.
		constexpr int LONG_SPELL_ROUNDS = 500;
	} // namespace

	class UnableToActTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			// Real dice, seeded, so each behaviour takes its own choices.
			mock.dice.set_test_mode(false);
			mock.player = std::make_unique<Player>(HERO_TILE);
			Player& hero = *mock.player;
			hero.experienceReward = std::make_unique<ExperienceReward>(0);
			hero.armorClass = std::make_unique<ArmorClass>(10);
			hero.healthPool = std::make_unique<HealthPool>(MANY_HIT_POINTS);
			hero.attacker = std::make_unique<PlayerAttacker>(hero);
			hero.set_strength(10);
			hero.set_dexterity(10);
			hero.set_constitution(10);
			hero.set_wisdom(10);

			mock.map.init_tiles();
			for (int row = 5; row < 16; ++row)
			{
				for (int col = 5; col < 20; ++col)
				{
					mock.map.set_tile(Vector2D{ col, row }, TileType::FLOOR);
				}
			}
			mock.map.compute_fov(ctx);
		}

		// The only monster on the level, this many tiles east of the player.
		Creature& place(const std::string& key, int distance)
		{
			mock.creatures.clear();
			mock.spellTiles.clear();
			mock.creatures.push_back(
				MonsterCreator::create_from_params(
					Vector2D{ HERO_TILE.x + distance, HERO_TILE.y },
					mock.monsterRegistry.get_params(key),
					ctx));
			return *mock.creatures.back();
		}

		void lay_under(Creature& monster, BuffType spell, int rounds)
		{
			mock.buffs.add_buff(
				monster,
				spell,
				0,
				rounds,
				BuffApplication::ADD,
				ctx.gameState->get_time());
		}

		// Gives the monster its turns and says what it did first, or nothing.
		std::string first_deed(Creature& monster)
		{
			for (int turn = 0; turn < TURNS; ++turn)
			{
				const Vector2D stoodAt = monster.position;
				const size_t websBefore = mock.spellTiles.size();
				mock.player->set_hp(MANY_HIT_POINTS);

				monster.update(ctx);

				if (monster.position != stoodAt)
				{
					return "moved";
				}
				if (mock.player->get_hp() < MANY_HIT_POINTS)
				{
					return "wounded the player";
				}
				if (mock.spellTiles.size() != websBefore)
				{
					return "spun a web";
				}
			}
			return {};
		}

		// Every monster in the registry, under one spell, at both distances.
		void expect_nobody_acts_under(BuffType spell)
		{
			const auto keys = mock.monsterRegistry.get_all_keys();
			ASSERT_FALSE(keys.empty());
			for (const std::string& key : keys)
			{
				for (const int distance : { BESIDE, WITHIN_BOWSHOT })
				{
					Creature& monster = place(key, distance);
					lay_under(monster, spell, LONG_SPELL_ROUNDS);
					EXPECT_EQ(first_deed(monster), "")
						<< key << " at distance " << distance;
				}
			}
		}

		MockGameContext mock{};
		GameContext ctx{ mock.to_game_context() };
	};

	TEST_F(UnableToActTest, NoSleepingMonsterActs)
	{
		expect_nobody_acts_under(BuffType::SLEEP);
	}

	TEST_F(UnableToActTest, NoHeldMonsterActs)
	{
		expect_nobody_acts_under(BuffType::HOLD_PERSON);
	}

	// The web spell holds as Hold Person does.
	TEST_F(UnableToActTest, NoWebbedMonsterActs)
	{
		expect_nobody_acts_under(BuffType::WEBBED);
	}

	// One of each behaviour that attacks. A silent one here would make the
	// tests above pass for the wrong reason.
	TEST_F(UnableToActTest, TheSameMonstersAwakeDoAct)
	{
		for (
			const char* key : {
				"goblin",
				"spider_small",
				"spider_giant",
				"spider_weaver",
				"archer",
				"lich",
				"mage",
				"medusa",
			})
		{
			EXPECT_NE(first_deed(place(key, BESIDE)), "") << key;
		}
	}

	// Confusion swaps the monster's behaviour for a stumbling one, and a
	// sleeper does not stumble.
	TEST_F(UnableToActTest, AConfusedSleeperLiesStill)
	{
		Creature& goblin = place("goblin", WITHIN_BOWSHOT);
		lay_under(goblin, BuffType::SLEEP, LONG_SPELL_ROUNDS);
		goblin.apply_confusion(LONG_SPELL_ROUNDS, ctx.gameState->get_time());

		EXPECT_EQ(first_deed(goblin), "");
	}

	// Breaking out of a spider's web is an action, so a sleeper does not try.
	TEST_F(UnableToActTest, ASleeperDoesNotStruggleInAWeb)
	{
		Creature& goblin = place("goblin", WITHIN_BOWSHOT);
		goblin.apply_web_effect(3, 1, nullptr);
		lay_under(goblin, BuffType::SLEEP, LONG_SPELL_ROUNDS);
		ASSERT_TRUE(goblin.is_webbed());

		EXPECT_EQ(first_deed(goblin), "");
		EXPECT_TRUE(goblin.is_webbed()) << "the sleeper broke the web";
	}

	// The spell's end gives the turns back.
	TEST_F(UnableToActTest, AMonsterActsAgainWhenTheSpellEnds)
	{
		Creature& spider = place("spider_small", BESIDE);
		lay_under(spider, BuffType::SLEEP, 1);
		ASSERT_EQ(first_deed(spider), "");

		ctx.gameState->advance_clock(TIME_UNITS_PER_ROUND);

		EXPECT_NE(first_deed(spider), "") << "the spider never woke";
	}

	TEST_F(UnableToActTest, CanActAnswersForTheDeadTheSleepingAndTheHeld)
	{
		EXPECT_TRUE(place("goblin", BESIDE).can_act());

		Creature& sleeper = place("goblin", BESIDE);
		lay_under(sleeper, BuffType::SLEEP, LONG_SPELL_ROUNDS);
		EXPECT_FALSE(sleeper.can_act());

		Creature& held = place("goblin", BESIDE);
		lay_under(held, BuffType::HOLD_PERSON, LONG_SPELL_ROUNDS);
		EXPECT_FALSE(held.can_act());

		Creature& dead = place("goblin", BESIDE);
		dead.set_hp(0);
		EXPECT_FALSE(dead.can_act());
	}

	// end of file: UnableToActTest.cpp

} // namespace CppRL
