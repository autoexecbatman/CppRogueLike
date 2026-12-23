#pragma once

#include <nlohmann/json_fwd.hpp>

#include "Ai.h"
#include "AiMonster.h"
#include "GameContext.h"

namespace CppRL
{

	// Forward declarations
	struct Vector2D;

	// A monster that shoots and keeps its distance. Its turn is AiMonster's:
	// it flees, searches and casts as any monster does, and only its attack
	// differs.
	class AiMonsterRanged : public AiMonster
	{
	protected:
		int maxRangeDistance{ 5 }; // Maximum range for ranged attacks
		int optimalDistance{ 3 }; // Preferred distance for ranged attackers

		void move_or_attack(
			Creature& owner,
			Creature& target,
			GameContext& ctx) override;
		bool try_ranged_attack(
			Creature& owner,
			Creature& target,
			GameContext& ctx);

	public:
		// The name its save carries, so a load builds a ranged Ai and not a
		// melee one.
		[[nodiscard]] AiType get_ai_type() const noexcept override
		{
			return AiType::RANGED_MONSTER;
		}

		void load(const nlohmann::json& source) override;
		void save(nlohmann::json& output) const override;
	};

} // namespace CppRL
