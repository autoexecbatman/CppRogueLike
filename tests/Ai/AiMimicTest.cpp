// file: AiMimicTest.cpp
// Verifies AiMimic serialization correctness after the MIMIC AiType fix.
// Previously AiMimic::save() wrote AiType::MONSTER (0) via AiMonster::save(),
// causing loaded mimics to reconstruct as plain AiMonster and lose all state.
//
// Also what a revealed mimic eats: ordinary items, and never a quest item,
// because a run whose amulet was eaten can no longer be won.
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "src/Ai.h"
#include "src/AiMimic.h"
#include "src/ArmorClass.h"
#include "src/Creature.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/HealthPool.h"
#include "src/InventoryOperations.h"
#include "src/ItemClassification.h"
#include "src/ItemCreator.h"
#include "src/ItemRegistry.h"
#include "src/MonsterCreator.h"
#include "src/MonsterRegistry.h"
#include "src/Player.h"
#include "src/TileType.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	TEST(AiMimicTest, Save_WritesMimicType_NotMonsterType)
	{
		AiMimic mimic;
		nlohmann::json j;
		mimic.save(j);

		ASSERT_TRUE(j.contains("type")) << "save() must write a type field";
		// The save names the Ai, and a mimic must not be saved as a plain
		// monster.
		EXPECT_EQ(j["type"], "mimic");
	}

	TEST(AiMimicTest, Save_PreservesIsDisguisedState)
	{
		AiMimic mimic;
		nlohmann::json j;
		mimic.save(j);

		ASSERT_TRUE(j.contains("isDisguised"));
		EXPECT_EQ(j["isDisguised"], true)
			<< "freshly constructed mimic starts disguised";
	}

	TEST(AiMimicTest, SaveLoad_RoundTrip_PreservesType)
	{
		AiMimic original;
		nlohmann::json j;
		original.save(j);

		// Reconstruct via Ai::create -- must yield AiMimic, not AiMonster.
		auto loaded = Ai::create(j);
		ASSERT_NE(loaded, nullptr);

		// Verify the round-trip preserves type by saving again and checking.
		nlohmann::json j2;
		loaded->save(j2);
		EXPECT_EQ(j2["type"], "mimic") << "loaded AI must still be a mimic";
	}

	// Every quest item lies beside a mimic, with one ration laid last. The
	// ration is eaten, which proves the mimic was eating, and the rest stay.
	TEST(AiMimicTest, AMimicEatsTheRationAndLeavesEveryQuestItem)
	{
		MockGameContext mock{};
		mock.dice.set_test_mode(false);
		mock.player = std::make_unique<Player>(Vector2D{ 10, 10 });
		mock.player->experienceReward = std::make_unique<ExperienceReward>(0);
		mock.player->armorClass = std::make_unique<ArmorClass>(10);
		mock.player->healthPool = std::make_unique<HealthPool>(1000);
		GameContext ctx = mock.to_game_context();
		mock.map.init_tiles();
		for (int row = 8; row <= 12; ++row)
		{
			for (int col = 8; col <= 14; ++col)
			{
				mock.map.set_tile(Vector2D{ col, row }, TileType::FLOOR);
			}
		}
		mock.creatures.push_back(
			MonsterCreator::create(Vector2D{ 11, 10 }, MonsterId::MIMIC, ctx));
		Creature& mimic = *mock.creatures.back();

		const Vector2D besideTheMimic{ 12, 10 };
		std::vector<std::string> questKeys{};
		for (const std::string& key : mock.itemRegistry.get_all_keys())
		{
			if (ItemClassificationUtils::is_quest_item(
					mock.itemRegistry.get_params(key).itemClass))
			{
				questKeys.push_back(key);
			}
		}
		EXPECT_TRUE(std::ranges::contains(questKeys, "amulet_of_yendor"));
		EXPECT_TRUE(std::ranges::contains(questKeys, "dungeon_key"));

		std::vector<std::string> laidKeys = questKeys;
		laidKeys.push_back("food_ration");
		for (const std::string& key : laidKeys)
		{
			InventoryOperations::add_item(
				mock.inventory,
				ItemCreator::create(key, besideTheMimic, ctx));
		}

		// Enough turns for a mimic to eat everything laid here.
		for (int turn = 0; turn < 12; ++turn)
		{
			mock.game_state.advance_clock(1000);
			mimic.ai->update(mimic, ctx);
		}

		const auto is_on_the_floor = [&mock](std::string_view key) -> bool
		{
			return std::ranges::any_of(
				mock.inventory.items,
				[key](const auto& item) { return item->itemKey == key; });
		};
		EXPECT_FALSE(is_on_the_floor("food_ration"))
			<< "the mimic ate nothing, so the case measures nothing";
		for (const std::string& key : questKeys)
		{
			EXPECT_TRUE(is_on_the_floor(key)) << "the mimic ate " << key;
		}
	}

} // namespace CppRL
