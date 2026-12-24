#pragma once

#include <optional>

#include "DiceExpr.h"

namespace CppRL
{

	// file: MonsterPoison.h
	//
	// The poison a monster's blow carries, as its record holds it: the bonus
	// its victims save with, whether it kills, the rounds before it works, the
	// hit points it takes and the penalty it leaves. MonsterStrike.h injects
	// it.
	//
	// Usage, the poisons of the three spiders:
	//
	//   const MonsterPoison huge{ 1, false, 15, 15, std::nullopt };
	//   // a save at +1, or 15 hit points fifteen rounds later
	//   const MonsterPoison giant{ 0, true, 0, 0, std::nullopt };
	//   // a save as rolled, or death at once
	//   const MonsterPoison hairy{
	//       2, false, 1, 0, PoisonPenalty{ 1, { 1, 4, 1 } }
	//   };
	//   // a save at +2, or a point off armour class and attack rolls for
	//   // 1d4+1 rounds
	//   is_valid_monster_poison(huge);   // -> true

	// A 20 less 19 counts as 1, so a larger penalty changes nothing.
	inline constexpr int MONSTER_POISON_SAVE_BONUS_MINIMUM = -19;
	// A 1 and 19 more counts as 20, so a larger bonus changes nothing.
	inline constexpr int MONSTER_POISON_SAVE_BONUS_MAXIMUM = 19;

	// A dose is felt at the end of a round, so the soonest is one round on.
	inline constexpr int MONSTER_POISON_ONSET_MINIMUM = 1;
	// Three hours, at a minute a round.
	inline constexpr int MONSTER_POISON_ONSET_MAXIMUM = 180;

	// The most a poison takes short of death.
	inline constexpr int MONSTER_POISON_HIT_POINTS_MAXIMUM = 30;

	// Armour class runs from 10 to -10, so 20 takes all of it.
	inline constexpr int MONSTER_POISON_PENALTY_MAXIMUM = 20;

	// What a poison leaves a victim worse at. The hairy spider's -3 on
	// Dexterity checks is left out: the game has no check apart from the score.
	struct PoisonPenalty
	{
		// Taken off armour class and off attack rolls.
		int amount{ 0 };
		// How long it lasts, rolled for each dose.
		DiceExpr rounds{};
	};

	// A monster's poison: death, or hit points, a penalty or both.
	struct MonsterPoison
	{
		// Added to the victim's saving throw; a penalty is negative.
		int saveBonus{ 0 };
		// Whether a failed save is death, at once.
		bool isDeadly{ false };
		// The rounds from the blow until it works; 0 for a deadly one.
		int onsetRounds{ 0 };
		// 0 when death or the penalty is all it does.
		int hitPointsLost{ 0 };
		// None when it leaves nothing behind.
		std::optional<PoisonPenalty> penalty{};
	};

	// Whether a poison is one the game can inject: every number in its range,
	// some harm done, and nothing beside death on a deadly one.
	//
	// Example:
	//   is_valid_monster_poison({ 1, false, 15, 15, std::nullopt });
	//   // -> true
	//   is_valid_monster_poison({ 1, false, 15, 0, std::nullopt });
	//   // -> false, it does nothing
	//   is_valid_monster_poison({ 0, true, 4, 0, std::nullopt });
	//   // -> false, a deadly poison works at once
	[[nodiscard]] bool is_valid_monster_poison(
		const MonsterPoison& poison) noexcept;

	// end of file: MonsterPoison.h

} // namespace CppRL
