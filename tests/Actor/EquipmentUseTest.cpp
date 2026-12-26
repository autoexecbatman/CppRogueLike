// Checks that using a piece of equipment which cannot be put on or taken off does nothing
// and costs nothing.
//
// What it is for. Using a ring, helm, weapon or shield from the inventory
// toggles it on or off; the return value says whether a turn was spent. A
// cursed item stays on (Creature::unequip_item), so using a worn one again
// leaves it worn and spends no turn. An item whose slot a cursed one holds
// stays in the pack and spends no turn either.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=EquipmentUseTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "src/Actor.h"
#include "src/ArmorClass.h"
#include "src/EquipmentSlot.h"
#include "src/ExperienceReward.h"
#include "src/Game.h"
#include "src/HealthPool.h"
#include "src/InventoryOperations.h"
#include "src/Item.h"
#include "src/ItemCreator.h"
#include "src/ItemEnhancements.h"
#include "src/ItemIdentification.h"
#include "src/LogMessage.h"
#include "src/Paths.h"
#include "src/Pickable.h"
#include "src/Player.h"
#include "tests/mocks/TestDice.h"

namespace CppRL
{

	namespace
	{
		// A worn item, and one that wants the same slot.
		struct Contest
		{
			std::string_view worn;
			std::string_view newcomer;
			EquipmentSlot slot;
		};

		constexpr std::array CONTESTS{
			Contest{ "dagger", "long_sword", EquipmentSlot::RIGHT_HAND },
			Contest{
				"small_shield",
				"medium_shield",
				EquipmentSlot::LEFT_HAND,
			},
			Contest{ "leather_armor", "chain_mail", EquipmentSlot::BODY },
			Contest{
				"amulet_of_wisdom",
				"amulet_of_wisdom",
				EquipmentSlot::NECK,
			},
		};
	} // namespace

	class EquipmentUseTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			game.dataManager.load_all_data(game.messageSystem);
			game.tileConfig.load(Paths::TILE_CONFIG);
			game.itemRegistry.load(Paths::ITEMS);

			player->experienceReward = std::make_unique<ExperienceReward>(0);
			player->healthPool = std::make_unique<HealthPool>(20);
			player->armorClass = std::make_unique<ArmorClass>(10);
			player->set_strength(16);
			player->set_dexterity(10);

