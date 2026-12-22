#include <algorithm>
#include <cassert>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "Colors.h"
#include "GameContext.h"
#include "InventoryData.h"
#include "InventoryOperations.h"
#include "Item.h"
#include "ItemClassification.h"
#include "ItemCreator.h"
#include "ItemEnhancements.h"
#include "MessageSystem.h"
#include "Player.h"
#include "RandomDice.h"
#include "SavedEnum.h"
#include "ShopKeeper.h"
#include "Vector2D.h"

namespace CppRL
{

	using namespace InventoryOperations;

	ShopKeeper::ShopKeeper(
		ShopType type,
		ShopQuality quality,
		RandomDice& dice) :
		shopType(type),
		shopQuality(quality)
	{
		// Set pricing based on quality
		switch (quality)
		{
		case ShopQuality::POOR:
		{
			markupPercent = 110;
			sellbackPercent = 50;
			break;
		}
		case ShopQuality::AVERAGE:
		{
			markupPercent = 120;
			sellbackPercent = 60;
			break;
		}
		case ShopQuality::GOOD:
		{
			markupPercent = 130;
			sellbackPercent = 70;
			break;
		}
		case ShopQuality::EXCELLENT:
		{
			markupPercent = 150;
			sellbackPercent = 80;
			break;
		}
		}

		generate_shop_name(dice);
		// Note: generate_initial_inventory(ctx) must be called separately after
		// construction
	}

	int ShopKeeper::get_buy_price(const Item& item) const
	{
		int base_price = item.get_value() > 0 ? item.get_value() : 10;
		return (base_price * markupPercent) / 100;
	}

	int ShopKeeper::get_sell_price(const Item& item) const
	{
		int base_price = item.get_value() > 0 ? item.get_value() : 10;
		return (base_price * sellbackPercent) / 100;
	}

	void ShopKeeper::generate_initial_inventory(
		int dungeonLevel,
		GameContext& ctx)
	{
		assert(
			ctx.dice &&
			"ShopKeeper::generate_initial_inventory: called without dice");

		shopInventory.items.clear();

		// Generate 3-7 random items based on shop type
		int item_count = ctx.dice->roll(3, 7);

		for (int itemIndex = 0; itemIndex < item_count; itemIndex++)
		{
			std::unique_ptr<Item> item =
				generate_random_item_by_type(dungeonLevel, ctx);
			if (item)
			{
				// At most seven items into fifty slots, so stocking cannot
				// overflow.
				[[maybe_unused]] const auto stocked =
					add_item(shopInventory, std::move(item));
				assert(
					stocked.has_value() &&
					"ShopKeeper::generate_initial_inventory: stocking overflowed the shelves");
			}
		}
	}

	std::unique_ptr<Item> ShopKeeper::generate_random_item_by_type(
		int dungeonLevel,
		GameContext& ctx)
	{
		assert(
			ctx.dice &&
			"ShopKeeper::generate_random_item_by_type: called without dice");

		switch (shopType)
		{
		case ShopType::WEAPON_SHOP:
		{
			return generate_random_weapon(dungeonLevel, ctx);
		}
		case ShopType::ARMOR_SHOP:
		{
			return generate_random_armor(dungeonLevel, ctx);
		}
		case ShopType::POTION_SHOP:
		{
			return generate_random_potion(dungeonLevel, ctx);
		}
		case ShopType::SCROLL_SHOP:
		{
			return generate_random_scroll(dungeonLevel, ctx);
		}
		case ShopType::GENERAL_STORE:
		{
			switch (ctx.dice->roll(0, 3))
			{
			case 0:
			{
				return generate_random_weapon(dungeonLevel, ctx);
			}
			case 1:
			{
				return generate_random_armor(dungeonLevel, ctx);
			}
			case 2:
			{
				return generate_random_potion(dungeonLevel, ctx);
			}
			case 3:
			{
				return generate_random_scroll(dungeonLevel, ctx);
			}
			}
			break;
		}
		default:
		{
			return generate_random_misc_item(dungeonLevel, ctx);
		}
		}
		return nullptr;
	}

	std::unique_ptr<Item> ShopKeeper::generate_random_weapon(
		int dungeonLevel,
		GameContext& ctx)
	{
		assert(
			ctx.dice &&
			"ShopKeeper::generate_random_weapon: called without dice");

		auto item = ItemCreator::create_random_of_category(
			"weapon",
			{ 0, 0 },
			ctx,
			dungeonLevel);

		if (item && ctx.dice->roll(1, 100) <= 40)
		{
			item->generate_random_enhancement(
				MagicalPrefixes::ALLOWED,
				*ctx.dice);
		}

		return item;
	}

