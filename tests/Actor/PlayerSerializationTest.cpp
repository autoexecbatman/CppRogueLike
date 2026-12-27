#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "src/ArmorClass.h"
#include "src/Creature.h"
#include "src/CreatureClass.h"
#include "src/EquipmentSlot.h"
#include "src/ExperienceReward.h"
#include "src/HealthPool.h"
#include "src/ItemCreator.h"
#include "src/Player.h"
#include "src/PlayerAttacker.h"
#include "src/PlayerController.h"
#include "src/PlayerRaceState.h"
#include "src/SpellTile.h"
#include "src/TurnSchedule.h"
#include "src/Vector2D.h"
#include "src/Web.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	// =========================================================================
	// PLAYER SERIALIZATION TESTS Ensures player state persists correctly
	// including equipment and class/race
	// =========================================================================

	class PlayerSerializationTest : public ::testing::Test
	{
	protected:
		MockGameContext mock{};
		GameContext ctx{ mock.to_game_context() };

		std::unique_ptr<Player> create_test_player()
		{
			auto player = std::make_unique<Player>(Vector2D{ 20, 10 });

			// Set up basic stats
			player->set_strength(16);
			player->set_dexterity(14);
			player->set_constitution(15);
			player->set_intelligence(12);
			player->set_wisdom(10);
			player->set_charisma(8);
			player->set_gold(500);

			// Set class/race
			player->set_creature_class(CreatureClass::FIGHTER);
			player->lifespan->race = PlayerRaceState::HUMAN;
			player->set_attacks_per_round(1.5f);

			// Set up components
			player->experienceReward = std::make_unique<ExperienceReward>(0);
			player->set_dr(2);
			player->set_thaco(18);
			player->armorClass = std::make_unique<ArmorClass>(10);
			player->healthPool = std::make_unique<HealthPool>(30);
			player->attacker = std::make_unique<PlayerAttacker>(*player);
			// PlayerController constructed automatically in Player constructor

			return player;
		}
	};

	TEST_F(PlayerSerializationTest, BasicStats_SaveLoad_RoundTrip)
	{
		auto original = create_test_player();

		nlohmann::json j;
		original->save(j);

		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->load(j);

		EXPECT_EQ(loaded->get_strength(), 16);
		EXPECT_EQ(loaded->get_dexterity(), 14);
		EXPECT_EQ(loaded->get_constitution(), 15);
		EXPECT_EQ(loaded->get_intelligence(), 12);
		EXPECT_EQ(loaded->get_wisdom(), 10);
		EXPECT_EQ(loaded->get_charisma(), 8);
		EXPECT_EQ(loaded->get_gold(), 500);
	}

	TEST_F(PlayerSerializationTest, ClassAndRace_Preserved)
	{
		auto original = create_test_player();

		nlohmann::json j;
		original->save(j);

		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->load(j);

		EXPECT_EQ(loaded->get_creature_class(), CreatureClass::FIGHTER);
		EXPECT_EQ(loaded->get_race(), PlayerRaceState::HUMAN);
		EXPECT_EQ(
			loaded->get_class_display_name(),
			class_display_name(CreatureClass::FIGHTER));
		EXPECT_EQ(loaded->get_race_display_name(), "Human");
	}

	// The race is saved once, as the enum. Its name is derived from it, so a
	// second field holding the name could only ever disagree with it.
	TEST_F(PlayerSerializationTest, TheRaceIsSavedOnceAsTheEnum)
	{
		auto original = create_test_player();

		nlohmann::json j;
		original->save(j);

		EXPECT_TRUE(j.contains("lifespan"));
		EXPECT_FALSE(j.contains("playerRace"))
			<< "the race's name was saved beside the race";
	}

	// The class is saved once, as the enum Creature already writes. Its name is
	// derived from it, and a second enum or a stored name could only ever
	// disagree with it.
	TEST_F(PlayerSerializationTest, TheClassIsSavedOnceAsTheEnum)
	{
		auto original = create_test_player();

		nlohmann::json j;
		original->save(j);

		EXPECT_TRUE(j.contains("creatureClass"));
		EXPECT_FALSE(j.contains("playerClassState"))
			<< "a second enum for the class was saved";
		EXPECT_FALSE(j.contains("playerClass"))
			<< "the class's name was saved beside the class";
	}

	TEST_F(PlayerSerializationTest, CombatStats_Preserved)
	{
		auto original = create_test_player();

		nlohmann::json j;
		original->save(j);

		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->load(j);

		EXPECT_FLOAT_EQ(loaded->get_attacks_per_round(), 1.5f);
	}

	TEST_F(PlayerSerializationTest, WebStatus_Preserved)
	{
		auto original = create_test_player();
		original->apply_web_effect(5, 10, Vector2D{ 7, 4 });
		EXPECT_TRUE(original->is_webbed());

		nlohmann::json j;
		original->save(j);

		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->load(j);

		EXPECT_TRUE(loaded->is_webbed());
	}

	// A loaded hero that breaks free tears the web on the square it was
	// caught at, when one stands there.
	TEST_F(PlayerSerializationTest, WebSquare_Preserved)
	{
		const Vector2D caughtAt{ 7, 4 };
		auto original = create_test_player();
		original->apply_web_effect(5, 10, caughtAt);

		nlohmann::json saved;
		original->save(saved);
		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->load(saved);

		mock.spellTiles.push_back(
			std::make_unique<Web>(caughtAt, 2, mock.tile_config));
		mock.dice.set_next_roll(1); // breaks free
		ASSERT_EQ(loaded->try_break_web(ctx), WebEscape::BROKE_FREE);
		EXPECT_TRUE(mock.spellTiles.front()->is_destroyed())
			<< "the loaded hero looked for its web on another square";
	}

	TEST_F(PlayerSerializationTest, EquippedItems_Preserved)
	{
		auto original = create_test_player();

		// Create and equip a sword
		auto sword = ItemCreator::create("long_sword", Vector2D{ 0, 0 }, ctx);
		sword->set_value(100);
		original->equippedItems.emplace_back(
			std::move(sword),
			EquipmentSlot::RIGHT_HAND);

		// Create and equip armor
		auto armor = ItemCreator::create("chain_mail", Vector2D{ 0, 0 }, ctx);
		armor->set_value(200);
		original->equippedItems.emplace_back(
			std::move(armor),
			EquipmentSlot::BODY);

		nlohmann::json j;
		original->save(j);

		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->load(j);

		ASSERT_EQ(loaded->equippedItems.size(), 2)
			<< "Should have 2 equipped items";

		// Check first item
		EXPECT_EQ(loaded->equippedItems[0].slot, EquipmentSlot::RIGHT_HAND);
		EXPECT_NE(loaded->equippedItems[0].item, nullptr);

		// Check second item
		EXPECT_EQ(loaded->equippedItems[1].slot, EquipmentSlot::BODY);
		EXPECT_NE(loaded->equippedItems[1].item, nullptr);
	}

	// One item to a slot, whatever the file says.
	TEST_F(PlayerSerializationTest, TwoItemsInOneSlotAreRefused)
	{
		auto original = create_test_player();
		original->equippedItems.emplace_back(
			ItemCreator::create("long_sword", Vector2D{ 0, 0 }, ctx),
			EquipmentSlot::RIGHT_HAND);
		nlohmann::json record;
		original->save(record);
		nlohmann::json& worn = record.at("equippedItems");
		const nlohmann::json sword = worn.at(0);
		worn.push_back(sword);

		Player loaded{ Vector2D{ 0, 0 } };
		try
		{
			loaded.load(record);
			FAIL() << "read, items worn: " << loaded.equippedItems.size();
		}
		catch (const std::runtime_error& refusal)
		{
			EXPECT_STREQ(
				refusal.what(),
				"Creature::load -- two items in the right_hand slot");
		}
	}

	TEST_F(PlayerSerializationTest, NoEquippedItems_HandledGracefully)
	{
		auto original = create_test_player();
		// Don't add any equipped items

		nlohmann::json j;
		original->save(j);

		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->load(j);

		EXPECT_TRUE(loaded->equippedItems.empty());
	}

	TEST_F(PlayerSerializationTest, AllRaces_SaveLoad)
	{
		std::vector<PlayerRaceState> races = {
			PlayerRaceState::HUMAN,
			PlayerRaceState::ELF,
			PlayerRaceState::DWARF,
			PlayerRaceState::HALFLING,
			PlayerRaceState::GNOME,
			PlayerRaceState::HALFELF,
		};

		for (auto race : races)
		{
			auto player = create_test_player();
			player->lifespan->race = race;

			nlohmann::json j;
			player->save(j);

			auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
			loaded->load(j);

			EXPECT_EQ(loaded->get_race(), race)
				<< "Race mismatch for " << static_cast<int>(race);
		}
	}

	TEST_F(PlayerSerializationTest, AllClasses_SaveLoad)
	{
		for (const CreatureClass creatureClass : ALL_PLAYER_CLASS)
		{
			auto player = create_test_player();
			player->set_creature_class(creatureClass);

			nlohmann::json j;
			player->save(j);

			auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
			loaded->load(j);

			EXPECT_EQ(loaded->get_creature_class(), creatureClass)
				<< "Class mismatch for "
				<< encode_creature_class(creatureClass);
			// The name shown is the loaded class's own, which a fighter alone
			// cannot tell apart from a name that is always the fighter's.
			EXPECT_EQ(
				loaded->get_class_display_name(),
				class_display_name(creatureClass));
		}
	}

	TEST_F(PlayerSerializationTest, Components_Preserved)
	{
		auto original = create_test_player();

		nlohmann::json j;
		original->save(j);

		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->load(j);

		ASSERT_NE(loaded->attacker, nullptr) << "Attacker not loaded";
		ASSERT_NE(loaded->controller, nullptr) << "PlayerController not loaded";

		EXPECT_EQ(loaded->get_max_hp(), 30);
	}

	// Every field Player::save writes on every player is required on load: the
	// owner's ruling is that no save fallbacks exist. The player's own fields
	// are what Player::save writes less what Creature::save writes for the same
	// body, so Creature's fields, pinned in its own test, are not asked about
	// twice.
	TEST_F(
		PlayerSerializationTest,
		APlayerRecordMissingAFieldItsSaverAlwaysWritesIsRefused)
	{
		auto original = create_test_player();
		nlohmann::json playerRecord;
		original->save(playerRecord);

		nlohmann::json creatureRecord;
		original->Creature::save(creatureRecord);

		for (const auto& [key, value] : playerRecord.items())
		{
			if (creatureRecord.contains(key))
			{
				continue;
			}
			nlohmann::json missingOne = playerRecord;
			missingOne.erase(key);
			auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
			EXPECT_ANY_THROW(loaded->load(missingOne))
				<< "a player record without \"" << key << "\" loaded quietly";
		}
	}

	// Creature::load builds the health pool, the armour class and the
	// experience reward only when the record carries them, because a monster
	// loaded into a fresh object has none to fill in. The player is not that
	// case: the HUD reads all three on the first frame after a load.
	// Components_Preserved above checks the two Player::load always builds;
	// these are the three it does not, and they were unpinned until 2026-09-30.
	TEST_F(
		PlayerSerializationTest,
		EveryComponentTheGameReadsSurvivesARoundTrip)
	{
		auto original = create_test_player();
		nlohmann::json record;
		original->save(record);

		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->load(record);

		EXPECT_NE(loaded->healthPool, nullptr)
			<< "loaded without a health pool; the HUD reads hp on the first frame";
		EXPECT_NE(loaded->armorClass, nullptr)
			<< "loaded without an armour class; every attack against the player reads it";
		EXPECT_NE(loaded->experienceReward, nullptr)
			<< "loaded without an experience reward; the next kill writes to it";
		EXPECT_NE(loaded->attacker, nullptr) << "loaded without an attacker";
		EXPECT_NE(loaded->controller, nullptr) << "loaded without a controller";
	}

	// A confusion is a reading on the shared clock and is carried across a
	// save; a load that dropped it would free a confused player on their next
	// action.
	TEST_F(PlayerSerializationTest, AConfusionSurvivesTheSave)
	{
		auto original = create_test_player();
		original->apply_confusion(3, 0);

		nlohmann::json saved;
		original->save(saved);

		auto loaded = std::make_unique<Player>(Vector2D{ 0, 0 });
		loaded->load(saved);

		// The controller is private, so the round trip is read back out the way
		// it went in: saving the restored player again must produce the same
		// reading. A load that dropped it would write a zero here.
		nlohmann::json resaved;
		loaded->save(resaved);

		ASSERT_TRUE(saved.contains("controller"))
			<< "the controller reached no part of the save";
		EXPECT_EQ(resaved.at("controller"), saved.at("controller"))
			<< "the confusion did not survive the round trip";
	}

	// The same thing at the unit it belongs to, where the remaining rounds can
	// be read rather than compared as bytes.
	TEST_F(PlayerSerializationTest, TheControllerCarriesTheConfusionsEndTime)
	{
		auto owner = create_test_player();
		PlayerController original{ *owner };
		original.apply_confusion(3, 0);

		nlohmann::json saved;
		original.save(saved);

		PlayerController restored{ *owner };
		restored.load(saved);

		EXPECT_TRUE(restored.is_confused(TIME_UNITS_PER_ROUND * 2))
			<< "two rounds in, the spell has a round to run";
		EXPECT_FALSE(restored.is_confused(TIME_UNITS_PER_ROUND * 3))
			<< "and it ends on the third";
	}

} // namespace CppRL
