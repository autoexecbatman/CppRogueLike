// file: ItemWeightTest.cpp
// What the things in items.json weigh, in pounds.
//
// A record's `weight` is its pounds, and its `baseWeight` is how often it
// spawns. InventoryOperations::get_total_weight sums the pounds, and the
// Strength row's maximum gates every pickup, purchase and unequip against the
// sum.
//
// The game weighs in whole pounds, so a thing too light to count is 0: a coin,
// a ring, a scroll, a sling.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=ItemWeightTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "src/Actor.h"
#include "src/GameContext.h"
#include "src/Item.h"
#include "src/ItemClassification.h"
#include "src/ItemCreator.h"
#include "src/ItemEnhancements.h"
#include "src/ItemRegistry.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		struct NamedWeight
		{
			std::string_view key;
			int pounds{ 0 };
		};

		struct ClassWeight
		{
			ItemClass itemClass{ ItemClass::UNKNOWN };
			int pounds{ 0 };
		};

		// Every weapon, suit of armour and shield whose weight is its own.
		constexpr std::array<NamedWeight, 35> WEAPONS_AND_ARMOUR{ {
			{ "banded_mail", 35 },
			{ "brigandine", 35 },
			{ "chain_mail", 40 },
			{ "field_plate", 60 },
			{ "full_plate", 70 },
			{ "hide_armor", 30 },
			{ "leather_armor", 15 },
			{ "padded_armor", 10 },
			{ "plate_mail", 50 },
			{ "ring_mail", 30 },
			{ "scale_mail", 40 },
			{ "splint_mail", 40 },
			{ "studded_leather", 25 },
			{ "large_shield", 15 },
			{ "medium_shield", 10 },
			{ "small_shield", 5 },
			{ "battle_axe", 7 },
			{ "hand_axe", 5 },
			{ "dagger", 1 },
			{ "long_bow", 3 },
			{ "short_bow", 2 },
			{ "composite_bow", 3 },
			{ "heavy_crossbow", 14 },
			{ "light_crossbow", 7 },
			{ "club", 3 },
			{ "flail", 15 },
			{ "mace", 10 },
			{ "morning_star", 12 },
			{ "war_hammer", 6 },
			{ "bastard_sword", 10 },
			{ "long_sword", 4 },
			{ "scimitar", 4 },
			{ "short_sword", 3 },
			{ "two_handed_sword", 15 },
			{ "quarterstaff", 4 },
		} };

		// Tools, which are neither weapons nor armour.
		constexpr std::array<NamedWeight, 3> TOOLS{ {
			{ "torch", 1 },
			{ "lockpick", 1 },
			{ "rope", 20 },
		} };

		// Weapons that weigh what the one most like them does.
		constexpr std::array<NamedWeight, 4> WEIGHED_LIKE_ANOTHER{ {
			// A greatsword and a great axe are the two-handed sword's 15.
			{ "great_sword", 15 },
			{ "great_axe", 15 },
			// A rapier is a one-handed sword and weighs what a long sword does.
			{ "rapier", 4 },
			// The generic staff is a quarterstaff.
			{ "staff", 4 },
		} };

		// Whole classes with one weight each, so a new member inherits it
		// rather than arriving weightless.
		constexpr std::array<ClassWeight, 7> WEIGHED_BY_CLASS{ {
			// A magic helm is a helm: the basinet at 5, rather than the great
			// helm's 10.
			{ ItemClass::HELMET, 5 },
			// A potion is a vial of liquid, weighed as a flask of oil is.
			{ ItemClass::POTION, 1 },
			// A worn outfit comes to five pounds, and one piece is a pound of
			// that.
			{ ItemClass::GAUNTLETS, 1 },
			{ ItemClass::BOOTS, 1 },
			{ ItemClass::CLOAK, 1 },
			{ ItemClass::GIRDLE, 1 },
			// A meal, a pound like a piece of clothing.
			{ ItemClass::FOOD, 1 },
		} };

		// Jewellery, coins, parchment and things as light. Anything else
		// reading 0 is an item nobody weighed.
		constexpr std::array<std::string_view, 24> WEIGHS_NOTHING{ {
			"identify_scroll",
			"scroll_confusion",
			"scroll_fireball",
			"scroll_hold_person",
			"scroll_lightning",
			"scroll_sleep",
			"scroll_teleport",
			"ring_of_cold_resistance",
			"ring_of_fire_resistance",
			"ring_of_free_action",
			"ring_of_invisibility",
			"ring_of_protection_plus_1",
			"ring_of_protection_plus_2",
			"ring_of_regeneration",
			"ring_of_spell_storing",
			"amulet_of_health",
			"amulet_of_ogre_power",
			"amulet_of_protection",
			"amulet_of_wisdom",
			"amulet_of_yendor",
			"gem",
			"dungeon_key",
			"gold_coin",
			"sling",
		} };
	} // namespace

	class ItemWeightTest : public ::testing::Test
	{
	protected:
		MockGameContext mock{};
	};

	// Armour, shields and weapons, straight off the table.
	TEST_F(ItemWeightTest, EveryWeaponAndArmourCarriesItsWeight)
	{
		for (const NamedWeight& expected : WEAPONS_AND_ARMOUR)
		{
			EXPECT_EQ(
				mock.itemRegistry.get_params(expected.key).weight,
				expected.pounds)
				<< expected.key;
		}
	}

	TEST_F(ItemWeightTest, EveryToolCarriesItsWeight)
	{
		for (const NamedWeight& expected : TOOLS)
		{
			EXPECT_EQ(
				mock.itemRegistry.get_params(expected.key).weight,
				expected.pounds)
				<< expected.key;
		}
	}

	TEST_F(ItemWeightTest, AWeaponLikeAnotherWeighsTheSame)
	{
		for (const NamedWeight& expected : WEIGHED_LIKE_ANOTHER)
		{
			EXPECT_EQ(
				mock.itemRegistry.get_params(expected.key).weight,
				expected.pounds)
				<< expected.key;
		}
	}

	// Every member of a class with one weight, so a new helm or potion cannot
	// arrive with a weight of its own.
	TEST_F(ItemWeightTest, AClassWithOneWeightHoldsItThroughout)
	{
		for (const std::string& key : mock.itemRegistry.get_all_keys())
		{
			const ItemParams& params = mock.itemRegistry.get_params(key);
			const auto matches_class = [&params](const ClassWeight& entry)
			{
				return entry.itemClass == params.itemClass;
			};
			const auto found =
				std::ranges::find_if(WEIGHED_BY_CLASS, matches_class);
			if (found == WEIGHED_BY_CLASS.end())
			{
				continue;
			}

			EXPECT_EQ(params.weight, found->pounds) << key;
		}
	}

	// The census that catches an item nobody weighed: a weight of 0 is a claim
	// that the item is too light to count, and only the listed ones may make
	// it.
	TEST_F(ItemWeightTest, OnlyTheListedItemsWeighNothing)
	{
		for (const std::string& key : mock.itemRegistry.get_all_keys())
		{
			const int pounds = mock.itemRegistry.get_params(key).weight;
			EXPECT_GE(pounds, 0) << key;

			if (pounds > 0)
			{
				continue;
			}

			const bool negligible =
				std::ranges::find(WEIGHS_NOTHING, key) != WEIGHS_NOTHING.end();
			EXPECT_TRUE(negligible)
				<< key
				<< " weighs nothing and is not listed as too light to count";
		}
	}

	// Weight and spawn rarity are different questions about an item, and the
	// whole defect was one answer serving both. A plate mail is rare and heavy;
	// a health potion is common and light, and the two numbers must be free to
	// say so.
	TEST_F(ItemWeightTest, WeightIsNotTheSpawnRarity)
	{
		const ItemParams& plateMail =
			mock.itemRegistry.get_params("plate_mail");
		const ItemParams& healthPotion =
			mock.itemRegistry.get_params("health_potion");

		EXPECT_GT(plateMail.weight, healthPotion.weight)
			<< "plate mail must outweigh a potion";
		EXPECT_LT(plateMail.baseWeight, healthPotion.baseWeight)
			<< "a potion must be commoner than plate mail";
	}

	// The data has to reach the item, or the table above is a description of a
	// file nothing reads. A created suit of plate carries the pounds its record
	// gives it.
	TEST_F(ItemWeightTest, ACreatedItemCarriesItsRecordsWeight)
	{
		GameContext ctx = mock.to_game_context();
		const auto plateMail =
			ItemCreator::create("plate_mail", Vector2D{ 0, 0 }, ctx);
		const auto dagger =
			ItemCreator::create("dagger", Vector2D{ 0, 0 }, ctx);

		ASSERT_TRUE(plateMail);
		ASSERT_TRUE(dagger);
		EXPECT_EQ(plateMail->weight, 50);
		EXPECT_EQ(dagger->weight, 1);
	}

	// An enhancement changes what an item does and what it is worth. It takes
	// no pound off it, whether it was named or drawn.
	TEST_F(ItemWeightTest, AnEnhancedItemWeighsWhatAPlainOneDoes)
	{
		GameContext ctx = mock.to_game_context();
		ItemEnhancement sharp{};
		sharp.prefix = PrefixType::SHARP;
		sharp.apply_enhancement_effects();
		for (const std::string& key : mock.itemRegistry.get_all_keys())
		{
			const int pounds = mock.itemRegistry.get_params(key).weight;

			const auto named = ItemCreator::create_with_enhancement(
				key,
				Vector2D{ 0, 0 },
				sharp,
				ctx);
			EXPECT_EQ(named->weight, pounds)
				<< key << " with a named enhancement";

			const auto drawn = ItemCreator::create(key, Vector2D{ 0, 0 }, ctx);
			drawn->generate_random_enhancement(
				MagicalPrefixes::ALLOWED,
				mock.dice);
			EXPECT_EQ(drawn->weight, pounds)
				<< key << " with a drawn enhancement";
		}
	}

	// A pile of coins stands beside the records, since its weight is in none
	// of them.
	TEST_F(ItemWeightTest, AnItemComesBackFromASaveWithItsWeight)
	{
		GameContext ctx = mock.to_game_context();
		const auto weight_after_a_save = [](const Item& item)
		{
			nlohmann::json record;
			item.save(record);
			Item loaded{ Vector2D{ 0, 0 }, ActorData{} };
			loaded.load(record);
			return loaded.weight;
		};

		for (const std::string& key : mock.itemRegistry.get_all_keys())
		{
			const auto item = ItemCreator::create(key, Vector2D{ 0, 0 }, ctx);
			EXPECT_EQ(
				weight_after_a_save(*item),
				mock.itemRegistry.get_params(key).weight)
				<< key;
		}

		const auto coins =
			ItemCreator::create_with_gold_amount(Vector2D{ 0, 0 }, 7000, ctx);
		EXPECT_EQ(weight_after_a_save(*coins), 7) << "7000 coins";
	}

} // namespace CppRL
