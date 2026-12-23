#pragma once
// file: MonsterCreator.h
//
// Builds monsters from their parameters: rolls the ability scores and hit dice, arms
// them with their starting equipment, and gives them the AI their type names. The
// parameters come from the MonsterRegistry in ctx.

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
		// unknown key throws std::out_of_range.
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

		// A monster at pos built from params, remembering no key, since params
		// may match no record. An item it cannot carry in the slot the params
		// name throws, naming the monster, the item and the slot.
		[[nodiscard]] std::unique_ptr<Creature> create_from_params(
			Vector2D pos,
			const MonsterParams& params,
			GameContext& ctx);

	} // namespace MonsterCreator

} // namespace CppRL
