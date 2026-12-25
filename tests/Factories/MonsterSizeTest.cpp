// file: MonsterSizeTest.cpp
// The size of every monster in monsters.json, typed in by hand rather than read
// from the file, so a record edited to the wrong one fails here.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=MonsterSizeTest.*

#include <gtest/gtest.h>

#include <iterator>
#include <string>
#include <string_view>

#include "src/CreatureSize.h"
#include "src/MonsterRegistry.h"
#include "src/Paths.h"

namespace CppRL
{

	namespace
	{
		struct ExpectedSize
		{
			std::string_view key{};
			CreatureSize size{ CreatureSize::MEDIUM };
		};

		constexpr ExpectedSize EXPECTED_SIZES[] = {
			{ "archer", CreatureSize::MEDIUM }, // a human
			{ "bat", CreatureSize::TINY },
			{ "bugbear", CreatureSize::LARGE },
			{ "chimera", CreatureSize::LARGE },
			{ "dragon", CreatureSize::GARGANTUAN }, // a red dragon
			{ "dungeon_jailer", CreatureSize::MEDIUM }, // a human
			{ "dungeon_warden", CreatureSize::MEDIUM }, // a human
			{ "fire_wolf", CreatureSize::MEDIUM }, // a hell hound
			{ "gargoyle", CreatureSize::MEDIUM },
			{ "ghoul", CreatureSize::MEDIUM },
			{ "giant_centipede", CreatureSize::TINY },
			{ "giant_rat", CreatureSize::TINY },
			{ "giant_snake", CreatureSize::MEDIUM }, // a venomous one
			{ "gnoll", CreatureSize::LARGE },
			{ "goblin", CreatureSize::SMALL },
			{ "golem_stone", CreatureSize::LARGE },
			{ "harpy", CreatureSize::MEDIUM },
			{ "hill_giant", CreatureSize::HUGE_SIZE },
			{ "hobgoblin", CreatureSize::MEDIUM },
			{ "ice_wolf", CreatureSize::LARGE }, // a winter wolf
			{ "kobold", CreatureSize::SMALL },
			{ "lich", CreatureSize::MEDIUM },
			{ "mage", CreatureSize::MEDIUM }, // a human
			{ "medusa", CreatureSize::MEDIUM },
			{ "mimic", CreatureSize::LARGE },
			{ "ogre", CreatureSize::LARGE },
			{ "orc", CreatureSize::MEDIUM },
			{ "pit_fiend", CreatureSize::LARGE },
			{ "rat", CreatureSize::TINY },
			{ "shadow", CreatureSize::MEDIUM },
			{ "shopkeeper", CreatureSize::MEDIUM }, // a human
			{ "skeleton", CreatureSize::MEDIUM },
			{ "spider_giant", CreatureSize::MEDIUM }, // a huge spider
			{ "spider_small", CreatureSize::TINY }, // a hairy spider
			{ "spider_weaver", CreatureSize::LARGE }, // a giant spider
			{ "troll", CreatureSize::LARGE },
			{ "vampire", CreatureSize::MEDIUM },
			{ "werewolf", CreatureSize::MEDIUM },
			{ "wight", CreatureSize::MEDIUM },
			{ "wolf", CreatureSize::SMALL },
			{ "wraith", CreatureSize::MEDIUM },
			{ "wyvern", CreatureSize::GARGANTUAN },
			{ "zombie", CreatureSize::MEDIUM },
		};
	} // namespace

	TEST(MonsterSizeTest, EveryMonsterCarriesItsSize)
	{
		MonsterRegistry monsters{};
		monsters.load(Paths::MONSTERS);

		for (const ExpectedSize& expected : EXPECTED_SIZES)
		{
			EXPECT_EQ(
				monsters.get_params(std::string{ expected.key }).size,
				expected.size)
				<< expected.key;
		}
		EXPECT_EQ(std::size(EXPECTED_SIZES), monsters.get_all_keys().size())
			<< "a monster in the data is missing from the list above";
	}

	// end of file: MonsterSizeTest.cpp

} // namespace CppRL
