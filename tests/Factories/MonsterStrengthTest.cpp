// file: MonsterStrengthTest.cpp
// Where a monster's Strength comes from. Six monsters carry one of their own in
// monsters.json; every other monster rolls 3d6 when it is built and reads its
// Strength by its size.
//
// The six are typed in below, each with its dice before Strength is added: 18
// adds 2, 18/76 adds 4, 18/00 adds 6, 19 adds 7 and 22 adds 10.
//
// Strength's damage lands on every natural attack, so the six keep it out of
// their dice; a record that kept the bonus there would count it twice.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=MonsterStrengthTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "src/Creature.h"
#include "src/CreatureSize.h"
#include "src/DataManager.h"
#include "src/LevelManager.h"
#include "src/MonsterRegistry.h"
#include "src/MonsterStrength.h"
#include "src/Paths.h"
#include "tests/mocks/BuildFromNewRecord.h"
#include "tests/mocks/MockGameContext.h"
#include "tests/mocks/TempTestPath.h"

namespace CppRL
{

	namespace
	{
		struct ExpectedStrength
		{
			std::string_view key{};
			MonsterStrength strength{};
			std::string_view baseDamage{};
		};

		constexpr ExpectedStrength EXPECTED_STRENGTHS[] = {
			// The bite, the largest of its six attacks.
			{ "pit_fiend", { 18, 100 }, "2d6" },
			// 5 to 10 in all, 4 of it from Strength.
			{ "vampire", { 18, 76 }, "1d6" },
			// 9 to 19 in all, 7 of it from Strength.
			{ "hill_giant", { 19, 0 }, "2d6" },
			{ "golem_stone", { 22, 0 }, "3d8" },
			// It carries a morning star, also 2d4.
			{ "bugbear", { 18, 0 }, "2d4" },
			// It carries a club, 1d6.
			{ "ogre", { 18, 100 }, "1d6" },
		};

		bool has_its_own_strength(std::string_view key)
		{
			const auto isThisMonster = [key](const ExpectedStrength& expected)
			{
				return expected.key == key;
			};
			return std::ranges::any_of(EXPECTED_STRENGTHS, isThisMonster);
		}

	} // namespace

