// file: MonsterDamageDiceTest.cpp
// The damage dice of every monster in monsters.json but the humans, typed in by
// hand rather than read from the file, so a record edited to the wrong dice
// fails here.
//
// The game makes one natural attack a round, so a row holds one attack's dice
// with no Strength in them: the only attack, the largest of several, or the
// weapon the monster carries. The dice are the plainest that span the attack's
// range: 2 to 8 is 2d4, and 2 to 5, which no dice span alone, is 1d4+1.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=MonsterDamageDiceTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <ranges>
#include <string>
#include <string_view>

#include "src/MonsterRegistry.h"
#include "src/Paths.h"

namespace CppRL
{

	namespace
	{
		struct ExpectedDamage
		{
			std::string_view key{};
			std::string_view dice{};
		};

		constexpr ExpectedDamage EXPECTED_DAMAGE[] = {
			{ "bat", "1" },
			// Its morning star deals the same 2d4.
			{ "bugbear", "2d4" },
			// The largest of its six attacks.
			{ "chimera", "3d4" },
			// The bite, with the 4 a juvenile adds to each of its attacks.
			{ "dragon", "3d10+4" },
			// A hell hound.
			{ "fire_wolf", "1d10" },
			// The largest of its four attacks.
			{ "gargoyle", "1d6" },
			// The bite, the largest of its three attacks.
			{ "ghoul", "1d6" },
			// Its bite should only poison. It deals 1d2 until the record
			// carries that poison: issue 0236.
			{ "giant_centipede", "1d2" },
			{ "giant_rat", "1d3" },
			// A venomous one.
			{ "giant_snake", "1d3" },
			// Its battle axe.
			{ "gnoll", "1d8" },
			// Its short sword.
			{ "goblin", "1d6" },
			{ "golem_stone", "3d8" },
			// The largest of its three attacks; it carries no weapon.
			{ "harpy", "1d6" },
			// The 7 its Strength adds is left out.
			{ "hill_giant", "2d6" },
			// Its long sword.
			{ "hobgoblin", "1d8" },
			// A winter wolf.
			{ "ice_wolf", "2d4" },
			// Its dagger.
			{ "kobold", "1d4" },
			{ "lich", "1d10" },
			{ "medusa", "1d4" },
			{ "mimic", "3d4" },
			// Its club.
			{ "ogre", "1d6" },
			// Its long sword.
			{ "orc", "1d8" },
			// The bite, the largest of its six attacks.
			{ "pit_fiend", "2d6" },
			{ "rat", "1" },
			{ "shadow", "1d4+1" },
			// It carries no weapon.
			{ "skeleton", "1d6" },
			// A huge spider.
			{ "spider_giant", "1d6" },
			// A hairy spider.
			{ "spider_small", "1" },
			// A giant spider.
			{ "spider_weaver", "1d8" },
			// The bite, the largest of its three attacks.
			{ "troll", "1d8+4" },
			// The 4 its Strength adds is left out.
			{ "vampire", "1d6" },
			{ "werewolf", "2d4" },
			{ "wight", "1d4" },
			{ "wolf", "1d4+1" },
			{ "wraith", "1d6" },
			// The bite, the larger of its two attacks.
			{ "wyvern", "2d8" },
			{ "zombie", "1d8" },
		};

		// The humans, whose dice are free to change.
		constexpr std::string_view HUMANS[] = {
			"archer",
			"dungeon_jailer",
			"dungeon_warden",
			"mage",
			"shopkeeper",
		};

		bool is_listed(std::string_view key)
		{
			const auto isThisMonster = [key](const ExpectedDamage& expected)
			{
				return expected.key == key;
			};
			return std::ranges::any_of(EXPECTED_DAMAGE, isThisMonster) ||
				std::ranges::find(HUMANS, key) != std::ranges::end(HUMANS);
		}
	} // namespace

	class MonsterDamageDiceTest : public ::testing::Test
	{
	protected:
		void SetUp() override { monsters.load(Paths::MONSTERS); }

		MonsterRegistry monsters{};
	};

	// Each record deals the dice listed above.
	TEST_F(MonsterDamageDiceTest, EveryMonsterDealsItsOwnDice)
	{
		for (const ExpectedDamage& expected : EXPECTED_DAMAGE)
		{
			EXPECT_EQ(
				monsters.get_params(std::string{ expected.key })
					.damage.displayRoll,
				expected.dice)
				<< expected.key;
		}
	}

	// A monster added to the data needs its dice listed here.
	TEST_F(MonsterDamageDiceTest, EveryRecordIsListed)
	{
		for (const std::string& key : monsters.get_all_keys())
		{
			EXPECT_TRUE(is_listed(key))
				<< key << " has no row in EXPECTED_DAMAGE and is not a human";
		}
	}

} // namespace CppRL