	std::unique_ptr<Item> ShopKeeper::generate_random_armor(
		int dungeonLevel,
		GameContext& ctx)
	{
		assert(
			ctx.dice &&
			"ShopKeeper::generate_random_armor: called without dice");

		auto item = ItemCreator::create_random_of_category(
			"armor",
			{ 0, 0 },
			ctx,
			dungeonLevel);

		if (item && ctx.dice->roll(1, 100) <= 35)
		{
			item->generate_random_enhancement(
				MagicalPrefixes::ALLOWED,
				*ctx.dice);
		}

		return item;
	}

	std::unique_ptr<Item> ShopKeeper::generate_random_potion(
		int dungeonLevel,
		GameContext& ctx)
	{
		return ItemCreator::create_random_of_category(
			"potion",
			{ 0, 0 },
			ctx,
			dungeonLevel);
	}

	std::unique_ptr<Item> ShopKeeper::generate_random_scroll(
		int dungeonLevel,
		GameContext& ctx)
	{
		return ItemCreator::create_random_of_category(
			"scroll",
			{ 0, 0 },
			ctx,
			dungeonLevel);
	}

	std::unique_ptr<Item> ShopKeeper::generate_random_misc_item(
		int dungeonLevel,
		GameContext& ctx)
	{
		assert(
			ctx.dice &&
			"ShopKeeper::generate_random_misc_item: called without dice");

		Vector2D shop_pos{ 0, 0 };

		std::unique_ptr<Item> item;
		const int category = ctx.dice->roll(0, 3);
		switch (category)
		{
		case 0:
		{
			item = ItemCreator::create_random_of_category(
				"weapon",
				shop_pos,
				ctx,
				dungeonLevel);
			break;
		}
		case 1:
		{
			item = ItemCreator::create_random_of_category(
				"armor",
				shop_pos,
				ctx,
				dungeonLevel);
			break;
		}
		case 2:
		{
			item = ItemCreator::create_random_of_category(
				"potion",
				shop_pos,
				ctx,
				dungeonLevel);
			break;
		}
		case 3:
		{
			item = ItemCreator::create("food_ration", shop_pos, ctx);
			break;
		}
		}

		// Apply price variation (+-5)
		item->set_value(std::max(1, item->get_value() + ctx.dice->roll(-5, 5)));

		// 15% chance for enhancement (only for equipment)
		if (item->is_weapon() || item->is_armor())
		{
			if (ctx.dice->roll(1, 100) <= 15)
			{
				item->generate_random_enhancement(
					MagicalPrefixes::EXCLUDED,
					*ctx.dice);
			}
		}

		return item;
	}

	bool ShopKeeper::process_player_purchase(
		GameContext& ctx,
		Item& item,
		Creature& buyer,
		Creature& owner)
	{
		assert(
			ctx.dataManager &&
			"ShopKeeper::process_player_purchase: called without a dataManager");

		const int price = get_buy_price(item);

		// Both refusals come before anything moves, so a refused purchase
		// leaves the shelf, the pack and both purses as they were.
		if (buyer.get_gold() < price)
		{
			ctx.messageSystem->message(
				ColorPairId::WHITE_RED,
				"You don't have enough gold!",
				MessageCompletion::FINISHED);
			return false;
		}
		if (is_inventory_full(buyer.inventoryData))
		{
			ctx.messageSystem->message(
				ColorPairId::WHITE_RED,
				"Your inventory is full!",
				MessageCompletion::FINISHED);
			return false;
		}
		if (!is_within_weight_limit(item, buyer, *ctx.dataManager))
		{
			ctx.messageSystem->message(
				ColorPairId::WHITE_RED,
				"Too heavy to carry.",
				MessageCompletion::FINISHED);
			return false;
		}

		// The buy menu offers only what is on these shelves, so the item is
		// always found.
		auto taken = remove_item(shopInventory, item);
		assert(
			taken.has_value() &&
			"process_player_purchase called with an item not on the shelves");

		// The item itself moves, key and enhancement with it; room and weight
		// were checked above, so the add cannot fail.
		[[maybe_unused]] const auto handedOver = add_item_to_inventory(
			buyer.inventoryData,
			std::move(*taken),
			buyer,
			*ctx.dataManager);
		assert(
			handedOver.has_value() &&
			"ShopKeeper::process_player_purchase: the buyer's pack refused an item checked to fit");

		buyer.adjust_gold(-price);
		owner.adjust_gold(price);

		ctx.messageSystem->append_message_part(
			ColorPairId::WHITE_BLACK,
			"You bought ");
		// Use enhanced name
		ctx.messageSystem->append_message_part(
			ColorPairId::YELLOW_BLACK,
			item.get_name());
		ctx.messageSystem->append_message_part(
			ColorPairId::WHITE_BLACK,
			" for ");
		ctx.messageSystem->append_message_part(
			ColorPairId::YELLOW_BLACK,
			std::to_string(price));
		ctx.messageSystem->append_message_part(
			ColorPairId::WHITE_BLACK,
			" gold.");
		ctx.messageSystem->finalize_message();

		return true;
	}

