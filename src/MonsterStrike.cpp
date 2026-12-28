#include <cassert>
#include <optional>
#include <string_view>

#include "AttackKind.h"
#include "AttackResult.h"
#include "Attacker.h"
#include "BuffType.h"
#include "Colors.h"
#include "ConstitutionAttributes.h"
#include "Creature.h"
#include "DamageInfo.h"
#include "DamageSource.h"
#include "DataManager.h"
#include "DiceExpr.h"
#include "GameContext.h"
#include "MessageSystem.h"
#include "MonsterPoison.h"
#include "MonsterRegistry.h"
#include "MonsterStrike.h"
#include "RandomDice.h"
#include "SavingThrow.h"
#include "Wording.h"

namespace CppRL
{

	namespace
	{

		// What the log says of a poison, after the name of its owner.
		struct PoisonWording
		{
			// When the victim makes its save.
			std::string_view resisted{};
			// When it fails.
			std::string_view taken{};
		};

		// The wording of a poison. One that leaves only a penalty is weak.
		//
		// Example:
		//   wording_for(giantSpiders).taken;   // -> the deadly venom's
		PoisonWording wording_for(const MonsterPoison& poison)
		{
			if (poison.isDeadly)
			{
				return PoisonWording{
					" injects venom, and it does not take hold.",
					" injects a deadly venom!",
				};
			}
			if (poison.hitPointsLost == 0)
			{
				return PoisonWording{
					" injects a weak poison, and it does not take hold.",
					" injects a weak poison that will take hold!",
				};
			}
			return PoisonWording{
				" injects venom, and it does not take hold.",
				" injects a venom that will take hold!",
			};
		}

		// One dose of a poison that is not deadly, waiting out its onset. The
		// rounds of a penalty are rolled here.
		//
		// Example, the hairy spider's with a die forced to 2:
		//   dose_of(hairySpider, hairySpiders, &dice);
		//   // -> one round on, no damage, -1 for 3 rounds
		PendingPoison dose_of(
			const Creature& biter,
			const MonsterPoison& poison,
			RandomDice* dice)
		{
			PendingPoison dose{
				.roundsUntilOnset = poison.onsetRounds,
				.damage = poison.hitPointsLost,
				.biter = Wording::creature_name(biter, NamePlace::FIRST_SIGHT),
			};
			if (poison.penalty.has_value())
			{
				dose.effect = BuffType::HAIRY_SPIDER_VENOM;
				dose.effectValue = -poison.penalty->amount;
				dose.effectRounds = roll_dice(dice, poison.penalty->rounds);
			}
			return dose;
		}

		// Injects the poison: the victim saves with the record's bonus and its
		// own Constitution's, the log says how it went, and a failed save lets
		// the poison in.
		void inject(
			const Creature& owner,
			Creature& target,
			const MonsterPoison& poison,
			GameContext& ctx)
		{
			assert(
				ctx.dataManager &&
				"MonsterStrike::strike: called without a dataManager");
			assert(
				ctx.messageSystem &&
				"MonsterStrike::strike: called without a messageSystem");
			assert(ctx.dice && "MonsterStrike::strike: called without dice");

			const int constitutionAdjustment =
				ctx.dataManager->constitution_for(target.get_constitution())
					.PoisonSave;
			const bool isResisted = SavingThrows::is_made(
				target,
				SavingThrow::PARALYZATION_POISON_DEATH,
				poison.saveBonus + constitutionAdjustment,
				ctx);

			const PoisonWording wording = wording_for(poison);
			Wording::append_creature(
				*ctx.messageSystem,
				owner,
				NamePlace::SENTENCE_START);
			ctx.messageSystem->message(
				isResisted ? ColorPairId::WHITE_BLACK : ColorPairId::WHITE_RED,
				isResisted ? wording.resisted : wording.taken,
				MessageCompletion::FINISHED);

			if (isResisted)
			{
				return;
			}
			if (poison.isDeadly)
			{
				target.take_damage_and_check_death(
					target.get_hp(),
					ctx,
					DamageType::POISON,
					owner.as_damage_source(VENOM));
				return;
			}
			target.take_poison(dose_of(owner, poison, ctx.dice));
		}

	} // namespace

	void MonsterStrike::strike(
		Creature& owner,
		Creature& target,
		GameContext& ctx)
	{
		assert(
			ctx.monsterRegistry &&
			"MonsterStrike::strike: called without a monsterRegistry");
		assert(
			owner.attacker && "MonsterStrike::strike: owner has no attacker");
		assert(
			owner.get_monster_key().has_value() &&
			"MonsterStrike::strike: owner was built from no record");

		const AttackResult result =
			owner.attacker->attack(target, AttackKind::MELEE, ctx);

		// Poison needs a wound to enter by, so a miss injects nothing. A corpse
		// must not be killed again.
		if (result != AttackResult::LANDED || target.is_dead())
		{
			return;
		}

		const std::optional<MonsterPoison>& poison =
			ctx.monsterRegistry->get_params(*owner.get_monster_key()).poison;
		if (poison.has_value())
		{
			inject(owner, target, *poison, ctx);
		}
	}

	// end of file: MonsterStrike.cpp

} // namespace CppRL
