#pragma once

#include <memory>
#include <string_view>

namespace CppRL
{

	// file: ItemCreator.h
	//
	// Builds items from their parameters: gives each the behaviour its type
	// names, its value, its carry weight and its tile. The parameters come from
	// ctx.itemRegistry and the tile from ctx.contentRegistry.
	//
	// Usage:
	//
	//   auto sword = ItemCreator::create("long_sword", position, ctx);
	//   // throws std::out_of_range for an unknown key
	//   auto pile = ItemCreator::create_with_gold_amount(position, 40, ctx);
	//   // worth 40
	//   ItemEnhancement sharp{};
	//   sharp.prefix = PrefixType::SHARP;
	//   sharp.apply_enhancement_effects(); // without this, only a name
	//   auto sharpSword = ItemCreator::create_with_enhancement(
	//       "long_sword",
	//       position,
	//       sharp,
	//       ctx);
	//   // 1d8+1 damage, worth 22
	//   auto potion = ItemCreator::create_random_of_category(
	//       "potion",
	//       position,
	//       ctx,
	//       1);
	//   // nullptr if none can appear

	class Item;
	struct ItemEnhancement;
	struct Vector2D;
	struct GameContext;

	namespace ItemCreator
	{
		// The item a key names, at pos. Throws std::out_of_range if the key is
		// unknown.
		[[nodiscard]] std::unique_ptr<Item> create(
			std::string_view key,
			Vector2D pos,
			GameContext& ctx);

		// A pile of gold at pos, paying and worth goldAmount. Throws if the
		// registry has no gold_coin.
		[[nodiscard]] std::unique_ptr<Item> create_with_gold_amount(
			Vector2D pos,
			int goldAmount,
			GameContext& ctx);

		// The item a key names, at pos, with an enhancement put on as it
		// stands: one whose effects were never applied gives only a name.
		[[nodiscard]] std::unique_ptr<Item> create_with_enhancement(
			std::string_view key,
			Vector2D pos,
			const ItemEnhancement& enhancement,
			GameContext& ctx);

		// One item of a category drawn by spawn weight at dungeonLevel, or
		// nullptr when none of the category can appear there.
		[[nodiscard]] std::unique_ptr<Item> create_random_of_category(
			std::string_view category,
			Vector2D pos,
			GameContext& ctx,
			int dungeonLevel);
	} // namespace ItemCreator

} // namespace CppRL
