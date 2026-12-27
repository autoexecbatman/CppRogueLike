// file: Wording.cpp
#include <cassert>
#include <format>
#include <string>
#include <string_view>

#include "Wording.h"

namespace CppRL
{

	namespace
	{
		constexpr std::string_view VOWELS{ "aeiouAEIOU" };
	} // namespace

	namespace Wording
	{

		std::string counted(
			int count,
			std::string_view singular,
			std::string_view plural)
		{
			assert(
				count >= 0 &&
				"Wording::counted: a message counted fewer than none");
			return std::format("{} {}", count, count == 1 ? singular : plural);
		}

		std::string rounds(int count)
		{
			return counted(count, "round", "rounds");
		}

		std::string_view article(std::string_view noun)
		{
			assert(!noun.empty() && "Wording::article: nothing to name");
			return VOWELS.contains(noun.front()) ? "an" : "a";
		}

	} // namespace Wording

} // namespace CppRL
