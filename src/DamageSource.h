#pragma once

// file: DamageSource.h
//
// What dealt a creature its damage. Every harm has exactly one source, of one
// of four kinds, and what follows from a death is read off it: whether the
// player is paid for the kill, and what the death screen says.
//
// Usage: every caller of Creature::take_damage_and_check_death and of
// Creature::die states one.
//
//   target.take_damage_and_check_death(damage, ctx, DamageType::PHYSICAL,
//       attacker.as_damage_source());                // a blow
//   target.take_damage_and_check_death(damage, ctx, DamageType::MAGIC,
//       caster.as_damage_source(spell.name));        // a spell
//   creature.die(DealtByNobody::DROWNING, ctx);
//   Wording::cause_of_death(source);                 // "Killed by a goblin"
//
// It is a value that holds names, so a callback that fires later, or a venom
// that waits, keeps a copy; it never points at a dealer who may be dead by
// then.

#include <string>
#include <string_view>
#include <variant>

namespace CppRL
{

	// What a venomous bite deals its harm with. A spell and a scroll go by the
	// name in their own record.
	inline constexpr std::string_view VENOM{ "venom" };

	// The player's blow or spell. A kill pays them, unless it was their own.
	struct DealtByPlayer
	{
		// The spell or the scroll by its name, or nothing for a blow.
		std::string means{};
	};

	// A monster's blow, spell or venom, under the name it had when it struck.
	struct DealtByMonster
	{
		// As a sentence names it on first sight: "a goblin", "Valdus the
		// Cruel".
		std::string name{};
		// The spell by its name, or VENOM, or nothing for a blow.
		std::string means{};
	};

	// A trap that caught the creature.
	struct DealtByTrap
	{
		std::string name{}; // "dart trap"
	};

	// What kills without a dealer.
	enum class DealtByNobody
	{
		HUNGER,
		DROWNING,
		OLD_AGE,
		LOST_CONSTITUTION,
	};

	// Exactly one of the four, so whoever reads it answers for each.
	using DamageSource =
		std::variant<DealtByPlayer, DealtByMonster, DealtByTrap, DealtByNobody>;

	// end of file: DamageSource.h

} // namespace CppRL