	bool ShopKeeper::will_buy(const Item& item) const noexcept
	{
		return !ItemClassificationUtils::is_quest_item(item.itemClass);
	}

	bool ShopKeeper::process_player_sale(
		GameContext& ctx,
		Item& item,
		Creature& seller,
		Creature& owner)
	{
		const int price = get_sell_price(item);

		// Every refusal comes before anything moves, so a refused sale leaves
		// the pack, the shelves and both purses as they were.
		if (!will_buy(item))
		{
			ctx.messageSystem->message(
				ColorPairId::WHITE_RED,
				std::format("No shop will buy the {}.", item.get_name()),
				MessageCompletion::FINISHED);
			return false;
		}
		if (is_inventory_full(shopInventory))
		{
			ctx.messageSystem->message(
				ColorPairId::WHITE_RED,
				"Shopkeeper's inventory is full.",
				MessageCompletion::FINISHED);
			return false;
		}
		if (owner.get_gold() < price)
		{
			ctx.messageSystem->message(
				ColorPairId::WHITE_RED,
				"Shopkeeper does not have enough gold to buy the item.",
				MessageCompletion::FINISHED);
			return false;
		}

		// The sell menu offers only what is in the pack, so the item is always
		// found.
		auto removed = remove_item(seller.inventoryData, item);
		assert(
			removed.has_value() &&
			"process_player_sale called with an item the seller does not hold");

		// Room was checked above, so shelving cannot fail. The item lives on in
		// the shop, which keeps the reference valid for the message below.
		[[maybe_unused]] const auto shelved =
			add_item(shopInventory, std::move(*removed));
		assert(
			shelved.has_value() &&
			"ShopKeeper::process_player_sale: the shelves refused an item checked to fit");

		owner.adjust_gold(-price);
		seller.adjust_gold(price);

		ctx.messageSystem->append_message_part(
			ColorPairId::WHITE_BLACK,
			"You sold ");
		// Use enhanced name
		ctx.messageSystem->append_message_part(
			ColorPairId::YELLOW_BLACK,
			item.get_name());
		ctx.messageSystem->append_message_part(
			ColorPairId::WHITE_BLACK,
			" for ");
		ctx.messageSystem->append_message_part(
			ColorPairId::YELLOW_BLACK,
			std::to_string(price));
		ctx.messageSystem->append_message_part(
			ColorPairId::WHITE_BLACK,
			" gold.");
		ctx.messageSystem->finalize_message();

		return true;
	}

