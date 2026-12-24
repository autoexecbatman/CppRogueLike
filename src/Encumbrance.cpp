// file: Encumbrance.cpp
#include "Encumbrance.h"
#include "StrengthAttributes.h"

#include <optional>
#include <string_view>

namespace CppRL
{

	std::string_view encumbrance_band_name(EncumbranceBand band)
	{
		switch (band)
		{
		case EncumbranceBand::UNENCUMBERED:
		{
			return "Unencumbered";
		}
		case EncumbranceBand::LIGHT:
		{
			return "Light";
		}
		case EncumbranceBand::MODERATE:
		{
			return "Moderate";
		}
		case EncumbranceBand::HEAVY:
		{
			return "Heavy";
		}
		case EncumbranceBand::SEVERE:
		{
			return "Severe";
		}
		case EncumbranceBand::OVERLOADED:
		{
			return "Overloaded";
		}
		}

		return "Unencumbered";
	}

	std::optional<EncumbranceBand> encumbrance_band(
		int carriedPounds,
		const StrengthAttributes& row)
	{
		// Every row has a maximum, so a load past it is named even at a
		// Strength that has no bands.
		if (carriedPounds > row.maxCarried)
		{
			return EncumbranceBand::OVERLOADED;
		}

		// Strength 1 and 19 and up have no bands, so a load such a row can
		// carry has no name.
		if (!row.encumbrance.has_value())
		{
			return std::nullopt;
		}

		// Each boundary is the last pound its band holds.
		const EncumbranceBands& bands = *row.encumbrance;
		if (carriedPounds <= bands.unencumberedTo)
		{
			return EncumbranceBand::UNENCUMBERED;
		}
		if (carriedPounds <= bands.lightTo)
		{
			return EncumbranceBand::LIGHT;
		}
		if (carriedPounds <= bands.moderateTo)
		{
			return EncumbranceBand::MODERATE;
		}
		if (carriedPounds <= bands.heavyTo)
		{
			return EncumbranceBand::HEAVY;
		}
		return EncumbranceBand::SEVERE;
	}

	// end of file: Encumbrance.cpp

} // namespace CppRL
