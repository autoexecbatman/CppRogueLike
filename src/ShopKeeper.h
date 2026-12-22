#pragma once

#include <memory>
#include <string>

#include <nlohmann/json_fwd.hpp>

#include "InventoryData.h"

namespace CppRL
{

	struct GameContext;

	enum class ShopType
	{
		WEAPON_SHOP,
		ARMOR_SHOP,
		GENERAL_STORE,
		POTION_SHOP,
		SCROLL_SHOP,
		ADVENTURING_GEAR
	};

	enum class ShopQuality
	{
		POOR, // 70% base price
		AVERAGE, // 100% base price
		GOOD, // 130% base price
		EXCELLENT // 160% base price
	};

	// Forward declarations
	struct GameContext;
	class Item;
	class RandomDice;
	class Creature;

	// Move-only through shopInventory, so it declares no copy or move.
	class ShopKeeper
	{
	private:
		ShopType shopType{ ShopType::GENERAL_STORE };
		ShopQuality shopQuality{ ShopQuality::AVERAGE };
		std::string shopName{};
		// The shop's goods. Its own stock, so it keeps a pack's limit: full
		// shelves refuse a sale.
		CreatureInventory shopInventory{ 50 };
		int markupPercent{ 120 }; // Buy price percentage
		int sellbackPercent{ 60 }; // Sell price percentage

		void generate_shop_name(RandomDice& dice);

		// Random item generation methods
		std::unique_ptr<Item> generate_random_item_by_type(
			int dungeonLevel,
			GameContext& ctx);
		std::unique_ptr<Item> generate_random_weapon(
			int dungeonLevel,
			GameContext& ctx);
		std::unique_ptr<Item> generate_random_armor(
			int dungeonLevel,
			GameContext& ctx);
		std::unique_ptr<Item> generate_random_potion(
			int dungeonLevel,
			GameContext& ctx);
		std::unique_ptr<Item> generate_random_scroll(
			int dungeonLevel,
			GameContext& ctx);
		std::unique_ptr<Item> generate_random_misc_item(
			int dungeonLevel,
			GameContext& ctx);

	public:
		ShopKeeper(ShopType type, ShopQuality quality, RandomDice& dice);
		ShopKeeper() = default;

		void load(const nlohmann::json& source);
		void save(nlohmann::json& output) const;

		// Factory method for deserialization
		static std::unique_ptr<ShopKeeper> create(const nlohmann::json& source);

		// Accessors
		ShopType get_shop_type() const noexcept { return shopType; }

		ShopQuality get_shop_quality() const noexcept { return shopQuality; }

		const std::string& get_shop_name() const noexcept { return shopName; }

		CreatureInventory& get_shop_inventory() noexcept
		{
			return shopInventory;
		}

		const CreatureInventory& get_shop_inventory() const noexcept
		{
			return shopInventory;
		}

		int get_markup_percent() const noexcept { return markupPercent; }

		void set_markup_percent(int value) noexcept { markupPercent = value; }

		int get_sellback_percent() const noexcept { return sellbackPercent; }

		void set_sellback_percent(int value) noexcept
		{
			sellbackPercent = value;
		}

		// Trading operations
		int get_buy_price(const Item& item) const;
		int get_sell_price(const Item& item) const;

		// Whether the shop buys this kind of item at all. It refuses a quest
		// item, whatever its price.
		//
		// Example:
		//   shop.will_buy(potion);       // -> true
		//   shop.will_buy(dungeonKey);   // -> false
		bool will_buy(const Item& item) const noexcept;

		// Inventory management Stocks the shop with three to seven items
		// eligible at the given dungeon level, replacing whatever it held. The
		// level is the one the shop was placed at; nothing here reads it from
		// the context.
		void generate_initial_inventory(int dungeonLevel, GameContext& ctx);

		// Transaction handling Moves an item off these shelves into the buyer's
		// pack, the price going to the owner - the shopkeeper creature, whose
		// purse is the shop's. The item itself moves, so everything about it
		// survives. Refuses, moving nothing, when the buyer cannot pay or the
		// pack is full. Answers whether the purchase happened.
		//
		// Example:
		//   shop.process_player_purchase(ctx, sword, player, shopkeeper);
		//   // -> true, sword in pack
		//   shop.process_player_purchase(ctx, sword, brokePlayer, shopkeeper);
		//   // -> false
		bool process_player_purchase(
			GameContext& ctx,
			Item& item,
			Creature& buyer,
			Creature& owner);
		// Buys an item from the seller's pack onto these shelves, paid for by
		// the owner - the shopkeeper creature, whose purse is the shop's.
		// Refuses, moving nothing, when the item is one the shop will not buy,
		// the shelves are full or the owner cannot pay. Answers whether the
		// sale happened.
		//
		// Example:
		//   shop.process_player_sale(ctx, potion, player, shopkeeper);
		//   // -> true, potion shelved
		//   shop.process_player_sale(ctx, potion, player, brokeKeeper);
		//   // -> false, nothing moved
		bool process_player_sale(
			GameContext& ctx,
			Item& item,
			Creature& seller,
			Creature& owner);

		// Static utility function for creating random shopkeepers
	};

} // namespace CppRL
