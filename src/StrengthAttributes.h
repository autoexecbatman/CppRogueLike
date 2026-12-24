#pragma once

#include <optional>
#include <string>

namespace CppRL
{

	// The boundaries of four encumbrance bands: the heaviest load each still
	// holds. Severe runs from heavyTo + 1 up to the row's maxCarried, and
	// anything past that is overloaded.
	struct EncumbranceBands
	{
		int unencumberedTo{ 0 };
		int lightTo{ 0 };
		int moderateTo{ 0 };
		int heavyTo{ 0 };
	};

	struct StrengthAttributes
	{
		int Str{};
		int hitProb{};
		int dmgAdj{};
		int wgtAllow{};
		int maxPress{};
		// The most this Strength can carry before it is overloaded, in pounds.
		// Distinct from maxPress, which is a lift overhead rather than a load;
		// the two are equal on the rows with no encumbrance bands.
		int maxCarried{};
		int openDoors{};
		// The 1d20 chance to force a door that a lock, a bar or magic holds
		// shut, once per door. 0 on a row that has none.
		int lockedDoors{ 0 };
		double BB_LG{};
		std::string notes{};
		// An exceptional band of Strength 18 - 18/01-50 and on to 18/00, as 100
		// - covers this percentile range; both are 0 on a row for a plain
		// score.
		int exceptionalFrom{};
		int exceptionalTo{};
		// This row's encumbrance bands. Absent at Strength 1 and at 19 and up.
		std::optional<EncumbranceBands> encumbrance{};
	};

} // namespace CppRL
