#pragma once

// file: BuildFromNewRecord.h
//
// Builds a monster whose numbers no shipped record holds. Every monster is
// built from a record, so the numbers become one first, in the test's own
// registry.
//
// Usage:
//
//   MonsterParams params = mock.monsterRegistry.get_params("goblin");
//   params.corpseNutrition = 37;
//   const auto built = build_from_new_record(params, ctx);
//   // built->get_corpse_nutrition() -> 37
//   // built->get_monster_key() -> "goblin_2"

#include <memory>
#include <string>

#include "src/Creature.h"
#include "src/GameContext.h"
#include "src/MonsterCreator.h"
#include "src/MonsterRegistry.h"
#include "src/Vector2D.h"

namespace CppRL
{

	// The monster these params describe, at the origin. They are added to
	// ctx.monsterRegistry as a custom record, which leaves the shipped ones as
	// they were. Throws what MonsterCreator::create throws.
	[[nodiscard]] inline std::unique_ptr<Creature> build_from_new_record(
		const MonsterParams& params,
		GameContext& ctx)
	{
		const std::string key = ctx.monsterRegistry->add_custom(params);
		return MonsterCreator::create(Vector2D{ 0, 0 }, key, ctx);
	}

	// end of file: BuildFromNewRecord.h

} // namespace CppRL
