#pragma once
// file: MonsterCreator.h
//
// Builds monsters from their records in ctx.monsterRegistry: rolls the ability
// scores and hit dice, arms them with their starting equipment, and gives them
// the AI their record names.

#include <memory>
#include <string_view>

#include "MonsterRegistry.h"

namespace CppRL
{

	// Forward declarations
	class Creature;
	struct Vector2D;
	struct GameContext;

	namespace MonsterCreator
	{
		// A monster at pos built from ctx.monsterRegistry's record under this
		// key, which it remembers. Every monster in play is made here. An
		// unknown key throws std::out_of_range. An item it cannot carry in the
		// slot its record names throws std::runtime_error, naming the monster,
		// the item and the slot.
		//
		// Example:
		//   MonsterCreator::create(pos, "ogre", ctx)->get_monster_key();
		//   // -> "ogre"
		//   MonsterCreator::create(pos, "oger", ctx);   // throws
		[[nodiscard]] std::unique_ptr<Creature> create(
			Vector2D pos,
			std::string_view key,
			GameContext& ctx);

		// The same for a standard monster, by id.
		[[nodiscard]] std::unique_ptr<Creature> create(
			Vector2D pos,
			MonsterId id,
			GameContext& ctx);

	} // namespace MonsterCreator

} // namespace CppRL
