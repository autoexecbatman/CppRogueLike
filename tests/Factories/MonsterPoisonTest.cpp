// file: MonsterPoisonTest.cpp
// How a monster's poison is written in monsters.json and changed in the monster
// editor.
//
// Every record has a "poison": null, or an object of "save_bonus", "deadly",
// "onset_rounds", "hit_points_lost" and "penalty" (null, or an "amount" and
// the "rounds" it lasts). A poison the game cannot inject is refused when the
// file loads, and the editor cannot make one. What a poison does in play is in
// tests/Actor/MonsterStrikeTest.cpp.
//
// The ranges: a poison waits at most 180 rounds, which is 3 hours, and takes at
// most 30 hit points short of death. A penalty may take all 20 points between
// the worst armour class and the best.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=MonsterPoisonTest.*

#include <gtest/gtest.h>

#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "src/DiceExpr.h"
#include "src/GameContext.h"
#include "src/MonsterEditor.h"
#include "src/MonsterPoison.h"
#include "src/MonsterRegistry.h"
#include "src/Paths.h"
#include "tests/mocks/MockGameContext.h"
#include "tests/mocks/TempTestPath.h"

namespace CppRL
{

	namespace
	{
		using Field = MonsterEditorModel::FieldId;

		nlohmann::json penalty_record(int amount, const std::string& rounds)
		{
			return nlohmann::json{
				{ "amount", amount },
				{ "rounds", rounds },
			};
		}

		nlohmann::json poison_record(
			int saveBonus,
			int onsetRounds,
			int hitPointsLost,
			const nlohmann::json& penalty)
		{
			return nlohmann::json{
				{ "save_bonus", saveBonus },
				{ "deadly", false },
				{ "onset_rounds", onsetRounds },
				{ "hit_points_lost", hitPointsLost },
				{ "penalty", penalty },
			};
		}

		nlohmann::json deadly_record(int saveBonus)
		{
			nlohmann::json record = poison_record(saveBonus, 0, 0, nullptr);
			record.at("deadly") = true;
			return record;
		}

		void expect_same(
			const std::optional<MonsterPoison>& held,
			const MonsterPoison& expected)
		{
			ASSERT_TRUE(held.has_value());
			EXPECT_EQ(held->saveBonus, expected.saveBonus);
			EXPECT_EQ(held->isDeadly, expected.isDeadly);
			EXPECT_EQ(held->onsetRounds, expected.onsetRounds);
			EXPECT_EQ(held->hitPointsLost, expected.hitPointsLost);
			ASSERT_EQ(held->penalty.has_value(), expected.penalty.has_value());
			if (expected.penalty.has_value())
			{
				EXPECT_EQ(held->penalty->amount, expected.penalty->amount);
				EXPECT_EQ(
					to_text(held->penalty->rounds),
					to_text(expected.penalty->rounds));
			}
		}
	} // namespace

	class MonsterPoisonTest : public ::testing::Test
	{
	protected:
		void SetUp() override { ctx = mock.to_game_context(); }

		void TearDown() override { std::filesystem::remove(edited); }

		// Loads monsters.json with the orc's poison replaced by this one.
		void load_with_orc_poison(const nlohmann::json& poison)
		{
			std::ifstream source(Paths::resolve(Paths::MONSTERS));
			nlohmann::json root = nlohmann::json::parse(source);
			root.at("orc")["poison"] = poison;
			std::ofstream(edited) << root.dump();
			monsters.load(edited.string());
		}

		// What refused that load, or "" when it loaded.
		std::string refusal_of(const nlohmann::json& poison)
		{
			try
			{
				load_with_orc_poison(poison);
			}
			catch (const std::exception& refusal)
			{
				return refusal.what();
			}
			return "";
		}

		const std::optional<MonsterPoison>& orc_poison() const
		{
			return monsters.get_params("orc").poison;
		}

		// The editor's working copy of a monster in the mock's registry.
		MonsterEditorModel editing(const std::string& key)
		{
			MonsterEditorModel model{};
			model.load(ctx, key);
			return model;
		}

		// What the editor would write for this monster, read back by the
		// loader, which throws on a poison the game cannot inject.
		std::optional<MonsterPoison> as_loaded(
			const MonsterEditorModel& model,
			const std::string& key)
		{
			model.commit(ctx, key);
			mock.monsterRegistry.save(edited.string());
			monsters.load(edited.string());
			return monsters.get_params(key).poison;
		}

		MonsterRegistry monsters{};
		MockGameContext mock{};
		GameContext ctx{};
		std::filesystem::path edited{ temp_test_path("monsters.json") };
	};

