#include "MonsterPoison.h"

namespace CppRL
{

	bool is_valid_monster_poison(const MonsterPoison& poison) noexcept
	{
		if (poison.saveBonus < MONSTER_POISON_SAVE_BONUS_MINIMUM ||
			poison.saveBonus > MONSTER_POISON_SAVE_BONUS_MAXIMUM)
		{
			return false;
		}
		const bool hasPenalty = poison.penalty.has_value();
		if (poison.isDeadly)
		{
			return poison.onsetRounds == 0 && poison.hitPointsLost == 0 &&
				!hasPenalty;
		}
		if (hasPenalty &&
			(poison.penalty->amount < 1 ||
				poison.penalty->amount > MONSTER_POISON_PENALTY_MAXIMUM ||
				poison.penalty->rounds.min_total() < 1))
		{
			return false;
		}
		// Without a penalty, hit points are the only harm it can do.
		const int leastHitPoints = hasPenalty ? 0 : 1;
		return poison.onsetRounds >= MONSTER_POISON_ONSET_MINIMUM &&
			poison.onsetRounds <= MONSTER_POISON_ONSET_MAXIMUM &&
			poison.hitPointsLost >= leastHitPoints &&
			poison.hitPointsLost <= MONSTER_POISON_HIT_POINTS_MAXIMUM;
	}

	// end of file: MonsterPoison.cpp

} // namespace CppRL