	class MonsterStrengthTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			monsters.load(Paths::MONSTERS);
			dataManager.load_all_data(mock.messages);
			ctx = mock.to_game_context();
			ctx.dataManager = &dataManager;
			ctx.levelManager = &levelManager;
		}

		void TearDown() override { std::filesystem::remove(edited); }

		void force_rolls(std::initializer_list<int> rolls)
		{
			for (const int roll : rolls)
			{
				mock.dice.set_next_roll(roll);
			}
		}

		// A goblin of the caller's size and Strength carrying nothing, so the
		// dice rolled are its Strength's 3d6 if it has none, then its
		// Dexterity's, then its Constitution's.
		MonsterParams params_with(
			CreatureSize size,
			std::optional<MonsterStrength> strength)
		{
			MonsterParams params = mock.monsterRegistry.get_params("goblin");
			params.equipment.clear();
			params.size = size;
			params.strength = strength;
			return params;
		}

		// monsters.json with one record's "strength" changed by the caller,
		// written where a load can read it.
		std::string with_orc_strength(const nlohmann::json& strength)
		{
			std::ifstream source(Paths::resolve(Paths::MONSTERS));
			nlohmann::json root = nlohmann::json::parse(source);
			root.at("orc")["strength"] = strength;
			write(root);
			return edited.string();
		}

		void write(const nlohmann::json& root)
		{
			std::ofstream out(edited);
			out << root.dump();
		}

		MonsterRegistry monsters{};
		MockGameContext mock{};
		GameContext ctx{};
		DataManager dataManager{};
		LevelManager levelManager{};
		std::filesystem::path edited{ temp_test_path("monsters.json") };
	};

	TEST_F(MonsterStrengthTest, EachOfTheSixCarriesItsOwnStrength)
	{
		for (const ExpectedStrength& expected : EXPECTED_STRENGTHS)
		{
			const std::optional<MonsterStrength>& held =
				monsters.get_params(std::string{ expected.key }).strength;
			ASSERT_TRUE(held.has_value())
				<< expected.key << " carries no Strength, so it would roll one";
			EXPECT_EQ(held->score, expected.strength.score) << expected.key;
			EXPECT_EQ(held->exceptional, expected.strength.exceptional)
				<< expected.key;
		}
	}

	TEST_F(MonsterStrengthTest, EveryOtherMonsterRollsItsStrength)
	{
		for (const std::string& key : monsters.get_all_keys())
		{
			if (!has_its_own_strength(key))
			{
				EXPECT_FALSE(monsters.get_params(key).strength.has_value())
					<< key << " carries a Strength, where it should roll one";
			}
		}
	}

	TEST_F(MonsterStrengthTest, EachOfTheSixDealsItsDiceWithoutItsStrength)
	{
		for (const ExpectedStrength& expected : EXPECTED_STRENGTHS)
		{
			EXPECT_EQ(
				monsters.get_params(std::string{ expected.key })
					.damage.displayRoll,
				expected.baseDamage)
				<< expected.key
				<< " deals other dice, or keeps its Strength bonus in them";
		}
	}

	// A large monster rolling 13 has Strength 18/51, and both halves land.
	TEST_F(MonsterStrengthTest, AMonsterWithNoStrengthOfItsOwnRollsItBySize)
	{
		const MonsterParams params =
			params_with(CreatureSize::LARGE, std::nullopt);
		force_rolls({ 4, 4, 5 });

		const auto monster = build_from_new_record(params, ctx);

		EXPECT_EQ(monster->get_strength(), 18);
		EXPECT_EQ(monster->get_exceptional_strength(), 51);
	}

	// A Strength of its own is the monster's, and it rolls nothing for it: the
	// first three dice are its Dexterity's and the next three its
	// Constitution's, where a 17 is worth 18 to a man-sized creature.
	TEST_F(
		MonsterStrengthTest,
		AMonsterWithAStrengthOfItsOwnKeepsItAndRollsNoDieForIt)
	{
		const MonsterParams params =
			params_with(CreatureSize::MEDIUM, MonsterStrength{ 18, 100 });
		force_rolls({ 3, 3, 3, 6, 6, 5 });

		const auto monster = build_from_new_record(params, ctx);

		EXPECT_EQ(monster->get_strength(), 18);
		EXPECT_EQ(monster->get_exceptional_strength(), 100);
		EXPECT_EQ(monster->get_constitution(), 18)
			<< "a die was rolled for a Strength the record already holds";
	}

	// The key is required: a record without it is unfinished rather than a
	// monster that rolls its Strength.
	TEST_F(MonsterStrengthTest, ARecordWithoutAStrengthKeyIsRefused)
	{
		std::ifstream source(Paths::resolve(Paths::MONSTERS));
		nlohmann::json root = nlohmann::json::parse(source);
		root.at("orc").erase("strength");
		write(root);

		EXPECT_THROW(
			monsters.load(edited.string()),
			nlohmann::json::out_of_range);
	}

	// A percentile rides only on an 18.
	TEST_F(MonsterStrengthTest, APercentileBesideAScoreOtherThan18IsRefused)
	{
		EXPECT_THROW(
			monsters.load(
				with_orc_strength({ { "score", 17 }, { "exceptional", 50 } })),
			std::runtime_error);
		EXPECT_THROW(
			monsters.load(
				with_orc_strength({ { "score", 19 }, { "exceptional", 1 } })),
			std::runtime_error);
	}

	TEST_F(MonsterStrengthTest, AScoreWithNoStrengthRowIsRefused)
	{
		EXPECT_THROW(
			monsters.load(
				with_orc_strength({ { "score", 26 }, { "exceptional", 0 } })),
			std::runtime_error);
		EXPECT_THROW(
			monsters.load(
				with_orc_strength({ { "score", 0 }, { "exceptional", 0 } })),
			std::runtime_error);
	}

	TEST_F(MonsterStrengthTest, APercentileAbove100IsRefused)
	{
		EXPECT_THROW(
			monsters.load(
				with_orc_strength({ { "score", 18 }, { "exceptional", 101 } })),
			std::runtime_error);
	}

	// The edges the refusals sit beside load.
	TEST_F(MonsterStrengthTest, The18_00And25AndAPlainScoreLoad)
	{
		EXPECT_NO_THROW(monsters.load(
			with_orc_strength({ { "score", 18 }, { "exceptional", 100 } })));
		EXPECT_NO_THROW(monsters.load(
			with_orc_strength({ { "score", 25 }, { "exceptional", 0 } })));
		EXPECT_NO_THROW(monsters.load(
			with_orc_strength({ { "score", 1 }, { "exceptional", 0 } })));
		EXPECT_NO_THROW(monsters.load(with_orc_strength(nullptr)));
	}

	// end of file: MonsterStrengthTest.cpp

} // namespace CppRL
