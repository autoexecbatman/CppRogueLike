// file: MonsterIntelligenceRatingTest.cpp
// The Intelligence rating of every monster in monsters.json, typed in by hand
// rather than read from the file, so a record edited to the wrong one fails
// here.
//
// Three choices stand behind the list:
// - Bugbears and goblins run from low to average. A record holds one rating, so
//   they take the lower; it stays editable per monster.
// - A rat has an animal's mind, and a giant rat is semi-intelligent.
// - A human is average.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=MonsterIntelligenceRatingTest.*

#include <gtest/gtest.h>

#include <iterator>
#include <string>
#include <string_view>

#include "src/IntelligenceRating.h"
#include "src/MonsterRegistry.h"
#include "src/Paths.h"

namespace CppRL
{

	namespace
	{
		struct ExpectedRating
		{
			std::string_view key{};
			IntelligenceRating rating{ IntelligenceRating::AVERAGE };
		};

		constexpr ExpectedRating EXPECTED_RATINGS[] = {
			{ "archer", IntelligenceRating::AVERAGE }, // a human
			{ "bat", IntelligenceRating::ANIMAL },
			{ "bugbear", IntelligenceRating::LOW }, // low to average
			{ "chimera", IntelligenceRating::SEMI },
			{ "dragon", IntelligenceRating::EXCEPTIONAL }, // a red dragon
			{ "dungeon_jailer", IntelligenceRating::AVERAGE }, // a human
			{ "dungeon_warden", IntelligenceRating::AVERAGE }, // a human
			{ "fire_wolf", IntelligenceRating::LOW }, // a hell hound
			{ "gargoyle", IntelligenceRating::LOW },
			{ "ghoul", IntelligenceRating::LOW },
			{ "giant_centipede", IntelligenceRating::NON },
			{ "giant_rat", IntelligenceRating::SEMI },
			{ "giant_snake", IntelligenceRating::ANIMAL }, // a venomous one
			{ "gnoll", IntelligenceRating::LOW },
			{ "goblin", IntelligenceRating::LOW }, // low to average
			{ "golem_stone", IntelligenceRating::NON },
			{ "harpy", IntelligenceRating::LOW },
			{ "hill_giant", IntelligenceRating::LOW },
			{ "hobgoblin", IntelligenceRating::AVERAGE },
			{ "ice_wolf", IntelligenceRating::AVERAGE }, // a winter wolf
			{ "kobold", IntelligenceRating::AVERAGE },
			{ "lich", IntelligenceRating::SUPRA_GENIUS },
			{ "mage", IntelligenceRating::AVERAGE }, // a human
			{ "medusa", IntelligenceRating::VERY },
			{ "mimic", IntelligenceRating::SEMI },
			{ "ogre", IntelligenceRating::LOW },
			{ "orc", IntelligenceRating::AVERAGE },
			{ "pit_fiend", IntelligenceRating::GENIUS },
			{ "rat", IntelligenceRating::ANIMAL },
			{ "shadow", IntelligenceRating::LOW },
			{ "shopkeeper", IntelligenceRating::AVERAGE }, // a human
			{ "skeleton", IntelligenceRating::NON },
			{ "spider_giant", IntelligenceRating::ANIMAL }, // a huge spider
			{ "spider_small", IntelligenceRating::LOW }, // a hairy spider
			{ "spider_weaver", IntelligenceRating::LOW }, // a giant spider
			{ "troll", IntelligenceRating::LOW },
			{ "vampire", IntelligenceRating::EXCEPTIONAL },
			{ "werewolf", IntelligenceRating::AVERAGE },
			{ "wight", IntelligenceRating::AVERAGE },
			{ "wolf", IntelligenceRating::SEMI },
			{ "wraith", IntelligenceRating::VERY },
			{ "wyvern", IntelligenceRating::LOW },
			{ "zombie", IntelligenceRating::NON },
		};
	} // namespace

	TEST(
		MonsterIntelligenceRatingTest,
		EveryMonsterCarriesItsIntelligenceRating)
	{
		MonsterRegistry monsters{};
		monsters.load(Paths::MONSTERS);

		for (const ExpectedRating& expected : EXPECTED_RATINGS)
		{
			EXPECT_EQ(
				monsters.get_params(std::string{ expected.key }).intelligence,
				expected.rating)
				<< expected.key;
		}
		EXPECT_EQ(std::size(EXPECTED_RATINGS), monsters.get_all_keys().size())
			<< "a monster in the data is missing from the list above";
	}

	// end of file: MonsterIntelligenceRatingTest.cpp

} // namespace CppRL
