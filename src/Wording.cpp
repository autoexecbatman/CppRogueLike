// file: Wording.cpp
#include <cassert>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "Colors.h"
#include "Creature.h"
#include "DamageSource.h"
#include "MessageSystem.h"
#include "VariantVisitor.h"
#include "Wording.h"

namespace CppRL
{

	namespace
	{
		constexpr std::string_view VOWELS{ "aeiouAEIOU" };

		// The article before that name, by its first letter, and a space.
		std::string_view article_for(std::string_view name)
		{
			return VOWELS.contains(name.front()) ? "an " : "a ";
		}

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
				return article_for(name);
			}
			}
			std::unreachable();
		}

		// The whole line of a death nobody dealt.
		std::string words_for(DealtByNobody cause)
		{
			switch (cause)
			{
			case DealtByNobody::HUNGER:
			{
				return "Starved to death";
			}
			case DealtByNobody::DROWNING:
			{
				return "Drowned";
			}
			case DealtByNobody::OLD_AGE:
			{
				return "Died of old age";
			}
			case DealtByNobody::LOST_CONSTITUTION:
			{
				return "Drained of life";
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

		std::string cause_of_death(const DamageSource& source)
		{
			const auto by_player = [](const DealtByPlayer& player)
			{
				assert(
					!player.means.empty() &&
					"Wording: a player killed by a blow of their own");
				return std::format("Killed by your own {}", player.means);
			};
			const auto by_monster = [](const DealtByMonster& monster)
			{
				assert(
					!monster.name.empty() &&
					"Wording: a death put down to a nameless monster");
				if (monster.means.empty())
				{
					return std::format("Killed by {}", monster.name);
				}
				return std::format(
					"Killed by {}'s {}",
					monster.name,
					monster.means);
			};
			const auto by_trap = [](const DealtByTrap& trap)
			{
				assert(
					!trap.name.empty() &&
					"Wording: a death put down to a nameless trap");
				return std::format(
					"Killed by {}{}",
					article_for(trap.name),
					trap.name);
			};
			const auto by_nobody = [](DealtByNobody cause)
			{
				return words_for(cause);
			};
			return std::visit(
				VariantVisitor{ by_player, by_monster, by_trap, by_nobody },
				source);
		}

	} // namespace Wording

} // namespace CppRL
