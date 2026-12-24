#pragma once

namespace CppRL
{

	struct ConstitutionAttributes
	{
		int Con{};
		int HPAdj{};
		// The least a rolled hit die counts as. A Constitution of 20 or more
		// raises it; below that it is 1, which raises nothing.
		int hitDieMinimum{ 1 };
		int SystemShock{};
		int ResurrectionSurvival{};
		int PoisonSave{};
		int Regeneration{};
	};

} // namespace CppRL
