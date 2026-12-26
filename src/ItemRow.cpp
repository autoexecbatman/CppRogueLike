// file: ItemRow.cpp

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

#include "Colors.h"
#include "DamageInfo.h"
#include "Item.h"
#include "ItemEnhancements.h"
#include "ItemRow.h"
#include "Pickable.h"
#include "Renderer.h"
#include "Vector2D.h"
#include "WeaponDamageRegistry.h"

namespace CppRL
{

	namespace
	{
		// Between two columns, and what ends a name that was cut.
		constexpr int COLUMN_GAP = 24;
		constexpr std::string_view CUT_MARK{ "..." };

		// One number of a bonus list, as "DEX +2". Zero is no bonus.
		struct NamedBonus
		{
			std::string_view name{};
			int value{ 0 };
		};

		std::string list_bonuses(std::span<const NamedBonus> bonuses)
		{
			std::string listed{};
			for (const NamedBonus& bonus : bonuses)
			{
				if (bonus.value == 0)
				{
					continue;
				}
				if (!listed.empty())
				{
					listed += " ";
				}
				listed += std::format("{} {:+d}", bonus.name, bonus.value);
			}
			return listed;
		}

		std::string weapon_stats(const Item& item)
		{
			const DamageInfo damage =
				WeaponDamageRegistry::get_enhanced_damage_info(
					item.itemKey,
					&item.get_enhancement());
			const Weapon* weapon =
				item.behavior ? std::get_if<Weapon>(&*item.behavior) : nullptr;
			const bool isRanged = weapon && weapon->is_ranged();
			return std::format(
				"[{} {}]",
				damage.displayRoll,
				isRanged ? "rng" : "dmg");
		}

		std::string armor_stats(const Item& item)
		{
			const int acBonus =
				item.behavior ? get_item_ac_bonus(*item.behavior) : 0;
			if (acBonus == 0)
			{
				return {};
			}
			return std::format("[AC {}]", acBonus);
		}

		std::string stats_of(const Item& item)
		{
			if (item.is_weapon())
			{
				return weapon_stats(item);
			}
			if (item.is_armor() || item.is_shield())
			{
				return armor_stats(item);
			}
			return {};
		}

		std::string enhancement_bonuses(const Item& item)
		{
			if (!item.is_enhanced())
			{
				return {};
			}
			const ItemEnhancement& enhancement = item.get_enhancement();
			return list_bonuses(
				std::array{
					NamedBonus{ "Hit", enhancement.toHitBonus },
					NamedBonus{ "Dmg", enhancement.damageBonus },
					NamedBonus{ "AC", enhancement.acBonus },
				});
		}

		std::string ability_bonuses(const Item& item)
		{
			if (!item.behavior)
			{
				return {};
			}
			const auto bonuses_of = [](const auto& behavior) -> std::string
			{
				using BehaviorType = std::decay_t<decltype(behavior)>;
				if constexpr (
					std::is_same_v<BehaviorType, JewelryAmulet> ||
					std::is_same_v<BehaviorType, Gauntlets> ||
					std::is_same_v<BehaviorType, Girdle>)
				{
					return list_bonuses(
						std::array{
							NamedBonus{ "STR", behavior.strBonus },
							NamedBonus{ "DEX", behavior.dexBonus },
							NamedBonus{ "CON", behavior.conBonus },
							NamedBonus{ "INT", behavior.intBonus },
							NamedBonus{ "WIS", behavior.wisBonus },
							NamedBonus{ "CHA", behavior.chaBonus },
						});
				}
				return {};
			};
			return std::visit(bonuses_of, *item.behavior);
		}

		// A name as its column shows it.
		std::string name_in_column(
			const Renderer& renderer,
			const std::string& name,
			int width)
		{
			if (renderer.measure_text(name) <= width)
			{
				return name;
			}
			const int widthForLetters = width - renderer.measure_text(CUT_MARK);
			return renderer.fit_text_to_width(name, widthForLetters) +
				std::string{ CUT_MARK };
		}
	} // namespace

	ItemRow item_row(const Item& item)
	{
		const int worth = item.get_value();
		return ItemRow{
			.name = item.get_name(),
			.stats = stats_of(item),
			.worth = worth > 0 ? std::format("{} gp", worth) : std::string{},
			.weight = std::format("{} lb", item.enhancement.weight),
		};
	}

	std::string item_summary(const Item& item)
	{
		std::string summary = item.get_name();
		for (
			const std::string& bonuses :
			{ enhancement_bonuses(item), ability_bonuses(item) })
		{
			if (!bonuses.empty())
			{
				summary += "  " + bonuses;
			}
		}
		return summary;
	}

	ItemColumns item_columns(
		const Renderer& renderer,
		std::span<const ItemRow> rows,
		int left,
		int right)
	{
		int statsWidth{ 0 };
		int worthWidth{ 0 };
		int weightWidth{ 0 };
		for (const ItemRow& row : rows)
		{
			statsWidth = std::max(statsWidth, renderer.measure_text(row.stats));
			worthWidth = std::max(worthWidth, renderer.measure_text(row.worth));
			weightWidth =
				std::max(weightWidth, renderer.measure_text(row.weight));
		}

		const int worthRight = right - weightWidth - COLUMN_GAP;
		const int statsLeft = worthRight - worthWidth - COLUMN_GAP - statsWidth;
		return ItemColumns{
			.nameLeft = left,
			.nameWidth = statsLeft - COLUMN_GAP - left,
			.statsLeft = statsLeft,
			.worthRight = worthRight,
			.weightRight = right,
		};
	}

	void draw_item_row(
		const Renderer& renderer,
		const ItemRow& row,
		const ItemColumns& columns,
		int textY,
		ColorPairId colorPair)
	{
		const auto draw_from = [&](int left, std::string_view text)
		{
			renderer.draw_text(Vector2D{ left, textY }, text, colorPair);
		};
		const auto draw_up_to = [&](int right, std::string_view text)
		{
			draw_from(right - renderer.measure_text(text), text);
		};

		draw_from(
			columns.nameLeft,
			name_in_column(renderer, row.name, columns.nameWidth));
		draw_from(columns.statsLeft, row.stats);
		draw_up_to(columns.worthRight, row.worth);
		draw_up_to(columns.weightRight, row.weight);
	}

	// end of file: ItemRow.cpp

} // namespace CppRL
