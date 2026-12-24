// file: PoisonOnsetTest.cpp
// Poison that takes hold later, and the game's giant spider, which carries it.
//
// What it is for. A poison may wait out an onset, so the bite is long over when
// it lands. A creature carries every dose it has taken, each with what it will
// cost and the rounds left before it arrives.
//
// The game's giant spider hunts, with a 1d6 bite and THAC0 19. Its
// victim saves at +1: a failure costs 15 points, 15 minutes after the bite, and
// a success costs nothing. A round is a minute and a game turn is a round, so
// the fifteen points land fifteen rounds later.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=PoisonOnsetTest.*

#include <gtest/gtest.h>

#include <initializer_list>
#include <memory>

#include <nlohmann/json.hpp>

#include "src/Actor.h"
#include "src/AiSpider.h"
#include "src/ArmorClass.h"
#include "src/BuffSystem.h"
#include "src/BuffType.h"
#include "src/Colors.h"
#include "src/ConstitutionAttributes.h"
#include "src/Creature.h"
#include "src/DamageInfo.h"
#include "src/DataManager.h"
#include "src/ExperienceReward.h"
#include "src/Game.h"
#include "src/HealthPool.h"
#include "src/Map.h"
#include "src/MonsterAttacker.h"
#include "src/MonsterRegistry.h"
#include "src/Paths.h"
#include "src/Player.h"
#include "src/SavingThrow.h"
#include "src/TileRef.h"
#include "src/TileType.h"
#include "tests/mocks/TestDice.h"

namespace CppRL
{

	class PoisonOnsetTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			game.dataManager.load_all_data(game.messageSystem);
			game.monsterRegistry.load(Paths::MONSTERS);

			player->experienceReward = std::make_unique<ExperienceReward>(0);
			player->healthPool = std::make_unique<HealthPool>(STARTING_HP);
			player->armorClass = std::make_unique<ArmorClass>(10);
			player->set_dr(0);
			player->set_strength(10);
			player->set_dexterity(10);
			player->set_constitution(10);

			ctx = game.context();
			ctx.playerOwner = &player;
			ctx.map = &map;
			game.dice.set_test_mode(true);

			// An open corridor, so the spider beside the player is in view.
			map.init_tiles();
			for (int col = 1; col < 19; ++col)
			{
				map.set_tile(Vector2D{ col, 5 }, TileType::FLOOR);
			}
			map.compute_fov(ctx);