	TEST_F(MonsterPoisonTest, ARecordsPoisonIsRead)
	{
		load_with_orc_poison(poison_record(-2, 6, 9, nullptr));
		expect_same(orc_poison(), { -2, false, 6, 9, std::nullopt });

		load_with_orc_poison(
			poison_record(4, 3, 0, penalty_record(2, "2d6-1")));
		expect_same(
			orc_poison(),
			{ 4, false, 3, 0, PoisonPenalty{ 2, { 2, 6, -1 } } });

		load_with_orc_poison(deadly_record(1));
		expect_same(orc_poison(), { 1, true, 0, 0, std::nullopt });
	}

	TEST_F(MonsterPoisonTest, OnePoisonMayTakeHitPointsAndLeaveAPenalty)
	{
		load_with_orc_poison(poison_record(0, 1, 2, penalty_record(3, "7")));

		expect_same(
			orc_poison(),
			{ 0, false, 1, 2, PoisonPenalty{ 3, { 0, 0, 7 } } });
	}

	TEST_F(MonsterPoisonTest, NullIsAMonsterWithoutPoison)
	{
		load_with_orc_poison(nullptr);

		EXPECT_FALSE(orc_poison().has_value());
	}

	// A record without the key is unfinished, and one without a part is too.
	TEST_F(MonsterPoisonTest, EveryPartOfAPoisonIsRequired)
	{
		std::ifstream source(Paths::resolve(Paths::MONSTERS));
		nlohmann::json root = nlohmann::json::parse(source);
		root.at("orc").erase("poison");
		std::ofstream(edited) << root.dump();
		EXPECT_THROW(
			monsters.load(edited.string()),
			nlohmann::json::out_of_range);

		const nlohmann::json whole =
			poison_record(1, 15, 15, penalty_record(1, "1d4+1"));
		const std::vector<std::string> parts{
			"save_bonus",
			"deadly",
			"onset_rounds",
			"hit_points_lost",
			"penalty",
		};
		for (const std::string& part : parts)
		{
			nlohmann::json poison = whole;
			poison.erase(part);
			EXPECT_NE(
				refusal_of(poison).find(std::string{ "'" } + part + "'"),
				std::string::npos)
				<< part << " may be left out";
		}
		for (const char* part : { "amount", "rounds" })
		{
			nlohmann::json poison = whole;
			poison.at("penalty").erase(part);
			EXPECT_NE(
				refusal_of(poison).find(std::string{ "'" } + part + "'"),
				std::string::npos)
				<< part << " may be left out";
		}
	}

	// The refusal says which part and what it read.
	TEST_F(MonsterPoisonTest, AFractionIsRefused)
	{
		for (
			const char* part :
			{ "save_bonus", "onset_rounds", "hit_points_lost" })
		{
			nlohmann::json poison = poison_record(0, 1, 5, nullptr);
			poison.at(part) = 2.5;
			EXPECT_NE(
				refusal_of(poison).find(std::string{ part } + " is 2.5"),
				std::string::npos)
				<< part;
		}
	}

	// The last value inside each range loads, and the first outside is refused.
	TEST_F(MonsterPoisonTest, ANumberOutOfItsRangeIsRefused)
	{
		EXPECT_EQ(refusal_of(poison_record(19, 180, 30, nullptr)), "");
		EXPECT_EQ(refusal_of(poison_record(-19, 1, 1, nullptr)), "");

		EXPECT_NE(refusal_of(poison_record(20, 1, 1, nullptr)), "");
		EXPECT_NE(refusal_of(poison_record(-20, 1, 1, nullptr)), "");
		EXPECT_NE(refusal_of(poison_record(0, 181, 1, nullptr)), "");
		EXPECT_NE(refusal_of(poison_record(0, 0, 1, nullptr)), "");
		EXPECT_NE(refusal_of(poison_record(0, 1, 31, nullptr)), "");
		EXPECT_NE(refusal_of(poison_record(0, 1, -1, nullptr)), "");
	}

	TEST_F(MonsterPoisonTest, APenaltyOutOfItsRangeIsRefused)
	{
		const auto refusal = [this](int amount, const std::string& rounds)
		{
			return refusal_of(
				poison_record(0, 1, 0, penalty_record(amount, rounds)));
		};
		EXPECT_EQ(refusal(1, "1"), "");
		EXPECT_EQ(refusal(20, "1d4"), "");

		EXPECT_NE(refusal(0, "1"), "");
		EXPECT_NE(refusal(21, "1"), "");
		// The least roll of 1d4-1 is no round at all.
		EXPECT_NE(refusal(1, "1d4-1"), "");
		EXPECT_NE(
			refusal(1, "d4").find("not a dice expression: d4"),
			std::string::npos);
	}

