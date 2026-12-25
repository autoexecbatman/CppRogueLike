#pragma once

// file: AbilityAllocation.h
//
// How a new character's ability scores are made. Every ability starts at 8, and
// seven six-sided dice are then spent on them. A die goes whole to one ability,
// and an ability takes as many dice as the player likes. A die that would carry
// a score past 18 is refused, so 18 is reached only by dice that add up to it
// exactly.
//
// The class is chosen before any die is rolled, so the dice can be spent to
// suit it.
//
// The rules are here and the drawing is in MenuAbilityScores, so what a die may do
// can be tested without a window.
//
// Usage:
//
//   const std::vector<int> pool = roll_ability_dice(*ctx.dice);   // seven d6
//   AbilityAllocation allocation{ pool, CreatureClass::FIGHTER, racial_ability_modifiers(race) };
//
//   allocation.allocated(Ability::STRENGTH);        // -> 8, nothing spent yet
//   allocation.can_spend(Ability::STRENGTH, 0);     // -> true, the first die fits
//   allocation.spend(Ability::STRENGTH, 0);         // that die leaves the pool
//   allocation.score(Ability::STRENGTH);            // -> allocated plus the race
//   allocation.unmet_minimum();                     // -> a minimum, or nullopt
//   allocation.take_back(Ability::STRENGTH);        // the last die put there returns
//   allocation.allocated_scores();                  // the six, for the blueprint
//
// `allocated` is what the character is built with and `score` is what the
// player reads: a halfling's Strength shows one lower than it was allocated,
// and the class minimum judges the lower number, because the race is paid
// once the character is built.

#include <array>
#include <optional>
#include <string_view>
#include <vector>

#include "CreatureClass.h"

namespace CppRL
{

	class RandomDice;

	// The score every ability starts at.
	inline constexpr int ABILITY_STARTING_SCORE = 8;
	// How many dice a new character gets.
	inline constexpr std::size_t ABILITY_DICE_COUNT = 7;
	// The score no die may carry an ability past.
	inline constexpr int ABILITY_MAXIMUM = 18;

	// The six, in the order every sheet and screen prints them.
	enum class Ability
	{
		STRENGTH,
		DEXTERITY,
		CONSTITUTION,
		INTELLIGENCE,
		WISDOM,
		CHARISMA
	};

	inline constexpr std::array<Ability, 6> ALL_ABILITY{
		Ability::STRENGTH,
		Ability::DEXTERITY,
		Ability::CONSTITUTION,
		Ability::INTELLIGENCE,
		Ability::WISDOM,
		Ability::CHARISMA,
	};

	// How many the six are, for anything that holds one value per ability.
	inline constexpr std::size_t ABILITY_COUNT = ALL_ABILITY.size();

	// Where an ability sits in a six-element array.
	//
	// Example:
	//   ability_index(Ability::CONSTITUTION);   // -> 2
	[[nodiscard]] constexpr std::size_t ability_index(Ability ability)
	{
		return static_cast<std::size_t>(ability);
	}

	// The name a screen prints.
	//
	// Example:
	//   ability_name(Ability::INTELLIGENCE);   // -> "Intelligence"
	[[nodiscard]] std::string_view ability_name(Ability ability);

	// The next of the six, wrapping at the end, for a cursor walking the list.
	//
	// Example:
	//   next_ability(Ability::STRENGTH);   // -> Ability::DEXTERITY
	//   next_ability(Ability::CHARISMA);   // -> Ability::STRENGTH
	[[nodiscard]] Ability next_ability(Ability ability);

	// The previous of the six, wrapping at the start.
	//
	// Example:
	//   previous_ability(Ability::STRENGTH);   // -> Ability::CHARISMA
	[[nodiscard]] Ability previous_ability(Ability ability);

	// The ability a class needs, and the least score it needs there.
	struct ClassMinimum
	{
		Ability ability{ Ability::STRENGTH };
		int score{ 0 };
	};

	// What a class cannot be played without: Fighter 9 Strength, Rogue 9
	// Dexterity, Cleric 9 Wisdom and Wizard 9 Intelligence. A monster needs
	// nothing.
	//
	// Example:
	//   class_ability_minimum(CreatureClass::CLERIC)->score;   // -> 9
	//   class_ability_minimum(CreatureClass::MONSTER);         // -> nullopt
	[[nodiscard]] std::optional<ClassMinimum> class_ability_minimum(
		CreatureClass creatureClass);

	// The seven six-sided dice a new character gets, in the order they came
	// up.
	//
	// Example, dice forced to 4, 4, 2, 1, 6, 3, 5:
	//   roll_ability_dice(dice);   // -> { 4, 4, 2, 1, 6, 3, 5 }
	[[nodiscard]] std::vector<int> roll_ability_dice(RandomDice& dice);

	class AbilityAllocation
	{
	private:
		// Which dice went onto each ability, kept as rolled so one can be taken
		// back as itself. What an ability has taken is their sum rather than a
		// second count.
		std::array<std::vector<int>, ABILITY_COUNT> placed{};

		// The dice not yet placed, in the order they were rolled.
		std::vector<int> unplaced{};

		// What the character's race will do to each score once it exists. Shown
		// beside the allocation and judged with it, never added to it.
		std::array<int, ABILITY_COUNT> racialModifier{};

		CreatureClass creatureClass{ CreatureClass::MONSTER };

	public:
		AbilityAllocation(
			std::vector<int> rolledPool,
			CreatureClass forClass,
			std::array<int, ABILITY_COUNT> raceModifier);

		// What the character is built with: the starting 8 plus every die put
		// here.
		[[nodiscard]] int allocated(Ability ability) const;

		// What the player reads: the allocation once the race has been paid.
		[[nodiscard]] int score(Ability ability) const;

		// The dice still to be placed.
		[[nodiscard]] const std::vector<int>& pool() const noexcept
		{
			return unplaced;
		}

		// Whether that die may go on that ability: the index must name a die
		// still in the pool, and a whole die that would carry the allocation
		// past 18 cannot be split, so it cannot be placed at all.
		[[nodiscard]] bool can_spend(
			Ability ability,
			std::size_t dieIndex) const;

		// Moves that die out of the pool and onto that ability. Asks can_spend
		// first.
		void spend(Ability ability, std::size_t dieIndex);

		// Whether any die sits on that ability to be taken back.
		[[nodiscard]] bool has_placed(Ability ability) const;

		// Returns the last die placed on that ability to the end of the pool.
		void take_back(Ability ability);

		// The class minimum this allocation does not yet meet, judged on
		// `score`, or nullopt when the character may be accepted.
		[[nodiscard]] std::optional<ClassMinimum> unmet_minimum() const;

		// The six as the character is built with them, for the blueprint.
		[[nodiscard]] std::array<int, ABILITY_COUNT> allocated_scores() const;
	};

	// end of file: AbilityAllocation.h

} // namespace CppRL