			// A 1d6 bite from THAC0 20, which needs a 10 against armour class
			// 10.
			spider.experienceReward = std::make_unique<ExperienceReward>(0);
			spider.healthPool = std::make_unique<HealthPool>(10);
			spider.armorClass = std::make_unique<ArmorClass>(5);
			spider.attacker = std::make_unique<MonsterAttacker>(
				spider,
				DamageInfo{ "1d6", DamageType::PHYSICAL });
			spider.set_dr(0);
			spider.set_thaco(20);
			spider.set_strength(8);
			spider.set_dexterity(10);
			spider.set_natural_attack("fangs");
			spider.set_monster_key("spider_giant");
			spider.ai = std::make_unique<AiSpider>();
		}

		void TearDown() override
		{
			game.dice.set_test_mode(false);
			game.dice.clear_fixed_rolls();
		}

		// Queues rolls in the order the game asks for them.
		void script(std::initializer_list<int> rolls)
		{
			for (const int roll : rolls)
			{
				game.dice.set_next_roll(roll);
			}
		}

		// Runs that many rounds of the poison working, and returns the hit
		// points it took.
		int tick_through(Creature& victim, int rounds)
		{
			const int before = victim.get_hp();
			for (int round = 0; round < rounds; ++round)
			{
				victim.tick_poison(ctx.gameState->get_time(), ctx);
			}
			return before - victim.get_hp();
		}

		// The roll this player needs against poison, with its Constitution
		// adjustment.
		int venom_save_target()
		{
			const int constitutionBonus =
				game.dataManager.constitution_for(player->get_constitution())
					.PoisonSave;
			const int baseTarget = SavingThrows::target(
				player->get_creature_class(),
				player->get_creature_level(),
				SavingThrow::PARALYZATION_POISON_DEATH);
			return baseTarget - constitutionBonus;
		}

		static constexpr int STARTING_HP = 100;
		static constexpr int BITE_DIE = 6;
		static constexpr int TYPE_A_ONSET_ROUNDS = 15;
		static constexpr int TYPE_A_DAMAGE = 15;

		Game game{ TEST_DICE_SEED };
		GameContext ctx;
		Map map{ 20, 20 };
		std::unique_ptr<Player> player{ std::make_unique<Player>(
			Vector2D{ 4, 5 }) };
		Creature spider{
			Vector2D{ 5, 5 },
			ActorData{ TileRef{}, "giant spider", ColorPairId::WHITE_BLACK },
		};
	};

	// A dose waits its rounds out, and lands on the last of them.
	TEST_F(PoisonOnsetTest, ADoseLandsWhenItsRoundsRunOut)
	{
		player->take_poison(
			PendingPoison{
				.roundsUntilOnset = TYPE_A_ONSET_ROUNDS,
				.damage = TYPE_A_DAMAGE,
			});

		EXPECT_EQ(tick_through(*player, TYPE_A_ONSET_ROUNDS - 1), 0)
			<< "the poison landed early";
		EXPECT_EQ(tick_through(*player, 1), TYPE_A_DAMAGE);
		EXPECT_TRUE(player->get_pending_poisons().empty())
			<< "the dose is still working after it landed";
	}

	// It lands once, not every round after.
	TEST_F(PoisonOnsetTest, ADoseLandsOnlyOnce)
	{
		player->take_poison(
			PendingPoison{ .roundsUntilOnset = 1, .damage = TYPE_A_DAMAGE });

		EXPECT_EQ(tick_through(*player, 20), TYPE_A_DAMAGE);
	}

	// Each dose keeps its own count, whichever was taken first.
	TEST_F(PoisonOnsetTest, EachDoseLandsOnItsOwnRound)
	{
		player->take_poison(
			PendingPoison{ .roundsUntilOnset = 10, .damage = 5 });
		player->take_poison(
			PendingPoison{ .roundsUntilOnset = 2, .damage = 7 });

		EXPECT_EQ(tick_through(*player, 1), 0);
		EXPECT_EQ(tick_through(*player, 1), 7) << "the quicker dose";
		EXPECT_EQ(tick_through(*player, 7), 0);
		EXPECT_EQ(tick_through(*player, 1), 5) << "the slower dose";
		EXPECT_EQ(tick_through(*player, 20), 0);
	}

	TEST_F(PoisonOnsetTest, DosesDueInOneRoundAllLandInIt)
	{
		player->take_poison(
			PendingPoison{ .roundsUntilOnset = 3, .damage = 5 });
		player->take_poison(
			PendingPoison{ .roundsUntilOnset = 3, .damage = 7 });

		EXPECT_EQ(tick_through(*player, 2), 0);
		EXPECT_EQ(tick_through(*player, 1), 5 + 7);
	}

	// Bitten every ten rounds: the bites of rounds 0 to 40 have run their
	// fifteen rounds by round 60, and that of round 50 has not.
	TEST_F(PoisonOnsetTest, StayingWithASpiderDelaysNoVenom)
	{
		int lost = 0;
		for (int bite = 0; bite < 6; ++bite)
		{
			player->take_poison(
				PendingPoison{
					.roundsUntilOnset = TYPE_A_ONSET_ROUNDS,
					.damage = TYPE_A_DAMAGE,
				});
			lost += tick_through(*player, 10);
		}

		EXPECT_EQ(lost, 5 * TYPE_A_DAMAGE);
	}

	// A small spider's venom and a giant one's, in both orders.
	TEST_F(PoisonOnsetTest, AWeakVenomCuresNoStrongOne)
	{
		const PendingPoison weak{
			.roundsUntilOnset = 1,
			.damage = 0,
			.effect = BuffType::HAIRY_SPIDER_VENOM,
			.effectValue = -1,
			.effectRounds = 3,
		};
		const PendingPoison strong{
			.roundsUntilOnset = TYPE_A_ONSET_ROUNDS,
			.damage = TYPE_A_DAMAGE,
		};

		player->take_poison(strong);
		player->take_poison(weak);
		tick_through(*player, 1);
		EXPECT_TRUE(
			ctx.buffSystem->has_buff(*player, BuffType::HAIRY_SPIDER_VENOM));
		EXPECT_EQ(
			tick_through(*player, TYPE_A_ONSET_ROUNDS - 1),
			TYPE_A_DAMAGE);

		ctx.buffSystem->remove_buff(*player, BuffType::HAIRY_SPIDER_VENOM);
		player->take_poison(weak);
		player->take_poison(strong);
		tick_through(*player, 1);
		EXPECT_TRUE(
			ctx.buffSystem->has_buff(*player, BuffType::HAIRY_SPIDER_VENOM));
	}

	// Two bites of the weak venom cost one point off, and the condition does
	// not deepen.
	TEST_F(PoisonOnsetTest, ASecondWeakDoseDeepensNothing)
	{
		for (int bite = 0; bite < 2; ++bite)
		{
			player->take_poison(
				PendingPoison{
					.roundsUntilOnset = 1,
					.damage = 0,
					.effect = BuffType::HAIRY_SPIDER_VENOM,
					.effectValue = -1,
					.effectRounds = 3,
				});
		}

		tick_through(*player, 1);

		EXPECT_EQ(
			ctx.buffSystem->get_buff_value(
				*player,
				BuffType::HAIRY_SPIDER_VENOM),
			-1);
	}

	// Two penalties of different sizes at once: the worse is the one felt,
	// whichever came first.
	TEST_F(PoisonOnsetTest, TheWorseOfTwoPenaltiesIsTheOneFelt)
	{
		const auto feel = [this](int penalty)
		{
			player->take_poison(
				PendingPoison{
					.roundsUntilOnset = 1,
					.damage = 0,
					.effect = BuffType::HAIRY_SPIDER_VENOM,
					.effectValue = -penalty,
					.effectRounds = 3,
				});
			tick_through(*player, 1);
			return ctx.buffSystem->calculate_hit_modifier(*player);
		};

		EXPECT_EQ(feel(1), -1);
		EXPECT_EQ(feel(3), -3);
		EXPECT_EQ(feel(1), -3);
		EXPECT_EQ(ctx.buffSystem->calculate_ac_bonus(*player), 3);
	}

	// The dose that kills is the last one felt.
	TEST_F(PoisonOnsetTest, NothingMoreLandsOnceADoseHasKilled)
	{
		player->set_hp(4);
		player->take_poison(
			PendingPoison{ .roundsUntilOnset = 1, .damage = 5 });
		player->take_poison(
			PendingPoison{
				.roundsUntilOnset = 1,
				.damage = 5,
				.effect = BuffType::HAIRY_SPIDER_VENOM,
				.effectValue = -1,
				.effectRounds = 3,
			});

		tick_through(*player, 1);

		ASSERT_TRUE(player->is_dead());
		EXPECT_FALSE(
			ctx.buffSystem->has_buff(*player, BuffType::HAIRY_SPIDER_VENOM));
	}

	TEST_F(PoisonOnsetTest, EveryDoseSurvivesASaveAndALoad)
	{
		player->take_poison(
			PendingPoison{ .roundsUntilOnset = 4, .damage = 5 });
		player->take_poison(
			PendingPoison{ .roundsUntilOnset = 9, .damage = 7 });

		nlohmann::json saved;
		player->save(saved);
		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->healthPool = std::make_unique<HealthPool>(STARTING_HP);
		// Poison already in the creature the save is read into.
		loaded->take_poison(
			PendingPoison{ .roundsUntilOnset = 1, .damage = 1 });
		loaded->load(saved);

		ASSERT_EQ(loaded->get_pending_poisons().size(), 2u);
		EXPECT_EQ(loaded->get_pending_poisons().at(0).roundsUntilOnset, 4);
		EXPECT_EQ(loaded->get_pending_poisons().at(0).damage, 5);
		EXPECT_EQ(loaded->get_pending_poisons().at(1).roundsUntilOnset, 9);
		EXPECT_EQ(loaded->get_pending_poisons().at(1).damage, 7);
	}

	// A poison that kills does what any other damage does.
	TEST_F(PoisonOnsetTest, ADoseCanKill)
	{
		player->set_hp(4);
		player->take_poison(
			PendingPoison{ .roundsUntilOnset = 1, .damage = TYPE_A_DAMAGE });

		tick_through(*player, 1);

		EXPECT_TRUE(player->is_dead());
	}

	// A dose survives a saved game: what is owed is owed.
	TEST_F(PoisonOnsetTest, ADoseSurvivesASaveAndALoad)
	{
		player->take_poison(
			PendingPoison{ .roundsUntilOnset = 9, .damage = TYPE_A_DAMAGE });

		nlohmann::json saved;
		player->save(saved);
		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->healthPool = std::make_unique<HealthPool>(STARTING_HP);
		loaded->load(saved);

		ASSERT_EQ(loaded->get_pending_poisons().size(), 1u)
			<< "the poison was forgotten in the save";
		EXPECT_EQ(loaded->get_pending_poisons().front().roundsUntilOnset, 9);
		EXPECT_EQ(loaded->get_pending_poisons().front().damage, TYPE_A_DAMAGE);
	}

	// A dose that debilitates rather than wounds is all condition and no
	// damage, so a save that keeps only the damage keeps nothing: it comes back
	// as a dose that does nothing.
	TEST_F(PoisonOnsetTest, ADoseCarriesItsConditionThroughASaveAndALoad)
	{
		player->take_poison(
			PendingPoison{
				.roundsUntilOnset = 1,
				.damage = 0,
				.effect = BuffType::HAIRY_SPIDER_VENOM,
				.effectValue = -1,
				.effectRounds = 3,
			});

		nlohmann::json saved;
		player->save(saved);
		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->healthPool = std::make_unique<HealthPool>(STARTING_HP);
		loaded->load(saved);

		ASSERT_EQ(loaded->get_pending_poisons().size(), 1u)
			<< "the poison was forgotten in the save";
		EXPECT_EQ(
			loaded->get_pending_poisons().front().effect,
			BuffType::HAIRY_SPIDER_VENOM);
		EXPECT_EQ(loaded->get_pending_poisons().front().effectValue, -1);
		EXPECT_EQ(loaded->get_pending_poisons().front().effectRounds, 3);
	}

	// A creature carrying nothing ticks nothing.
	TEST_F(PoisonOnsetTest, WithoutADoseNothingHappens)
	{
		EXPECT_EQ(tick_through(*player, 30), 0);
		EXPECT_TRUE(player->get_pending_poisons().empty());
	}

	// The dead are not poisoned further: the dose stays where it is, and
	// nothing lands.
	TEST_F(PoisonOnsetTest, ADeadCreatureIsLeftAlone)
	{
		Creature victim{
			Vector2D{ 7, 5 },
			ActorData{ TileRef{}, "victim", ColorPairId::WHITE_BLACK },
		};
		victim.healthPool = std::make_unique<HealthPool>(10);
		victim.take_poison(
			PendingPoison{ .roundsUntilOnset = 1, .damage = TYPE_A_DAMAGE });
		victim.set_hp(0);

		tick_through(victim, 20);

		ASSERT_EQ(victim.get_pending_poisons().size(), 1u)
			<< "a dead creature took its dose";
		EXPECT_EQ(victim.get_pending_poisons().front().roundsUntilOnset, 1)
			<< "the dose counted down in a dead creature";
	}

	// The bite: a failed save costs nothing at the time, and fifteen points
	// fifteen rounds on.
	TEST_F(
		PoisonOnsetTest,
		AFailedSaveAgainstAGiantSpiderPaysFifteenRoundsLater)
	{
		script({ 20, BITE_DIE, 1 });

		spider.ai->update(spider, ctx);

		EXPECT_EQ(STARTING_HP - player->get_hp(), BITE_DIE)
			<< "the venom landed with the bite";
		ASSERT_EQ(player->get_pending_poisons().size(), 1u)
			<< "no poison was left working";
		EXPECT_EQ(tick_through(*player, TYPE_A_ONSET_ROUNDS - 1), 0)
			<< "the fifteen minutes were not waited out";
		EXPECT_EQ(tick_through(*player, 1), TYPE_A_DAMAGE);
	}

	// Neither the damage nor a dose waiting to do it.
	TEST_F(PoisonOnsetTest, AMadeSaveAgainstAGiantSpiderLeavesNoPoison)
	{
		script({ 20, BITE_DIE, 20 });

		spider.ai->update(spider, ctx);

		EXPECT_TRUE(player->get_pending_poisons().empty())
			<< "a made save still poisoned";
		EXPECT_EQ(tick_through(*player, 30), 0);
	}

	// The case the bonus decides: a roll one short of the bare target still
	// makes it.
	TEST_F(PoisonOnsetTest, TheHugeSpidersVictimSavesAtPlusOne)
	{
		const int needed = venom_save_target();
		script({ 20, BITE_DIE, needed - 1 });

		spider.ai->update(spider, ctx);

		EXPECT_TRUE(player->get_pending_poisons().empty())
			<< "the spider's own +1 was left out";
	}

	// Two short of it fails, so the +1 is one point and not a licence.
	TEST_F(PoisonOnsetTest, TwoShortOfTheTargetStillFails)
	{
		const int needed = venom_save_target();
		script({ 20, BITE_DIE, needed - 2 });

		spider.ai->update(spider, ctx);

		EXPECT_EQ(player->get_pending_poisons().size(), 1u)
			<< "a roll two under the target saved";
	}

} // namespace CppRL