			ctx = game.context();
			ctx.playerOwner = &player;
		}

		// Puts an item from the data into the pack.
		Item& carry(std::string_view key)
		{
			auto item = ItemCreator::create(key, player->position, ctx);
			Item* carried = item.get();
			const auto added = InventoryOperations::add_item_to_inventory(
				player->inventoryData,
				std::move(item),
				*player,
				*ctx.dataManager);
			EXPECT_TRUE(added.has_value()) << key << " did not fit the pack";
			return *carried;
		}

		// Puts an item from the data on through the inventory screen's path.
		Item& wear(std::string_view key, EquipmentSlot slot)
		{
			Item& item = carry(key);
			use_item(*item.behavior, item, *player, ctx);
			EXPECT_EQ(player->get_equipped_item(slot), &item)
				<< key << " was not put on";
			return item;
		}

		// The same, and then curses it.
		Item& wear_cursed(std::string_view key, EquipmentSlot slot)
		{
			Item& item = wear(key, slot);
			item.enhancement.blessing = BlessingStatus::CURSED;
			return item;
		}

		// Tries to put a carried item on and checks that the cursed one in its
		// way kept it in the pack, at no cost, and was named.
		void expect_kept_out(Item& newcomer, const Item& cursed)
		{
			const std::string key = newcomer.itemKey;
			const size_t worn = player->equippedItems.size();

			EXPECT_FALSE(use_item(*newcomer.behavior, newcomer, *player, ctx))
				<< key << ": a refused item spent a turn";

			EXPECT_EQ(player->equippedItems.size(), worn)
				<< key << ": what is worn changed";
			EXPECT_TRUE(pack_holds(newcomer)) << key << " left the pack";
			EXPECT_EQ(
				last_message(),
				std::format(
					"The {} is cursed and cannot be removed!",
					cursed.get_name()));
		}

		// The last finished message, its parts joined.
		std::string last_message() const
		{
			std::string text{};
			const size_t last =
				game.messageSystem.get_stored_message_count() - 1;
			for (
				const LogMessage& part :
				game.messageSystem.get_attack_message_at(last))
			{
				text += part.text;
			}
			return text;
		}

		// Whether the pack holds this item.
		bool pack_holds(const Item& item) const
		{
			auto is_the_item = [&item](const std::unique_ptr<Item>& packed)
			{
				return packed.get() == &item;
			};
			return std::ranges::any_of(
				player->inventoryData.items,
				is_the_item);
		}

		// Uses a worn cursed item again and checks that nothing happened.
		void expect_nothing_happens(Item& item, EquipmentSlot slot)
		{
			EXPECT_FALSE(use_item(*item.behavior, item, *player, ctx))
				<< item.actorData.name << ": a failed removal spent a turn";
			EXPECT_EQ(player->get_equipped_item(slot), &item)
				<< item.actorData.name << " came off";
		}

		Game game{ TEST_DICE_SEED };
		GameContext ctx;
		std::unique_ptr<Player> player{ std::make_unique<Player>(
			Vector2D{ 0, 0 }) };
	};

	TEST_F(EquipmentUseTest, ACursedRingThatWillNotComeOffCostsNothing)
	{
		Item& ring =
			wear_cursed("ring_of_protection_plus_1", EquipmentSlot::RIGHT_RING);

		expect_nothing_happens(ring, EquipmentSlot::RIGHT_RING);
	}

	TEST_F(EquipmentUseTest, ACursedHelmThatWillNotComeOffCostsNothing)
	{
		Item& helm = wear_cursed("helm_of_telepathy", EquipmentSlot::HEAD);

		expect_nothing_happens(helm, EquipmentSlot::HEAD);
	}

	TEST_F(EquipmentUseTest, ACursedWeaponThatWillNotComeOffCostsNothing)
	{
		Item& club = wear_cursed("club", EquipmentSlot::RIGHT_HAND);

		expect_nothing_happens(club, EquipmentSlot::RIGHT_HAND);
	}

	TEST_F(EquipmentUseTest, ACursedShieldThatWillNotComeOffCostsNothing)
	{
		Item& shield = wear_cursed("small_shield", EquipmentSlot::LEFT_HAND);

		expect_nothing_happens(shield, EquipmentSlot::LEFT_HAND);
	}

	// An item taken off goes back to the pack and leaves its slot empty;
	// whether it is worn is the wearer's slot, so nothing on the item has to be
	// cleared.
	TEST_F(EquipmentUseTest, AnItemTakenOffGoesBackToThePackAndLeavesItsSlot)
	{
		Item& armor = wear("leather_armor", EquipmentSlot::BODY);

		ASSERT_FALSE(pack_holds(armor))
			<< "a worn item is owned by its slot, not by the pack";

		ASSERT_TRUE(player->unequip_item(EquipmentSlot::BODY, ctx));

		EXPECT_TRUE(pack_holds(armor)) << "it did not come back to the pack";
		EXPECT_EQ(player->get_equipped_item(EquipmentSlot::BODY), nullptr)
			<< "the slot still holds what was taken off";
	}

	// A cursed item keeps its slot, and what would take it stays in the pack.
	TEST_F(EquipmentUseTest, ACursedItemKeepsItsSlot)
	{
		for (const Contest& contest : CONTESTS)
		{
			const Item& cursed = wear_cursed(contest.worn, contest.slot);
			Item& newcomer = carry(contest.newcomer);

			expect_kept_out(newcomer, cursed);

			EXPECT_EQ(player->get_equipped_item(contest.slot), &cursed)
				<< contest.worn << " lost its slot";
		}
	}

	// Both hands are asked before either is emptied: the ordinary sword stays
	// in the right one while the cursed shield holds the left.
	TEST_F(EquipmentUseTest, ACursedShieldKeepsATwoHandedSwordOut)
	{
		const Item& sword = wear("long_sword", EquipmentSlot::RIGHT_HAND);
		const Item& shield =
			wear_cursed("small_shield", EquipmentSlot::LEFT_HAND);
		Item& greatSword = carry("two_handed_sword");

		expect_kept_out(greatSword, shield);

		EXPECT_EQ(player->get_equipped_item(EquipmentSlot::RIGHT_HAND), &sword);
		EXPECT_EQ(player->get_equipped_item(EquipmentSlot::LEFT_HAND), &shield);
	}

	TEST_F(EquipmentUseTest, ATwoHandedSwordTakesTheSlotsOfOrdinaryItems)
	{
		const Item& sword = wear("long_sword", EquipmentSlot::RIGHT_HAND);
		const Item& shield = wear("small_shield", EquipmentSlot::LEFT_HAND);

		wear("two_handed_sword", EquipmentSlot::RIGHT_HAND);

		EXPECT_EQ(player->get_equipped_item(EquipmentSlot::LEFT_HAND), nullptr);
		EXPECT_EQ(player->equippedItems.size(), 1u);
		EXPECT_TRUE(pack_holds(sword));
		EXPECT_TRUE(pack_holds(shield));
	}

} // namespace CppRL
