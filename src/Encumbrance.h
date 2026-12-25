#pragma once

// file: Encumbrance.h
//
// How burdened a character is by what it carries. A Strength from 2 to 18/00
// has five bands (Unencumbered, Light, Moderate, Heavy, Severe). Every Strength
// has a maximum, past which the character is overloaded.
//
// The bands are data rather than arithmetic because no formula gives them:
// above its allowance Strength 10-11 splits 18/18/20 where Strength 18 splits
// 39/39/39, so no fraction of the maximum reproduces the table. They ride on
// the Strength row beside the maximum they lead up to.
//
// Usage:
//
//   const StrengthAttributes row = dataManager.strength_for(10, 0);
//   encumbrance_band(40, row);    // -> UNENCUMBERED, the top of that row's first band
//   encumbrance_band(41, row);    // -> LIGHT
//   encumbrance_band(111, row);   // -> OVERLOADED, past the row's 110
//
//   const StrengthAttributes giant = dataManager.strength_for(21, 0);
//   encumbrance_band(400, giant); // -> nullopt, 21 has no bands
//   encumbrance_band(811, giant); // -> OVERLOADED, past that row's 810
//
// Nothing here says what an encumbrance band costs. This game has no movement
// rate for a band to reduce, so the band is a description of the load and
// nothing more.

#include <array>
#include <optional>
#include <string_view>

#include "StrengthAttributes.h"

namespace CppRL
{

	enum class EncumbranceBand
	{
		UNENCUMBERED,
		LIGHT,
		MODERATE,
		HEAVY,
		SEVERE,
		OVERLOADED
	};

	inline constexpr std::array<EncumbranceBand, 6> ALL_ENCUMBRANCE_BAND{
		EncumbranceBand::UNENCUMBERED,
		EncumbranceBand::LIGHT,
		EncumbranceBand::MODERATE,
		EncumbranceBand::HEAVY,
		EncumbranceBand::SEVERE,
		EncumbranceBand::OVERLOADED
	};

	// The band's name, "Overloaded" for a load past the maximum.
	//
	// Example:
	//   encumbrance_band_name(EncumbranceBand::SEVERE);   // -> "Severe"
	[[nodiscard]] std::string_view encumbrance_band_name(EncumbranceBand band);

	// The band this load falls in on this Strength row. Strength 1 and 19 and
	// up have no graded bands, so those scores answer nullopt. OVERLOADED comes
	// from the maximum, which every row has, so a load past it is named at
	// every score - the same column is_overloaded reads, and the two cannot
	// disagree.
	//
	// Example, the Strength 10-11 row:
	//   encumbrance_band(0, row);     // -> UNENCUMBERED
	//   encumbrance_band(97, row);    // -> SEVERE
	//   encumbrance_band(110, row);   // -> SEVERE, the last pound it can carry
	//   encumbrance_band(111, row);   // -> OVERLOADED
	//
	// Example, Strength 1, whose bands are blank and whose maximum is 3:
	//   encumbrance_band(2, weakest); // -> nullopt, a load with no name
	//   encumbrance_band(4, weakest); // -> OVERLOADED
	[[nodiscard]] std::optional<EncumbranceBand> encumbrance_band(
		int carriedPounds,
		const StrengthAttributes& row);

	// end of file: Encumbrance.h

} // namespace CppRL