	// With neither hit points nor a penalty there is nothing to inject.
	TEST_F(MonsterPoisonTest, APoisonThatDoesNothingIsRefused)
	{
		EXPECT_NE(refusal_of(poison_record(0, 1, 0, nullptr)), "");
	}

	// Death works at once and takes everything, so any other part would never
	// be read.
	TEST_F(MonsterPoisonTest, ADeadlyPoisonHoldsOnlyItsSave)
	{
		EXPECT_EQ(refusal_of(deadly_record(19)), "");
		EXPECT_NE(refusal_of(deadly_record(20)), "");

		nlohmann::json delayed = deadly_record(0);
		delayed.at("onset_rounds") = 1;
		EXPECT_NE(refusal_of(delayed), "");
		nlohmann::json wounding = deadly_record(0);
		wounding.at("hit_points_lost") = 1;
		EXPECT_NE(refusal_of(wounding), "");
		nlohmann::json penalizing = deadly_record(0);
		penalizing.at("penalty") = penalty_record(1, "1");
		EXPECT_NE(refusal_of(penalizing), "");
	}

	// Read back as JSON, so a writer and a reader wrong in the same way cannot
	// agree.
	TEST_F(MonsterPoisonTest, ASaveWritesThePoisonAsTheRecordHoldsIt)
	{
		mock.monsterRegistry.save(edited.string());

		std::ifstream saved(edited);
		const nlohmann::json root = nlohmann::json::parse(saved);
		EXPECT_EQ(
			root.at("spider_small").at("poison"),
			poison_record(2, 1, 0, penalty_record(1, "1d4+1")));
		EXPECT_EQ(
			root.at("spider_giant").at("poison"),
			poison_record(1, 15, 15, nullptr));
		EXPECT_EQ(root.at("spider_weaver").at("poison"), deadly_record(0));
		EXPECT_TRUE(root.at("goblin").at("poison").is_null());
	}

	// A new poison is one the file can hold as it is.
	TEST_F(MonsterPoisonTest, TheEditorGivesAndTakesAPoison)
	{
		MonsterEditorModel model = editing("goblin");
		EXPECT_EQ(model.field_value(Field::POISON), "no");

		model.field_toggle(Field::POISON);
		EXPECT_EQ(model.field_value(Field::POISON), "yes");
		expect_same(
			as_loaded(model, "goblin"),
			{ 0, false, 1, 1, std::nullopt });

		model.field_toggle(Field::POISON);
		EXPECT_EQ(model.field_value(Field::POISON), "no");
		EXPECT_FALSE(as_loaded(model, "goblin").has_value());
	}

	// Made deadly, a poison keeps its save and nothing else.
	TEST_F(MonsterPoisonTest, TheEditorMakesAPoisonDeadlyAndBack)
	{
		MonsterEditorModel model = editing("spider_small");
		EXPECT_EQ(model.field_value(Field::POISON_DEADLY), "no");

		model.field_toggle(Field::POISON_DEADLY);
		EXPECT_EQ(model.field_value(Field::POISON_DEADLY), "yes");
		expect_same(
			as_loaded(model, "spider_small"),
			{ 2, true, 0, 0, std::nullopt });

		model.field_toggle(Field::POISON_DEADLY);
		expect_same(
			as_loaded(model, "spider_small"),
			{ 2, false, 1, 1, std::nullopt });
	}

	TEST_F(MonsterPoisonTest, TheEditorShowsAndStepsAPoisonsNumbers)
	{
		MonsterEditorModel model = editing("spider_giant");
		EXPECT_EQ(model.field_value(Field::POISON_SAVE), "+1");
		EXPECT_EQ(model.field_value(Field::POISON_ONSET), "15");
		EXPECT_EQ(model.field_value(Field::POISON_HIT_POINTS), "15");
		EXPECT_EQ(model.field_value(Field::POISON_PENALTY), "none");
		EXPECT_EQ(model.field_value(Field::POISON_PENALTY_ROUNDS), "");

		model.field_adjust(Field::POISON_SAVE, -3);
		model.field_adjust(Field::POISON_ONSET, 5);
		model.field_adjust(Field::POISON_HIT_POINTS, -4);
		model.field_adjust(Field::POISON_PENALTY, 2);
		EXPECT_EQ(model.field_value(Field::POISON_SAVE), "-2");
		EXPECT_EQ(model.field_value(Field::POISON_PENALTY), "2");
		expect_same(
			as_loaded(model, "spider_giant"),
			{ -2, false, 20, 11, PoisonPenalty{ 2, { 0, 0, 1 } } });
	}

