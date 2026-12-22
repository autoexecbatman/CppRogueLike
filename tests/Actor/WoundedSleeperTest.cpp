// file: WoundedSleeperTest.cpp
// The Sleep spell (Player's Handbook, PDF page 279): wounding wakes a sleeper,
// and waking takes one entire round. A sleeper wounded in one round is still
// helpless through the whole of the next, and acts in the one after.
//
// Rounds are counted through the game's own turn loop: the clock moves a round
// and CreatureManager gives every creature the actions it is due.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     cd build/bin/Debug
//     ./test_exe.exe --gtest_filter=WoundedSleeperTest.*

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "src/ArmorClass.h"
#include "src/AttackKind.h"
#include "src/AttackResult.h"
#include "src/Attacker.h"
#include "src/BuffSystem.h"
#include "src/BuffType.h"
#include "src/Creature.h"
#include "src/DamageInfo.h"
#include "src/DamageResolver.h"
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
		constexpr int MANY_HIT_POINTS = 10000;
		constexpr int SPELL_ROUNDS = 25;
		// The round of the wound, then one entire round of waking.
		constexpr int ROUNDS_TO_WAKE = 2;
	} // namespace

	class WoundedSleeperTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			mock.dice.set_test_mode(false);
			mock.player = std::make_unique<Player>(Vector2D{ 10, 10 });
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
			for (int col = 5; col < 20; ++col)
			{
				mock.map.set_tile(Vector2D{ col, 10 }, TileType::FLOOR);
			}
			mock.map.compute_fov(ctx);
		}

		// A goblin that outlives anything a test does to it.
		Creature& add_goblin(Vector2D position)
		{
			mock.creatures.push_back(
				MonsterCreator::create_from_params(
					position,
					mock.monsterRegistry.get_params("goblin"),
					ctx));
			Creature& goblin = *mock.creatures.back();
			goblin.set_max_hp(MANY_HIT_POINTS);
			goblin.set_hp(MANY_HIT_POINTS);
			goblin.set_next_action_time(ctx.gameState->get_time());
			return goblin;
		}

		void lay_under(Creature& target, BuffType spell, int rounds)
		{
			mock.buffs.add_buff(
				target,
				spell,
				0,
				rounds,
				BuffApplication::ADD,
				ctx.gameState->get_time());
		}

		Creature& add_sleeper()
		{
			Creature& goblin = add_goblin(Vector2D{ 12, 10 });
			lay_under(goblin, BuffType::SLEEP, SPELL_ROUNDS);
			return goblin;
		}

		void pass_a_round()
		{
			ctx.gameState->advance_clock(TIME_UNITS_PER_ROUND);
			mock.creature_mgr.update_creatures(mock.creatures, ctx);
		}

		// Passes rounds until the creature may act, and says how many.
		int rounds_until_it_acts(const Creature& creature)
		{
			int rounds = 0;
			while (!creature.can_act() && rounds < 2 * SPELL_ROUNDS)
			{
				pass_a_round();
				++rounds;
			}
			return rounds;
		}

		int times_told(std::string_view text)
		{
			int times = 0;
			for (
				size_t index = 0;
				index < mock.messages.get_stored_message_count();
				++index)
			{
				std::string line{};
				for (
					const auto& part :
					mock.messages.get_attack_message_at(index))
				{
					line += part.text;
				}
				times += line.find(text) == std::string::npos ? 0 : 1;
			}
			return times;
		}

		MockGameContext mock{};
		GameContext ctx{ mock.to_game_context() };
	};

	TEST_F(WoundedSleeperTest, AWoundWakesASleeperAfterOneEntireRound)
	{
		Creature& goblin = add_sleeper();

		goblin.take_damage(1, ctx, DamageType::PHYSICAL);

		EXPECT_FALSE(goblin.can_act()) << "it woke at once";
		EXPECT_EQ(rounds_until_it_acts(goblin), ROUNDS_TO_WAKE);
	}

	// Both the sleeper nobody touched and the one beside a wounded sleeper.
	TEST_F(WoundedSleeperTest, AnUnhurtSleeperSleepsOn)
	{
		Creature& unhurt = add_sleeper();
		Creature& wounded = add_goblin(Vector2D{ 13, 10 });
		lay_under(wounded, BuffType::SLEEP, SPELL_ROUNDS);

		wounded.take_damage(1, ctx, DamageType::PHYSICAL);

		EXPECT_EQ(rounds_until_it_acts(unhurt), SPELL_ROUNDS);
	}

	TEST_F(WoundedSleeperTest, ASecondWoundDoesNotProlongTheSleep)
	{
		Creature& goblin = add_sleeper();
		goblin.take_damage(1, ctx, DamageType::PHYSICAL);
		pass_a_round();

		goblin.take_damage(1, ctx, DamageType::PHYSICAL);

		EXPECT_EQ(rounds_until_it_acts(goblin), ROUNDS_TO_WAKE - 1);
	}

	TEST_F(WoundedSleeperTest, ASleepAboutToEndIsNotProlonged)
	{
		Creature& goblin = add_goblin(Vector2D{ 12, 10 });
		lay_under(goblin, BuffType::SLEEP, 1);

		goblin.take_damage(1, ctx, DamageType::PHYSICAL);

		EXPECT_EQ(rounds_until_it_acts(goblin), 1);
		EXPECT_EQ(times_told("starts to wake"), 0);
	}

	// A blow that takes no hit points wounds nobody.
	TEST_F(WoundedSleeperTest, ABlowThatCostsNothingWakesNobody)
	{
		Creature& goblin = add_sleeper();
		goblin.set_temp_hp(5);

		goblin.take_damage(0, ctx, DamageType::PHYSICAL);
		goblin.take_damage(5, ctx, DamageType::PHYSICAL);

		ASSERT_EQ(goblin.get_hp(), MANY_HIT_POINTS);
		EXPECT_EQ(rounds_until_it_acts(goblin), SPELL_ROUNDS);
	}

	// The book gives this rule to Sleep alone.
	TEST_F(WoundedSleeperTest, AWoundFreesNobodyHeld)
	{
		for (const BuffType spell : { BuffType::HOLD_PERSON, BuffType::WEBBED })
		{
			mock.creatures.clear();
			Creature& goblin = add_goblin(Vector2D{ 12, 10 });
			lay_under(goblin, spell, SPELL_ROUNDS);

			goblin.take_damage(1, ctx, DamageType::PHYSICAL);

			EXPECT_EQ(rounds_until_it_acts(goblin), SPELL_ROUNDS)
				<< "spell " << static_cast<int>(spell);
		}
	}

	// A swing, a burn and a poison each arrive by their own path.
	TEST_F(WoundedSleeperTest, EveryKindOfWoundWakes)
	{
		Creature& struck = add_sleeper();
		ASSERT_EQ(
			mock.player->attacker->attack(struck, AttackKind::MELEE, ctx),
			AttackResult::LANDED);
		EXPECT_EQ(rounds_until_it_acts(struck), ROUNDS_TO_WAKE) << "a swing";

		mock.creatures.clear();
		Creature& burnt = add_sleeper();
		burnt.take_damage(
			DamageResolver::reduce_dice(
				std::vector<int>{ 4 },
				DamageType::FIRE,
				0),
			ctx);
		EXPECT_EQ(rounds_until_it_acts(burnt), ROUNDS_TO_WAKE) << "a burn";

		mock.creatures.clear();
		Creature& poisoned = add_sleeper();
		PendingPoison dose{};
		dose.roundsUntilOnset = 1;
		dose.damage = 3;
		poisoned.take_poison(dose);
		poisoned.tick_poison(ctx.gameState->get_time(), ctx);
		ASSERT_LT(poisoned.get_hp(), MANY_HIT_POINTS);
		EXPECT_EQ(rounds_until_it_acts(poisoned), ROUNDS_TO_WAKE) << "a poison";
	}

	TEST_F(WoundedSleeperTest, ThePlayerIsToldOnceThatItStartsToWake)
	{
		Creature& goblin = add_sleeper();

		goblin.take_damage(1, ctx, DamageType::PHYSICAL);
		EXPECT_EQ(times_told("goblin starts to wake."), 1);

		goblin.take_damage(1, ctx, DamageType::PHYSICAL);
		EXPECT_EQ(times_told("starts to wake"), 1);
	}

	TEST_F(WoundedSleeperTest, NothingIsSaidOfOneOutOfSightNorOneKilled)
	{
		// Beyond the lit corridor, in solid rock.
		Creature& unseen = add_goblin(Vector2D{ 30, 18 });
		lay_under(unseen, BuffType::SLEEP, SPELL_ROUNDS);
		ASSERT_FALSE(mock.map.is_in_fov(unseen.position));
		unseen.take_damage(1, ctx, DamageType::PHYSICAL);
		EXPECT_EQ(times_told("starts to wake"), 0);
		EXPECT_EQ(rounds_until_it_acts(unseen), ROUNDS_TO_WAKE);

		Creature& killed = add_sleeper();
		killed.take_damage(MANY_HIT_POINTS, ctx, DamageType::PHYSICAL);
		ASSERT_TRUE(killed.is_dead());
		EXPECT_EQ(times_told("starts to wake"), 0);
	}

	// The nearer ending is saved, so loading gives back no lost sleep.
	TEST_F(WoundedSleeperTest, ASleeperSavedWhileWakingStillWakesOnTime)
	{
		Creature& goblin = add_sleeper();
		goblin.take_damage(1, ctx, DamageType::PHYSICAL);
		nlohmann::json record{};
		goblin.save(record);

		mock.creatures.clear();
		Creature& loaded = add_goblin(Vector2D{ 12, 10 });
		loaded.load(record);

		EXPECT_TRUE(loaded.is_helpless());
		EXPECT_EQ(rounds_until_it_acts(loaded), ROUNDS_TO_WAKE);
	}

	// The buff system's half: an ending only ever moves nearer.
	TEST_F(WoundedSleeperTest, AnEndingOnlyMovesNearer)
	{
		Creature& goblin = add_goblin(Vector2D{ 12, 10 });
		const auto end_by = [this, &goblin](int latest)
		{
			return mock.buffs.end_buff_by(goblin, BuffType::SLEEP, latest);
		};
		EXPECT_EQ(end_by(100), BuffEnding::UNCHANGED) << "no buff to end";

		mock.buffs.add_buff_until_broken(goblin, BuffType::SLEEP);
		EXPECT_EQ(end_by(300), BuffEnding::MOVED_NEARER)
			<< "a lasting buff was given no end";
		EXPECT_EQ(end_by(300), BuffEnding::UNCHANGED);
		EXPECT_EQ(end_by(400), BuffEnding::UNCHANGED);
		EXPECT_EQ(end_by(200), BuffEnding::MOVED_NEARER);

		mock.buffs.update_creature_buffs(goblin, 199);
		EXPECT_TRUE(mock.buffs.has_buff(goblin, BuffType::SLEEP));
		mock.buffs.update_creature_buffs(goblin, 200);
		EXPECT_FALSE(mock.buffs.has_buff(goblin, BuffType::SLEEP));
	}

	// end of file: WoundedSleeperTest.cpp

} // namespace CppRL
