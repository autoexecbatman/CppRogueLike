// Checks the strength-based carry limit: what fits, what does not, and that the checked
// add refuses without keeping what it refused.
//
// What it is for. The limit was written out in three places - inside
// add_item_to_inventory, in the pickup pre-check, and nowhere at all in the shop, which
// sold what could not be lifted. It is one query now, is_within_weight_limit, and this
// file pins the query and the add that relies on it. Weights are set on the item rather
// than read from the data, so each case is about the rule.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=CarryWeightTest.*

#include <gtest/gtest.h>

#include <memory>

#include <nlohmann/json.hpp>

#include "src/Actor.h"
#include "src/BodyPlanRegistry.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/CreatureClass.h"
#include "src/EquipmentSlot.h"
#include "src/GameContext.h"
#include "src/InventoryData.h"
#include "src/InventoryOperations.h"
#include "src/Item.h"
#include "src/TileRef.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	class CarryWeightTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			// Ten is the average 3d6 roll. What that allows is
			// CarryCapacityTest's claim; here every case is written against the
			// limit, whatever it is.
			carrier.set_strength(10);
		}

		// A bare item of the given weight; nothing else about it matters to the
		// rule.
		static std::unique_ptr<Item> weighing(int weight)
		{
			auto item = std::make_unique<Item>(
				Vector2D{ 0, 0 },
				ActorData{ TileRef{}, "stone", ColorPairId::WHITE_BLACK });
			item->weight = weight;
			return item;
		}

		MockGameContext mock{};
		GameContext ctx{ mock.to_game_context() };
		Creature carrier{
			Vector2D{ 0, 0 },
			ActorData{ TileRef{}, "carrier", ColorPairId::WHITE_BLACK },
		};
	};

	TEST_F(CarryWeightTest, AnItemExactlyAtTheLimitFits)
	{
		const int limit =
			InventoryOperations::get_max_weight(carrier, *ctx.dataManager);
		const auto item = weighing(limit);

		EXPECT_TRUE(
			InventoryOperations::is_within_weight_limit(
				*item,
				carrier,
				*ctx.dataManager));
	}

	TEST_F(CarryWeightTest, AnItemOneOverTheLimitDoesNot)
	{
		const int limit =
			InventoryOperations::get_max_weight(carrier, *ctx.dataManager);
		const auto item = weighing(limit + 1);

		EXPECT_FALSE(
			InventoryOperations::is_within_weight_limit(
				*item,
				carrier,
				*ctx.dataManager));
	}

	TEST_F(CarryWeightTest, WhatIsAlreadyCarriedCountsAgainstTheLimit)
	{
		const int limit =
			InventoryOperations::get_max_weight(carrier, *ctx.dataManager);
		ASSERT_TRUE(
			InventoryOperations::add_item(
				carrier.inventoryData,
				weighing(limit - 5))
				.has_value());

		EXPECT_TRUE(
			InventoryOperations::is_within_weight_limit(
				*weighing(5),
				carrier,
				*ctx.dataManager));
		EXPECT_FALSE(
			InventoryOperations::is_within_weight_limit(
				*weighing(6),
				carrier,
				*ctx.dataManager))
			<< "the pack's own weight must count, not only the new item's";
	}

	TEST_F(CarryWeightTest, TheCheckedAddRefusesAnItemOverTheLimit)
	{
		const int limit =
			InventoryOperations::get_max_weight(carrier, *ctx.dataManager);

		const auto refused = InventoryOperations::add_item_to_inventory(
			carrier.inventoryData,
			weighing(limit + 1),
			carrier,
			*ctx.dataManager);

		ASSERT_FALSE(refused.has_value());
		EXPECT_EQ(refused.error(), InventoryError::CAPACITY_EXCEEDED);
		EXPECT_TRUE(carrier.inventoryData.items.empty())
			<< "a refused item must not be kept";
	}

	// What a creature wears weighs on it like what it packs. Worn plate is
	// still plate: putting it on cannot be a way to carry it for nothing.
	TEST_F(CarryWeightTest, WhatIsWornCountsAgainstTheLimit)
	{
		carrier.set_body_plan(mock.body_plans.get("humanoid"));
		const int limit =
			InventoryOperations::get_max_weight(carrier, *ctx.dataManager);
		carrier.wear(weighing(limit + 1), EquipmentSlot::BODY);

		EXPECT_TRUE(
			InventoryOperations::is_overloaded(carrier, *ctx.dataManager))
			<< "armour heavier than the carrier weighed nothing once it was worn";
		EXPECT_FALSE(
			InventoryOperations::is_within_weight_limit(
				*weighing(1),
				carrier,
				*ctx.dataManager))
			<< "a creature already over its limit in worn gear could still fill its pack";
	}

	// Pack and body add up. Half the limit worn and an empty pack leaves room
	// for the other half exactly, and for nothing past it.
	TEST_F(CarryWeightTest, ThePackAndTheBodyAreOneLoad)
	{
		carrier.set_body_plan(mock.body_plans.get("humanoid"));
		const int limit =
			InventoryOperations::get_max_weight(carrier, *ctx.dataManager);
		const int worn = limit / 2;
		carrier.wear(weighing(worn), EquipmentSlot::BODY);

		EXPECT_TRUE(
			InventoryOperations::is_within_weight_limit(
				*weighing(limit - worn),
				carrier,
				*ctx.dataManager));
		EXPECT_FALSE(
			InventoryOperations::is_within_weight_limit(
				*weighing(limit - worn + 1),
				carrier,
				*ctx.dataManager))
			<< "the worn half of the load did not count";
	}

	// Saving a game takes nothing off the one who carries.
	TEST_F(CarryWeightTest, TheLoadIsTheSameAfterASave)
	{
		constexpr int WORN = 50;
		constexpr int PACKED = 4;
		carrier.set_body_plan(mock.body_plans.get("humanoid"));
		carrier.set_creature_class(CreatureClass::FIGHTER);
		const int emptyHanded = InventoryOperations::get_total_weight(carrier);
		carrier.wear(weighing(WORN), EquipmentSlot::BODY);
		ASSERT_TRUE(
			InventoryOperations::add_item(
				carrier.inventoryData,
				weighing(PACKED))
				.has_value());

		nlohmann::json record;
		carrier.save(record);
		Creature loaded{
			Vector2D{ 0, 0 },
			ActorData{ TileRef{}, "loaded", ColorPairId::WHITE_BLACK },
		};
		loaded.load(record);

		ASSERT_EQ(loaded.equippedItems.size(), 1u);
		ASSERT_EQ(loaded.inventoryData.items.size(), 1u);
		EXPECT_EQ(
			InventoryOperations::get_total_weight(loaded),
			emptyHanded + WORN + PACKED);
	}

	// A character's clothes weigh five pounds. The game has no clothing item,
	// so the allowance is the load a character starts from rather than
	// something in a slot.
	TEST_F(CarryWeightTest, ACharacterCarriesFivePoundsOfClothing)
	{
		carrier.set_creature_class(CreatureClass::ROGUE);

		EXPECT_EQ(InventoryOperations::get_total_weight(carrier), 5)
			<< "an empty character still wears clothes";

		ASSERT_TRUE(
			InventoryOperations::add_item(carrier.inventoryData, weighing(10))
				.has_value());

		EXPECT_EQ(InventoryOperations::get_total_weight(carrier), 15);
	}

	// The clothing allowance is a character's. A monster's load is what it
	// carries.
	TEST_F(CarryWeightTest, AMonsterWearsNoClothing)
	{
		carrier.set_creature_class(CreatureClass::MONSTER);

		EXPECT_EQ(InventoryOperations::get_total_weight(carrier), 0);

		ASSERT_TRUE(
			InventoryOperations::add_item(carrier.inventoryData, weighing(10))
				.has_value());

		EXPECT_EQ(InventoryOperations::get_total_weight(carrier), 10);
	}

	// The allowance is part of the load, so it counts against the limit like
	// any other five pounds: a character has five fewer to spend than a
	// creature of equal Strength.
	TEST_F(CarryWeightTest, TheClothingAllowanceCountsAgainstTheLimit)
	{
		carrier.set_creature_class(CreatureClass::CLERIC);
		const int limit =
			InventoryOperations::get_max_weight(carrier, *ctx.dataManager);

		EXPECT_TRUE(
			InventoryOperations::is_within_weight_limit(
				*weighing(limit - 5),
				carrier,
				*ctx.dataManager));
		EXPECT_FALSE(
			InventoryOperations::is_within_weight_limit(
				*weighing(limit - 4),
				carrier,
				*ctx.dataManager));
	}

	// A thousand coins weigh one pound. A monster carries them here so the
	// clothing allowance is not in the sum.
	TEST_F(CarryWeightTest, AThousandCoinsWeighOnePound)
	{
		carrier.set_creature_class(CreatureClass::MONSTER);

		carrier.set_gold(999);
		EXPECT_EQ(InventoryOperations::get_total_weight(carrier), 0)
			<< "a purse under a thousand is pocket change";

		carrier.set_gold(1000);
		EXPECT_EQ(InventoryOperations::get_total_weight(carrier), 1);

		carrier.set_gold(2999);
		EXPECT_EQ(InventoryOperations::get_total_weight(carrier), 2)
			<< "the part-thousand must not round up";
	}

	// The purse is carried, so it takes room from the pack like any other load.
	// At Strength 10 the limit is 110 pounds and ten thousand coins spend ten
	// of them.
	TEST_F(CarryWeightTest, APurseTakesRoomFromThePack)
	{
		carrier.set_creature_class(CreatureClass::MONSTER);
		const int limit =
			InventoryOperations::get_max_weight(carrier, *ctx.dataManager);
		carrier.set_gold(10000);

		EXPECT_TRUE(
			InventoryOperations::is_within_weight_limit(
				*weighing(limit - 10),
				carrier,
				*ctx.dataManager));
		EXPECT_FALSE(
			InventoryOperations::is_within_weight_limit(
				*weighing(limit - 9),
				carrier,
				*ctx.dataManager))
			<< "ten pounds of coin left the whole limit free";
	}

	// Coin alone can overload a carrier, which is the whole point of giving it
	// a weight: a hoard is something to make a decision about rather than a
	// number on a panel.
	TEST_F(CarryWeightTest, EnoughCoinOverloadsACarrierOnItsOwn)
	{
		carrier.set_creature_class(CreatureClass::MONSTER);
		const int limit =
			InventoryOperations::get_max_weight(carrier, *ctx.dataManager);
		carrier.set_gold((limit + 1) * 1000);

		EXPECT_TRUE(
			InventoryOperations::is_overloaded(carrier, *ctx.dataManager))
			<< "a purse heavier than its carrier can lift weighed nothing";
	}

	// The purse joins the pack, the body and the clothing allowance in one
	// total.
	TEST_F(CarryWeightTest, ThePurseIsPartOfACharactersOneLoad)
	{
		carrier.set_creature_class(CreatureClass::ROGUE);
		carrier.set_gold(3000);
		ASSERT_TRUE(
			InventoryOperations::add_item(carrier.inventoryData, weighing(10))
				.has_value());

		// Five pounds of clothing, ten in the pack, three of coin.
		EXPECT_EQ(InventoryOperations::get_total_weight(carrier), 18);
	}

} // namespace CppRL