	void ShopKeeper::generate_shop_name(RandomDice& dice)
	{
		std::vector<std::string> weapon_names = {
			"The Sharp Edge",
			"Blades & Bludgeons",
			"Steel & Iron",
			"The Armory",
			"Warrior's Arsenal",
			"The Forge",
			"Sword & Shield",
			"Battle Ready",
		};

		std::vector<std::string> armor_names = {
			"Ironclad Armory",
			"Plate & Mail",
			"The Defender",
			"Armor & Protection",
			"Steel Defense",
			"Guardian's Gear",
			"The Shield Wall",
			"Heavy Metal",
		};

		std::vector<std::string> potion_names = {
			"Mystic Brews",
			"The Alchemy Shop",
			"Bubbling Cauldron",
			"Elixir Emporium",
			"Potion Master",
			"The Brew House",
			"Magical Mixtures",
			"Liquid Magic",
		};

		std::vector<std::string> scroll_names = {
			"Arcane Scrolls",
			"The Scriptorium",
			"Magical Manuscripts",
			"Spell Scrolls",
			"The Magic Word",
			"Enchanted Texts",
			"Scroll & Quill",
			"Ancient Writings",
		};

		std::vector<std::string> general_names = {
			"General Store",
			"The Trading Post",
			"Odds & Ends",
			"Everything Shop",
			"The Merchant's Den",
			"All Things",
			"Trade & Barter",
			"The Bazaar",
		};

		switch (shopType)
		{
		case ShopType::WEAPON_SHOP:
		{
			shopName = weapon_names[dice
					.roll(0, static_cast<int>(weapon_names.size()) - 1)];
			break;
		}
		case ShopType::ARMOR_SHOP:
		{
			shopName = armor_names[dice
					.roll(0, static_cast<int>(armor_names.size()) - 1)];
			break;
		}
		case ShopType::POTION_SHOP:
		{
			shopName = potion_names[dice
					.roll(0, static_cast<int>(potion_names.size()) - 1)];
			break;
		}
		case ShopType::SCROLL_SHOP:
		{
			shopName = scroll_names[dice
					.roll(0, static_cast<int>(scroll_names.size()) - 1)];
			break;
		}
		case ShopType::GENERAL_STORE:
		{
			shopName = general_names[dice
					.roll(0, static_cast<int>(general_names.size()) - 1)];
			break;
		}
		default:
		{
			shopName = "Shop";
			break;
		}
		}
	}

	void ShopKeeper::save(nlohmann::json& output) const
	{
		output["shop_type"] = static_cast<int>(shopType);
		output["shop_quality"] = static_cast<int>(shopQuality);
		output["shop_name"] = shopName;
		output["markup_percent"] = markupPercent;
		output["sellback_percent"] = sellbackPercent;

		// Save shop inventory
		nlohmann::json inventoryJson;
		save_inventory(shopInventory, inventoryJson);
		output["shop_inventory"] = inventoryJson;
	}

	namespace
	{
		// The ShopType a saved integer names, or nullopt for one no ShopType
		// has. The switch has no default, so a type added without a case here
		// is a compile error (C4062, -Wswitch).
		//
		// Example:
		//   shop_type_from(2);    // -> ShopType::GENERAL_STORE
		//   shop_type_from(6);    // -> nullopt
		std::optional<ShopType> shop_type_from(int saved)
		{
			const ShopType candidate = static_cast<ShopType>(saved);
			switch (candidate)
			{
			case ShopType::WEAPON_SHOP:
			case ShopType::ARMOR_SHOP:
			case ShopType::GENERAL_STORE:
			case ShopType::POTION_SHOP:
			case ShopType::SCROLL_SHOP:
			case ShopType::ADVENTURING_GEAR:
			{
				return candidate;
			}
			}
			return std::nullopt;
		}

		// The ShopQuality a saved integer names, or nullopt for one no quality
		// has. The switch has no default, so a quality added without a case
		// here is a compile error (C4062, -Wswitch).
		//
		// Example:
		//   shop_quality_from(1);    // -> ShopQuality::AVERAGE
		//   shop_quality_from(4);    // -> nullopt
		std::optional<ShopQuality> shop_quality_from(int saved)
		{
			const ShopQuality candidate = static_cast<ShopQuality>(saved);
			switch (candidate)
			{
			case ShopQuality::POOR:
			case ShopQuality::AVERAGE:
			case ShopQuality::GOOD:
			case ShopQuality::EXCELLENT:
			{
				return candidate;
			}
			}
			return std::nullopt;
		}
	} // namespace

	void ShopKeeper::load(const nlohmann::json& source)
	{
		shopType = saved_enum_field(
			source,
			"ShopKeeper::load",
			"shop_type",
			"ShopType",
			&shop_type_from);
		shopQuality = saved_enum_field(
			source,
			"ShopKeeper::load",
			"shop_quality",
			"ShopQuality",
			&shop_quality_from);
		shopName = source.at("shop_name").get<std::string>();
		markupPercent = source.at("markup_percent").get<int>();
		sellbackPercent = source.at("sellback_percent").get<int>();

		// Load shop inventory
		shopInventory = CreatureInventory(50);
		load_inventory(shopInventory, source.at("shop_inventory"));
	}

	std::unique_ptr<ShopKeeper> ShopKeeper::create(const nlohmann::json& source)
	{
		auto shopkeeper = std::make_unique<ShopKeeper>();
		shopkeeper->load(source);
		return shopkeeper;
	}

} // namespace CppRL
