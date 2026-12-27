// file: MonsterNameTest.cpp
// The name of every monster, which messages and menus show. Its record states
// it, and a record that states none is refused.
//
// The names are typed in by hand rather than read from monsters.json, so a
// record edited to the wrong one fails here.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=MonsterNameTest.*

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "src/MonsterRegistry.h"
#include "src/Paths.h"
#include "tests/mocks/TempTestPath.h"

namespace CppRL
{

	namespace
	{
		struct ExpectedName
		{
			std::string_view key{};
			std::string_view name{};
		};

		constexpr ExpectedName EXPECTED_NAMES[] = {
			{ "archer", "archer" },
			{ "bat", "bat" },
			{ "bugbear", "bugbear" },
			{ "chimera", "chimera" },
			{ "dragon", "dragon" },
			{ "dungeon_jailer", "Dungeon Jailer" },
			{ "dungeon_warden", "Dungeon Warden" },
			{ "fire_wolf", "fire wolf" },
			{ "gargoyle", "gargoyle" },
			{ "ghoul", "ghoul" },
			{ "giant_centipede", "giant centipede" },
			{ "giant_rat", "giant rat" },
			{ "giant_snake", "giant snake" },
			{ "gnoll", "gnoll" },
			{ "goblin", "goblin" },
			{ "golem_stone", "stone golem" },
			{ "harpy", "harpy" },
			{ "hill_giant", "hill giant" },
			{ "hobgoblin", "hobgoblin" },
			{ "ice_wolf", "ice wolf" },
			{ "kobold", "kobold" },
			{ "lich", "lich" },
			{ "mage", "mage" },
			{ "medusa", "medusa" },
			{ "mimic", "mimic" },
			{ "ogre", "ogre" },
			{ "orc", "orc" },
			{ "pit_fiend", "pit fiend" },
			{ "rat", "rat" },
			{ "shadow", "shadow" },
			{ "shopkeeper", "shopkeeper" },
			{ "skeleton", "skeleton" },
			{ "spider_giant", "giant spider" },
			{ "spider_small", "small spider" },
			{ "spider_weaver", "web weaver" },
			{ "troll", "troll" },
			{ "vampire", "vampire" },
			{ "werewolf", "werewolf" },
			{ "wight", "wight" },
			{ "wolf", "wolf" },
			{ "wraith", "wraith" },
			{ "wyvern", "wyvern" },
			{ "zombie", "zombie" },
		};
	} // namespace

	class MonsterNameTest : public ::testing::Test
	{
	protected:
		void TearDown() override { std::filesystem::remove(edited); }

		static nlohmann::json shipped_records()
		{
			std::ifstream source(Paths::resolve(Paths::MONSTERS));
			return nlohmann::json::parse(source);
		}

		// Why these records are refused, or nothing when they load.
		std::string refusal_of(const nlohmann::json& records)
		{
			std::ofstream out(edited);
			out << records.dump();
			out.close();
			MonsterRegistry monsters{};
			try
			{
				monsters.load(edited.string());
			}
			catch (const std::runtime_error& refusal)
			{
				return refusal.what();
			}
			return "";
		}

		std::filesystem::path edited{ temp_test_path("monsters.json") };
	};

	TEST_F(MonsterNameTest, EveryMonsterCarriesItsName)
	{
		MonsterRegistry monsters{};
		monsters.load(Paths::MONSTERS);

		for (const ExpectedName& expected : EXPECTED_NAMES)
		{
			EXPECT_EQ(monsters.get_params(expected.key).name, expected.name)
				<< expected.key;
		}
		EXPECT_EQ(std::size(EXPECTED_NAMES), monsters.get_all_keys().size())
			<< "a monster in the data is missing from the list above";
	}

	// An underscore belongs in a key, which no message shows.
	TEST_F(MonsterNameTest, NoNameHoldsAnUnderscore)
	{
		MonsterRegistry monsters{};
		monsters.load(Paths::MONSTERS);

		for (const std::string& key : monsters.get_all_keys())
		{
			EXPECT_FALSE(monsters.get_params(key).name.contains('_')) << key;
		}
	}

	// A standard monster and one the code does not know, each without a name
	// and with an empty one. The refusal says whose is missing.
	TEST_F(MonsterNameTest, ARecordWithoutANameIsRefused)
	{
		ASSERT_EQ(refusal_of(shipped_records()), "");
		for (const std::string key : { "goblin", "ghoul" })
		{
			nlohmann::json nameless = shipped_records();
			nameless.at(key).erase("name");
			EXPECT_TRUE(refusal_of(nameless).contains(key)) << key;

			nlohmann::json emptyName = shipped_records();
			emptyName.at(key)["name"] = "";
			EXPECT_TRUE(refusal_of(emptyName).contains(key))
				<< key << " with an empty name";
		}
	}

	// end of file: MonsterNameTest.cpp

} // namespace CppRL
