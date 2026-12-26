// file: EnhancedFloorItemTest.cpp
// An enhanced item drawn for the floor does what its name says: a Sharp dagger
// hits harder and costs more than a plain one, and a Cursed one is cursed.
//
// The items come from ItemFactory::spawn_item_of_category, which draws from
// the rules in enhanced_rules.json. What each prefix and suffix gives is
// PREFIX_TABLE and SUFFIX_TABLE in src/ItemEnhancements.h, whose rows
// EnhancementSystemTest checks one by one.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     cd build/bin/Debug
//     ./test_exe.exe --gtest_filter=EnhancedFloorItemTest.*

#include <gtest/gtest.h>

#include <memory>

#include <nlohmann/json.hpp>

#include "src/DamageInfo.h"
#include "src/GameContext.h"
#include "src/Item.h"
#include "src/ItemCreator.h"
#include "src/ItemEnhancements.h"
#include "src/ItemFactory.h"
#include "src/Vector2D.h"
#include "src/WeaponDamageRegistry.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		constexpr Vector2D SPOT{ 1, 1 };
		// The only level that all four rules reach.
		constexpr int LEVEL_OF_EVERY_RULE = 4;
		constexpr int DRAWS_OF_EACH_KIND = 200;
	} // namespace

	// Level 1 has one rule for weapons. The rolls pick that rule, the first
	// weapon of its pool, a prefix without a suffix, and the first prefix.
	TEST(EnhancedFloorItemTest, ASharpDaggerHitsHarderAndCostsMore)
	{
		MockGameContext mock{};
		GameContext ctx = mock.to_game_context();
		for (const int roll : { 1, 0, 0, 0 })
		{
			mock.dice.set_next_roll(roll);
		}

		ItemFactory::spawn_item_of_category(SPOT, 1, "enhanced_weapon", ctx);

		ASSERT_EQ(mock.inventory.items.size(), 1u);
		const Item& dagger = *mock.inventory.items.front();
		ASSERT_EQ(dagger.itemKey, "dagger");
		ASSERT_EQ(dagger.get_enhancement().prefix, PrefixType::SHARP);

		// A plain dagger does 1 to 4 and costs 2 gold. Sharp is a point more
		// damage and half the price again.
		const DamageInfo damage =
			WeaponDamageRegistry::get_enhanced_damage_info(
				dagger.itemKey,
				&dagger.get_enhancement());
		EXPECT_EQ(damage.minDamage, 2);
		EXPECT_EQ(damage.maxDamage, 5);
		EXPECT_EQ(dagger.get_value(), 3);
	}

	// Compared as saved, which holds every field an enhancement has.
	TEST(EnhancedFloorItemTest, EveryDrawnItemHoldsAllThatItsNameGives)
	{
		MockGameContext mock{};
		GameContext ctx = mock.to_game_context();
		for (int draw = 0; draw < DRAWS_OF_EACH_KIND; ++draw)
		{
			for (const char* category : { "enhanced_weapon", "enhanced_armor" })
			{
				ItemFactory::spawn_item_of_category(
					SPOT,
					LEVEL_OF_EVERY_RULE,
					category,
					ctx);
			}
		}

		const auto saved_enhancement = [](const Item& item)
		{
			nlohmann::json record;
			item.save(record);
			return record.at("enhancement");
		};
		int namedItems = 0;
		for (const std::unique_ptr<Item>& drawn : mock.inventory.items)
		{
			ASSERT_TRUE(drawn);
			ItemEnhancement promised{};
			promised.prefix = drawn->get_enhancement().prefix;
			promised.suffix = drawn->get_enhancement().suffix;
			promised.apply_enhancement_effects();
			const auto expected =
				ItemCreator::create(drawn->itemKey, SPOT, ctx);
			expected->apply_enhancement(promised);

			ASSERT_EQ(saved_enhancement(*drawn), saved_enhancement(*expected))
				<< drawn->itemKey;
			namedItems += drawn->is_enhanced() ? 1 : 0;
		}
		EXPECT_GT(namedItems, 0) << "no draw gave a prefix or a suffix";
	}

} // namespace CppRL
