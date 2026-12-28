// file: Wording.h
// How a message words a count beside a noun, a duration, a creature's name and
// a cause of death, so each is decided in one place for every message.
//
// Usage, from any message that reports a number of things:
//   Wording::counted(1, "item", "items");         // -> "1 item"
//   Wording::counted(3, "creature", "creatures"); // -> "3 creatures"
//   Wording::counted(0, "item", "items");         // -> "0 items", English takes the plural for none
// The plural is passed in rather than built by adding an "s", so "foot" and "feet" work too.
// A negative count is refused by an assertion: nothing in the game counts below none.
//
// Usage, from any message that says how long an effect lasts:
//   Wording::rounds(3);                           // -> "3 rounds"
//
// Usage, from any message that names a creature in the creature's colour:
//   MessageSystem& messages = *ctx.messageSystem;
//   Wording::append_creature(messages, goblin, NamePlace::SENTENCE_START);
//   messages.append_message_part(ColorPairId::WHITE_BLACK, " is dead.");
//   messages.finalize_message();       // the log reads "The goblin is dead."
//
// Usage, from a message in one colour:
//   Wording::creature_name(orc, NamePlace::FIRST_SIGHT);     // -> "an orc"
//   Wording::creature_name(hero, NamePlace::SENTENCE_START); // -> "Player"
//
// Usage, from the screen a lost run ends on:
//   Wording::cause_of_death(DealtByNobody::HUNGER);
//   // -> "Starved to death"
#pragma once

#include <string>
#include <string_view>

#include "DamageSource.h"

namespace CppRL
{
	class Creature;
	class MessageSystem;

	// Where a message names a creature, which decides the article before it.
	enum class NamePlace
	{
		SENTENCE_START, // "The goblin is dead."
		MID_SENTENCE, // "You attack the goblin!"
		FIRST_SIGHT, // "You catch sight of a goblin."
	};

	namespace Wording
	{

		// The count and the noun that agrees with it: the singular for exactly
		// one, the plural for any other count.
		//
		// Example:
		//   counted(1, "item", "items"); // -> "1 item"
		//   counted(2, "item", "items"); // -> "2 items"
		[[nodiscard]] std::string counted(
			int count,
			std::string_view singular,
			std::string_view plural);

		// How long something lasts, in rounds, the unit every effect's duration
		// is kept in. Every message that states a duration words it here, so
		// the unit is decided once. A negative count is refused, as counted
		// refuses one.
		//
		// Example:
		//   rounds(1); // -> "1 round"
		//   rounds(3); // -> "3 rounds"
		[[nodiscard]] std::string rounds(int count);

		// The creature's name with the article its place in the sentence asks
		// for. A name of its own, the hero's among them, takes none. A creature
		// without a name is refused by an assertion.
		//
		// On first sight the article goes by the first letter, "an" for a
		// vowel, so a name that sounds unlike its letter, as "unicorn" does,
		// comes out wrong.
		//
		// Example:
		//   creature_name(orc, NamePlace::SENTENCE_START); // -> "The orc"
		//   creature_name(orc, NamePlace::MID_SENTENCE);   // -> "the orc"
		//   creature_name(orc, NamePlace::FIRST_SIGHT);    // -> "an orc"
		//   creature_name(valdus, NamePlace::MID_SENTENCE);
		//   // -> "Valdus the Cruel"
		[[nodiscard]] std::string creature_name(
			const Creature& creature,
			NamePlace place);

		// Adds the same words to the message being written: the article in
		// white and the name in the creature's own colour. The caller adds the
		// rest and finishes the message.
		//
		// Example:
		//   append_creature(messages, goblin, NamePlace::SENTENCE_START);
		//   // adds "The " in white and "goblin" in the goblin's colour
		void append_creature(
			MessageSystem& messages,
			const Creature& creature,
			NamePlace place);

		// What a death is put down to, in the words that open the death screen.
		// A monster or a trap without a name, and a blow of the player's own,
		// are refused by an assertion.
		//
		// Example:
		//   cause_of_death(goblin.as_damage_source());
		//   // -> "Killed by a goblin"
		//   cause_of_death(giantSpider.as_damage_source(VENOM));
		//   // -> "Killed by a giant spider's venom"
		//   cause_of_death(player.as_damage_source("Fireball"));
		//   // -> "Killed by your own Fireball"
		//   cause_of_death(DealtByTrap{ "arrow trap" });
		//   // -> "Killed by an arrow trap"
		//   cause_of_death(DealtByNobody::HUNGER); // -> "Starved to death"
		[[nodiscard]] std::string cause_of_death(const DamageSource& source);

	} // namespace Wording

} // namespace CppRL
