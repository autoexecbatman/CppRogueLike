// file: WordingTest.cpp
// A count beside its noun: the singular for exactly one, the plural for every other count,
// none included, and the plural taken as given rather than built; a duration
// in rounds; and a creature's name with the article its place asks for.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=WordingTest.*

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "src/Actor.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/LogMessage.h"
#include "src/MessageSystem.h"
#include "src/Player.h"
#include "src/TileRef.h"
#include "src/Vector2D.h"
#include "src/Wording.h"

namespace CppRL
{

	TEST(WordingTest, OneTakesTheSingular)
	{
		EXPECT_EQ(Wording::counted(1, "item", "items"), "1 item");
	}

	TEST(WordingTest, ManyTakeThePlural)
	{
		EXPECT_EQ(Wording::counted(2, "item", "items"), "2 items");
		EXPECT_EQ(
			Wording::counted(12, "creature", "creatures"),
			"12 creatures");
	}

	// English counts none in the plural.
	TEST(WordingTest, NoneTakesThePlural)
	{
		EXPECT_EQ(Wording::counted(0, "item", "items"), "0 items");
	}

	// The plural is whatever the caller passes, so an irregular one comes out
	// right.
	TEST(WordingTest, AnIrregularPluralIsUsedAsGiven)
	{
		EXPECT_EQ(Wording::counted(1, "foot", "feet"), "1 foot");
		EXPECT_EQ(Wording::counted(3, "foot", "feet"), "3 feet");
	}

	// A duration is a count of rounds, by the same rule: one round, and rounds
	// for any other count.
	TEST(WordingTest, ADurationIsWordedInRounds)
	{
		EXPECT_EQ(Wording::rounds(1), "1 round");
		EXPECT_EQ(Wording::rounds(3), "3 rounds");
		EXPECT_EQ(Wording::rounds(0), "0 rounds");
	}

	namespace
	{
		Creature named(const char* name)
		{
			return Creature{
				Vector2D{ 0, 0 },
				ActorData{ TileRef{}, name, ColorPairId::RED_BLACK },
			};
		}
	} // namespace

	// A title takes the article as a kind does, capital or not.
	TEST(WordingTest, ACreatureIsNamedByItsPlaceInTheSentence)
	{
		const Creature goblin = named("goblin");
		EXPECT_EQ(
			Wording::creature_name(goblin, NamePlace::SENTENCE_START),
			"The goblin");
		EXPECT_EQ(
			Wording::creature_name(goblin, NamePlace::MID_SENTENCE),
			"the goblin");
		EXPECT_EQ(
			Wording::creature_name(goblin, NamePlace::FIRST_SIGHT),
			"a goblin");
		EXPECT_EQ(
			Wording::creature_name(
				named("Dungeon Jailer"),
				NamePlace::SENTENCE_START),
			"The Dungeon Jailer");
	}

	// A vowel takes "an", whether the name opens with a capital or not.
	TEST(WordingTest, TheArticleOnFirstSightGoesByTheFirstLetter)
	{
		for (const char* name : { "archer", "elf", "imp", "orc", "Ogre" })
		{
			EXPECT_EQ(
				Wording::creature_name(named(name), NamePlace::FIRST_SIGHT),
				std::string{ "an " } + name);
		}
	}

	TEST(WordingTest, ANameOfItsOwnTakesNoArticle)
	{
		Creature warden = named("Dungeon Warden");
		warden.give_own_name("Valdus the Cruel");
		const Player hero{ Vector2D{ 0, 0 } };
		const std::vector<NamePlace> everyPlace{
			NamePlace::SENTENCE_START,
			NamePlace::MID_SENTENCE,
			NamePlace::FIRST_SIGHT,
		};
		for (const NamePlace place : everyPlace)
		{
			EXPECT_EQ(
				Wording::creature_name(warden, place),
				"Valdus the Cruel");
			EXPECT_EQ(Wording::creature_name(hero, place), "Player");
		}
	}

	// The article is white and the name keeps the creature's colour; a name of
	// its own is the whole of what is added.
	TEST(WordingTest, TheNameInAMessageKeepsTheCreaturesColour)
	{
		MessageSystem messages{};
		Creature goblin = named("goblin");
		Wording::append_creature(messages, goblin, NamePlace::SENTENCE_START);
		messages.finalize_message();
		goblin.give_own_name("Valdus the Cruel");
		Wording::append_creature(messages, goblin, NamePlace::SENTENCE_START);
		messages.finalize_message();

		const std::vector<LogMessage>& kind = messages.get_attack_message_at(0);
		ASSERT_EQ(kind.size(), 2u);
		EXPECT_EQ(kind.at(0).text, "The ");
		EXPECT_EQ(kind.at(0).color, ColorPairId::WHITE_BLACK);
		EXPECT_EQ(kind.at(1).text, "goblin");
		EXPECT_EQ(kind.at(1).color, ColorPairId::RED_BLACK);

		const std::vector<LogMessage>& own = messages.get_attack_message_at(1);
		ASSERT_EQ(own.size(), 1u);
		EXPECT_EQ(own.at(0).text, "Valdus the Cruel");
		EXPECT_EQ(own.at(0).color, ColorPairId::RED_BLACK);
	}

	// end of file: WordingTest.cpp

} // namespace CppRL
