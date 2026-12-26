#include <gtest/gtest.h>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "src/Creature.h"
#include "src/EquipmentSlot.h"
#include "src/ItemCreator.h"
#include "src/MonsterCreator.h"
#include "src/MonsterHitDice.h"
#include "src/MonsterRegistry.h"
#include "src/Vector2D.h"
#include "tests/mocks/BuildFromNewRecord.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	class MonsterCreatorTest : public ::testing::Test
	{
	protected:
		MockGameContext mock;
		GameContext ctx{};

		void SetUp() override { ctx = mock.to_game_context(); }
	};

	// A monster's level is its number of Hit Dice. This guards the
	// set_creature_level line in create, for a one-count record.
	TEST_F(MonsterCreatorTest, MonsterLevelEqualsHitDice)
	{
		const MonsterParams& params = mock.monsterRegistry.get_params("troll");
		GameContext ctx = mock.to_game_context();
		auto creature =
			MonsterCreator::create(Vector2D(0, 0), MonsterId::TROLL, ctx);

		ASSERT_NE(creature, nullptr);
		EXPECT_EQ(
			creature->get_creature_level(),
			highest_count(params.hitDice).count);
	}

	TEST_F(MonsterCreatorTest, WeakMonsterLevelIsAtLeastOne)
	{
		const MonsterParams& params = mock.monsterRegistry.get_params("goblin");
		GameContext ctx = mock.to_game_context();
		auto creature =
			MonsterCreator::create(Vector2D(0, 0), MonsterId::GOBLIN, ctx);

		ASSERT_NE(creature, nullptr);
		EXPECT_EQ(
			creature->get_creature_level(),
			highest_count(params.hitDice).count);
		EXPECT_GE(creature->get_creature_level(), 1);
	}

	// A monster's equipment is authored as an item key and a slot name, and
	// nothing makes the pair agree. The same rule the player equips by decides
	// it, and a mismatch is an authoring error: it names the monster and the
	// slot rather than arming the creature with something it cannot use.
	TEST_F(MonsterCreatorTest, EquipmentThatDoesNotFitItsSlotIsRefused)
	{
		MonsterParams params = mock.monsterRegistry.get_params("goblin");
		params.equipment.clear();
		params.equipment.push_back({ EquipmentSlot::MISSILE_WEAPON, "dagger" });

		EXPECT_THROW(
			[[maybe_unused]] const auto refused =
				build_from_new_record(params, ctx),
			std::runtime_error);
	}

	// One item to a slot, so a second sword for the same hand is a mistake in
	// the record.
	TEST_F(MonsterCreatorTest, TwoItemsForOneSlotAreRefused)
	{
		MonsterParams params = mock.monsterRegistry.get_params("goblin");
		params.equipment.clear();
		params.equipment.push_back({ EquipmentSlot::RIGHT_HAND, "dagger" });
		params.equipment.push_back({ EquipmentSlot::RIGHT_HAND, "club" });

		try
		{
			const auto goblin = build_from_new_record(params, ctx);
			FAIL() << "built, items worn: " << goblin->equippedItems.size();
		}
		catch (const std::runtime_error& refusal)
		{
			EXPECT_NE(
				std::string_view{ refusal.what() }.find(
					"cannot carry 'club' in the right_hand slot"),
				std::string_view::npos)
				<< refusal.what();
		}
	}

	// The equipment every monster is actually authored with fits the slot named
	// for it, so the rule refuses nothing the game ships.
	TEST_F(MonsterCreatorTest, EveryAuthoredMonsterArmsItself)
	{
		for (const std::string& key : mock.monsterRegistry.get_all_keys())
		{
			EXPECT_NO_THROW(
				[[maybe_unused]] const auto armed =
					MonsterCreator::create(Vector2D{ 0, 0 }, key, ctx))
				<< key;
		}
	}

	// Every record, the editor's own among them, is named by what it builds.
	TEST_F(MonsterCreatorTest, AMonsterBuiltByKeyRemembersItsRecord)
	{
		const std::string added = mock.monsterRegistry.add_custom(
			MonsterParams{ mock.monsterRegistry.get_params("wolf") });

		const std::vector<std::string> keys =
			mock.monsterRegistry.get_all_keys();
		ASSERT_TRUE(std::ranges::contains(keys, added));
		for (const std::string& key : keys)
		{
			EXPECT_EQ(
				MonsterCreator::create(Vector2D{ 0, 0 }, key, ctx)
					->get_monster_key(),
				key);
		}
	}

	// The weaver's id, key and shown name all differ.
	TEST_F(MonsterCreatorTest, AMonsterBuiltByIdRemembersItsRecord)
	{
		const auto weaver = MonsterCreator::create(
			Vector2D{ 0, 0 },
			MonsterId::SPIDER_WEAVER,
			ctx);

		EXPECT_EQ(weaver->get_monster_key(), "spider_weaver");
		EXPECT_NE(weaver->actorData.name, "spider_weaver");
	}

	TEST_F(MonsterCreatorTest, AKeyWithNoRecordIsRefused)
	{
		EXPECT_THROW(
			[[maybe_unused]] const auto refused =
				MonsterCreator::create(Vector2D{ 0, 0 }, "oger", ctx),
			std::out_of_range);
	}

} // namespace CppRL
