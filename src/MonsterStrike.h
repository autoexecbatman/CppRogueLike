#pragma once

namespace CppRL
{

	// file: MonsterStrike.h
	//
	// A monster's round of blows at a creature beside it, and the poison its
	// record gives a blow that lands. Every Ai strikes through here, so a
	// monster is poisonous by its record alone.
	//
	// Usage, from an Ai beside its target:
	//
	//   MonsterStrike::strike(spider, *ctx.player(), ctx);
	//   // the attack roll, the damage of a hit, then the save against its
	//   // record's poison (MonsterPoison.h)

	struct GameContext;
	class Creature;

	namespace MonsterStrike
	{

		// One round of the owner's melee attacks on target. A round that lands
		// injects the poison the owner's record holds; one that misses, is
		// prevented or kills injects nothing, and a record with no poison rolls
		// no save.
		// Requires an owner built from a record the registry holds.
		//
		// Example, a huge spider beside a player who fails the save:
		//   strike(spider, player, ctx);
		//   player.get_pending_poisons().size();   // -> 1, due in 15 rounds
		void strike(Creature& owner, Creature& target, GameContext& ctx);

	} // namespace MonsterStrike

	// end of file: MonsterStrike.h

} // namespace CppRL
