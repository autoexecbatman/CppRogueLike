// file: Wording.cpp
#include <cassert>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include "Colors.h"
#include "Creature.h"
#include "MessageSystem.h"
#include "Wording.h"

namespace CppRL
{

	namespace
	{
		constexpr std::string_view VOWELS{ "aeiouAEIOU" };

		// What stands before the creature's name there, its space included, or
		// nothing before a name of its own.
		//
		// Example:
		//   words_before(goblin, NamePlace::SENTENCE_START);   // -> "The "
		//   words_before(player, NamePlace::SENTENCE_START);   // -> ""
		std::string_view words_before(const Creature& creature, NamePlace place)
		{
			const std::string_view name = creature.get_name();
			assert(
				!name.empty() &&
				"Wording: a message named a nameless creature");
			if (creature.has_own_name())
			{
				return "";
			}
			switch (place)
			{
			case NamePlace::SENTENCE_START:
			{
				return "The ";
			}
			case NamePlace::MID_SENTENCE:
			{
				return "the ";
			}
			case NamePlace::FIRST_SIGHT:
			{
				return VOWELS.contains(name.front()) ? "an " : "a ";
			}
			}
			std::unreachable();
		}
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

		std::string creature_name(const Creature& creature, NamePlace place)
		{
			return std::format(
				"{}{}",
				words_before(creature, place),
				creature.get_name());
		}

		void append_creature(
			MessageSystem& messages,
			const Creature& creature,
			NamePlace place)
		{
			const std::string_view before = words_before(creature, place);
			if (!before.empty())
			{
				messages.append_message_part(ColorPairId::WHITE_BLACK, before);
			}
			messages.append_message_part(
				creature.actorData.color,
				creature.get_name());
		}

	} // namespace Wording

} // namespace CppRL