	TEST_F(MonsterPoisonTest, TheEditorTakesAPenaltysRoundsAsText)
	{
		MonsterEditorModel model = editing("spider_small");
		EXPECT_EQ(model.field_value(Field::POISON_PENALTY_ROUNDS), "1d4+1");

		const auto refusal = [&](const char* text)
		{
			return model.text_refusal(ctx, Field::POISON_PENALTY_ROUNDS, text);
		};
		EXPECT_EQ(refusal("d4"), "not a dice expression: d4");
		EXPECT_EQ(refusal("1d4-1"), "a penalty lasts at least 1 round");
		ASSERT_EQ(refusal("2d6"), std::nullopt);

		model.field_set_string(Field::POISON_PENALTY_ROUNDS, "2d6");
		expect_same(
			as_loaded(model, "spider_small"),
			{ 2, false, 1, 0, PoisonPenalty{ 1, { 2, 6, 0 } } });

		model.field_toggle(Field::POISON_DEADLY);
		EXPECT_EQ(refusal("2d6"), "there is no penalty to last that long");
	}

	TEST_F(MonsterPoisonTest, TheEditorStopsAtEachEndOfARange)
	{
		MonsterEditorModel model = editing("spider_giant");
		const auto step_every_number = [&](int delta)
		{
			model.field_adjust(Field::POISON_SAVE, delta);
			model.field_adjust(Field::POISON_ONSET, delta);
			model.field_adjust(Field::POISON_PENALTY, delta);
			model.field_adjust(Field::POISON_HIT_POINTS, delta);
		};

		step_every_number(1000);
		expect_same(
			as_loaded(model, "spider_giant"),
			{ 19, false, 180, 30, PoisonPenalty{ 20, { 0, 0, 1 } } });

		step_every_number(-1000);
		expect_same(
			as_loaded(model, "spider_giant"),
			{ -19, false, 1, 1, std::nullopt });
	}

	// The hairy spider's penalty is all its poison does, so the last point of
	// it stays until there is a hit point to take.
	TEST_F(MonsterPoisonTest, TheEditorLeavesNoPoisonThatDoesNothing)
	{
		MonsterEditorModel model = editing("spider_small");
		model.field_adjust(Field::POISON_HIT_POINTS, -1);
		EXPECT_EQ(model.field_value(Field::POISON_HIT_POINTS), "0");
		model.field_adjust(Field::POISON_PENALTY, -1);
		EXPECT_EQ(model.field_value(Field::POISON_PENALTY), "1");
		EXPECT_EQ(model.field_value(Field::POISON_PENALTY_ROUNDS), "1d4+1");

		model.field_adjust(Field::POISON_HIT_POINTS, 1);
		model.field_adjust(Field::POISON_PENALTY, -1);
		EXPECT_EQ(model.field_value(Field::POISON_PENALTY), "none");
		model.field_adjust(Field::POISON_HIT_POINTS, -1);
		EXPECT_EQ(model.field_value(Field::POISON_HIT_POINTS), "1");
	}

	// A monster with no poison, and a deadly poison past its save, have nothing
	// to show or to step.
	TEST_F(MonsterPoisonTest, ARowWithNoUseCannotBeChangedInTheEditor)
	{
		const auto expect_unused = [](MonsterEditorModel& model, Field field)
		{
			model.field_adjust(field, 1);
			EXPECT_EQ(model.field_value(field), "-");
		};
		MonsterEditorModel weaver = editing("spider_weaver");
		MonsterEditorModel goblin = editing("goblin");
		for (MonsterEditorModel* model : { &weaver, &goblin })
		{
			expect_unused(*model, Field::POISON_ONSET);
			expect_unused(*model, Field::POISON_HIT_POINTS);
			expect_unused(*model, Field::POISON_PENALTY);
		}
		expect_unused(goblin, Field::POISON_SAVE);
		goblin.field_toggle(Field::POISON_DEADLY);
		EXPECT_EQ(goblin.field_value(Field::POISON_DEADLY), "-");

		expect_same(
			as_loaded(weaver, "spider_weaver"),
			{ 0, true, 0, 0, std::nullopt });
		EXPECT_FALSE(as_loaded(goblin, "goblin").has_value());
	}

	// end of file: MonsterPoisonTest.cpp

} // namespace CppRL
