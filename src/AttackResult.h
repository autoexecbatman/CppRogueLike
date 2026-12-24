#pragma once

namespace CppRL
{

	// file: AttackResult.h
	//
	// What one attack did, told back to whoever made it. A bite that carries
	// poison needs it: poison gets in only through a blow that landed.
	//
	// Usage:
	//
	//   const AttackResult result =
	//       owner.attacker->attack(target, AttackKind::MELEE, ctx);
	//   // the blow connected; poison follows it
	//   if (result == AttackResult::LANDED) { ... }
	enum class AttackResult
	{
		// the roll beat the target's armour class and the damage was applied
		LANDED,
		// the roll to hit fell short
		MISSED,
		// nothing was rolled: a trade, a dead target, a ward, a bow too heavy
		// to draw
		PREVENTED,
	};

} // namespace CppRL
