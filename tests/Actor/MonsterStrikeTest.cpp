// file: MonsterStrikeTest.cpp
// A monster's blow injects the poison its record holds, whatever kind of
// monster it is.
//
// What it is for. Poison is a fact about a monster's bite, so it is written in
// the record: the bonus its victims save with, the rounds before it works, the
// hit points it takes and the penalty it leaves. The strikers here are goblins
// given a poison of their own, because no code may ask which kind of monster is
// poisonous.
//
// Poison needs a wound to enter by, so a blow that misses injects nothing. A
// save adds the record's bonus and the victim's Constitution adjustment to a
// d20.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=MonsterStrikeTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>

#include "src/Actor.h"
#include "src/ArmorClass.h"
#include "src/BuffSystem.h"
#include "src/Creature.h"
#include "src/CreatureClass.h"
#include "src/DamageInfo.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/HealthPool.h"
#include "src/InventoryData.h"
#include "src/Map.h"
#include "src/MonsterPoison.h"
#include "src/MonsterRegistry.h"
#include "src/MonsterStrike.h"
#include "src/Player.h"
#include "src/SavingThrow.h"
#include "src/TileType.h"
#include "src/Vector2D.h"
#include "tests/mocks/BuildFromNewRecord.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	class MonsterStrikeTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			ctx = mock.to_game_context();
			mock.map.init_tiles();
			for (int col = 2; col <= STRIKER_TILE.x; ++col)
			{
				mock.map.set_tile(Vector2D{ col, 5 }, TileType::FLOOR);
			}

			mock.player = std::make_unique<Player>(PLAYER_TILE);
			player().healthPool = std::make_unique<HealthPool>(STARTING_HP);
			player().armorClass = std::make_unique<ArmorClass>(10);
			player().experienceReward = std::make_unique<ExperienceReward>(0);
			player().set_creature_class(CreatureClass::FIGHTER);
			player().set_creature_level(1);
			player().set_constitution(10);
			mock.map.compute_fov(ctx);
		}

		Player& player() { return *mock.player; }

		// A goblin with bare hands and this poison, beside the player at the
		// closed end of the corridor. Its blow is 1d4 from THAC0 20.
		Creature& add_striker(const std::optional<MonsterPoison>& poison)
		{
			MonsterParams params = mock.monsterRegistry.get_params("goblin");
			params.equipment.clear();
			params.damage = DamageInfo{ "1d4", DamageType::PHYSICAL };
			params.poison = poison;
			mock.creatures.push_back(build_from_new_record(params, ctx));
			Creature& striker = *mock.creatures.back();
			striker.position = STRIKER_TILE;
			striker.set_strength(10);
			return striker;
		}

		// Queues rolls in the order the game asks for them.
		void script(std::initializer_list<int> rolls)
		{
			for (const int roll : rolls)
			{
				mock.dice.set_next_roll(roll);
			}
		}

		// The d20 a 1st-level fighter of Constitution 10 needs against poison
		// with no bonus.
		int bare_save_target()
		{
			return SavingThrows::target(
				CreatureClass::FIGHTER,
				1,
				SavingThrow::PARALYZATION_POISON_DEATH);
		}

		// Runs that many rounds of the poison working, and returns the hit
		// points it took.
		int tick_through(int rounds)
		{
			const int before = player().get_hp();
			for (int round = 0; round < rounds; ++round)
			{
				player().tick_poison(ctx.gameState->get_time(), ctx);
			}
			return before - player().get_hp();
		}

		std::string last_message()
		{
			std::string joined;
			const size_t count = mock.messages.get_stored_message_count();
			for (
				const auto& part :
				mock.messages.get_attack_message_at(count - 1))
			{
				joined += part.text;
			}
			return joined;
		}

		static constexpr Vector2D PLAYER_TILE{ 6, 5 };
		static constexpr Vector2D STRIKER_TILE{ 7, 5 };
		static constexpr int STARTING_HP = 100;
		static constexpr int SURE_HIT = 20;
		static constexpr int SURE_MISS = 1;
		static constexpr int LEAST_DAMAGE = 1;

		// Numbers no shipped record holds.
		static constexpr MonsterPoison MADE_UP{ -2, false, 3, 7, std::nullopt };

		MockGameContext mock{};
		GameContext ctx{};
	};

	TEST_F(MonsterStrikeTest, AnOrdinaryMonsterInjectsThePoisonOfItsRecord)
	{
		Creature& goblin = add_striker(MADE_UP);
		script({ SURE_HIT, LEAST_DAMAGE, 1 });

		goblin.ai->update(goblin, ctx);

		ASSERT_EQ(player().get_pending_poisons().size(), 1u);
		EXPECT_EQ(tick_through(2), 0) << "the onset was not waited out";
		EXPECT_EQ(tick_through(1), 7);
	}

	// The record's -2 decides these two: the bare target plus 2 saves, and one
	// less does not.
	TEST_F(MonsterStrikeTest, TheRecordsBonusIsAddedToTheSave)
	{
		Creature& goblin = add_striker(MADE_UP);

		script({ SURE_HIT, LEAST_DAMAGE, bare_save_target() + 2 });
		MonsterStrike::strike(goblin, player(), ctx);
		EXPECT_TRUE(player().get_pending_poisons().empty())
			<< "a save made at -2 was refused";

		script({ SURE_HIT, LEAST_DAMAGE, bare_save_target() + 1 });
		MonsterStrike::strike(goblin, player(), ctx);
		EXPECT_EQ(player().get_pending_poisons().size(), 1u)
			<< "the penalty was left out";
	}

	// The editor's change reaches a monster already standing there.
	TEST_F(MonsterStrikeTest, APoisonChangedInPlayIsTheOneInjected)
	{
		Creature& goblin = add_striker(MADE_UP);
		MonsterParams edited =
			mock.monsterRegistry.get_params(*goblin.get_monster_key());
		edited.poison = MonsterPoison{ 0, false, 1, 11, std::nullopt };
		mock.monsterRegistry.set_params(*goblin.get_monster_key(), edited);
		script({ SURE_HIT, LEAST_DAMAGE, 1 });

		MonsterStrike::strike(goblin, player(), ctx);

		EXPECT_EQ(tick_through(1), 11);
	}

	// The 13 is still queued afterwards, so no save was rolled for a poison
	// that is not there.
	TEST_F(MonsterStrikeTest, ABlowWithoutPoisonRollsNoSave)
	{
		Creature& goblin = add_striker(std::nullopt);
		script({ SURE_HIT, LEAST_DAMAGE, 13 });

		MonsterStrike::strike(goblin, player(), ctx);

		EXPECT_EQ(STARTING_HP - player().get_hp(), LEAST_DAMAGE);
		EXPECT_TRUE(player().get_pending_poisons().empty());
		EXPECT_EQ(mock.dice.roll(1, 20), 13) << "a save was rolled";
	}

	TEST_F(MonsterStrikeTest, ABlowThatMissesInjectsNothing)
	{
		Creature& goblin = add_striker(MADE_UP);
		script({ SURE_MISS, 1, 1 });

		MonsterStrike::strike(goblin, player(), ctx);

		EXPECT_EQ(player().get_hp(), STARTING_HP);
		EXPECT_TRUE(player().get_pending_poisons().empty())
			<< "poison from a blow that never landed";
	}

	// A frightened monster with no way out strikes back, and its poison with
	// it.
	TEST_F(MonsterStrikeTest, ACorneredMonstersBlowCarriesItsPoison)
	{
		Creature& goblin = add_striker(MADE_UP);
		goblin.add_state(ActorState::IS_FLEEING);
		script({ SURE_HIT, LEAST_DAMAGE, 1 });

		goblin.ai->update(goblin, ctx);

		ASSERT_EQ(STARTING_HP - player().get_hp(), LEAST_DAMAGE)
			<< "it did not strike back";
		EXPECT_EQ(player().get_pending_poisons().size(), 1u);
	}

	// Confusion chooses the target; it takes nothing from the bite. The two
	// directions send it one square west, into the player.
	TEST_F(MonsterStrikeTest, AConfusedMonstersBlowCarriesItsPoison)
	{
		Creature& goblin = add_striker(MADE_UP);
		goblin.apply_confusion(5, ctx.gameState->get_time());
		script({ -1, 0, SURE_HIT, LEAST_DAMAGE, 1 });

		goblin.ai->update(goblin, ctx);

		ASSERT_EQ(STARTING_HP - player().get_hp(), LEAST_DAMAGE)
			<< "it did not strike the player";
		EXPECT_EQ(player().get_pending_poisons().size(), 1u);
	}

	// Another monster stands in the way and the blow kills it. It dies once,
	// leaves one corpse, and rolls no save: the 13 is still queued.
	TEST_F(MonsterStrikeTest, AVictimTheBlowKilledTakesNoPoison)
	{
		Creature& victim = add_striker(std::nullopt);
		victim.position = PLAYER_TILE;
		victim.set_hp(LEAST_DAMAGE);
		Creature& goblin =
			add_striker(MonsterPoison{ 0, true, 0, 0, std::nullopt });
		script({ SURE_HIT, LEAST_DAMAGE, 13 });

		MonsterStrike::strike(goblin, victim, ctx);

		ASSERT_TRUE(victim.is_dead());
		EXPECT_EQ(ctx.floorInventory->items.size(), 1u) << "it died twice";
		EXPECT_EQ(mock.dice.roll(1, 20), 13) << "a corpse rolled a save";
	}

	// The words tell a weak poison, a venom and a deadly one apart, and name
	// the monster that struck.
	TEST_F(MonsterStrikeTest, TheLogSaysWhatThePoisonDid)
	{
		struct Wording
		{
			MonsterPoison poison{};
			const char* resisted{ "" };
			const char* taken{ "" };
		};

		const Wording wordings[] = {
			{
				{ 0, false, 1, 0, PoisonPenalty{ 1, { 1, 4, 1 } } },
				"The goblin injects a weak poison, and it does not take hold.",
				"The goblin injects a weak poison that will take hold!",
			},
			{
				{ 0, false, 1, 5, std::nullopt },
				"The goblin injects venom, and it does not take hold.",
				"The goblin injects a venom that will take hold!",
			},
			{
				{ 0, true, 0, 0, std::nullopt },
				"The goblin injects venom, and it does not take hold.",
				"The goblin injects a deadly venom!",
			},
		};
		for (const Wording& wording : wordings)
		{
			Creature& goblin = add_striker(wording.poison);

			script({ SURE_HIT, LEAST_DAMAGE, 20 });
			MonsterStrike::strike(goblin, player(), ctx);
			EXPECT_EQ(last_message(), wording.resisted);

			// The last number is the penalty's 1d4, spent by no other poison.
			script({ SURE_HIT, LEAST_DAMAGE, 1, 2 });
			MonsterStrike::strike(goblin, player(), ctx);
			EXPECT_EQ(last_message(), wording.taken);
			mock.dice.clear_fixed_rolls();
		}
	}

	// One poison takes 6 hit points and leaves 3 off armour class and attack
	// rolls, all in the round its onset ends.
	TEST_F(MonsterStrikeTest, OnePoisonTakesHitPointsAndLeavesItsPenalty)
	{
		Creature& goblin = add_striker(
			MonsterPoison{ 0, false, 2, 6, PoisonPenalty{ 3, { 0, 0, 4 } } });
		script({ SURE_HIT, LEAST_DAMAGE, 1 });
		MonsterStrike::strike(goblin, player(), ctx);

		EXPECT_EQ(tick_through(1), 0) << "the onset was not waited out";
		EXPECT_EQ(ctx.buffSystem->calculate_ac_bonus(player()), 0);

		EXPECT_EQ(tick_through(1), 6);
		EXPECT_EQ(ctx.buffSystem->calculate_ac_bonus(player()), 3);
		EXPECT_EQ(ctx.buffSystem->calculate_hit_modifier(player()), -3);
	}

	// The record's 1d3+6 rounds, from real dice: a scripted roll cannot show
	// how many sides were asked for. Missing one of the three faces in 400
	// doses has odds of 1 in 10^70.
	TEST_F(MonsterStrikeTest, APenaltyLastsTheRoundsItsRecordRolls)
	{
		Creature& goblin = add_striker(
			MonsterPoison{ -19, false, 1, 0, PoisonPenalty{ 1, { 1, 3, 6 } } });
		mock.dice.set_test_mode(false);

		for (int blow = 0; blow < 2000; ++blow)
		{
			player().set_hp(STARTING_HP);
			MonsterStrike::strike(goblin, player(), ctx);
		}
		ASSERT_GE(player().get_pending_poisons().size(), 400u);

		const auto [shortest, longest] = std::ranges::minmax(
			player().get_pending_poisons(),
			{},
			&PendingPoison::effectRounds);
		EXPECT_EQ(shortest.effectRounds, 7);
		EXPECT_EQ(longest.effectRounds, 9);
	}

	// end of file: MonsterStrikeTest.cpp

} // namespace CppRL
