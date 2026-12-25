// file: SpellProgressionTest.cpp
// The spell progression tables, and the one number a level-up may announce from them.
//
// Both tables run from 1st to 20th level. The rows below come from outside the
// game's own tables, so a wrong number there fails here.
//
// highest_spell_level is what the level-up message reads, the same shape as the
// cleric's highest_turnable_hit_dice: one place that answers "what can this
// caster reach", asked rather than recomputed.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=SpellProgressionTest.*

#include <gtest/gtest.h>

#include <cctype>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "src/Actor.h"
#include "src/ArmorClass.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/CreatureClass.h"
#include "src/DataManager.h"
#include "src/ExperienceReward.h"
#include "src/HealthPool.h"
#include "src/LevelUpSystem.h"
#include "src/MessageSystem.h"
#include "src/SpellRegistry.h"
#include "src/SpellSystem.h"
#include "src/TileRef.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		// A wizard's slots per spell level, one row per level from 1 to 20.
		const std::vector<std::vector<int>> WIZARD_SLOTS = {
			{ 1 },
			{ 2 },
			{ 2, 1 },
			{ 3, 2 },
			{ 4, 2, 1 },
			{ 4, 2, 2 },
			{ 4, 3, 2, 1 },
			{ 4, 3, 3, 2 },
			{ 4, 3, 3, 2, 1 },
			{ 4, 4, 3, 2, 2 },
			{ 4, 4, 4, 3, 3 },
			{ 4, 4, 4, 4, 4, 1 },
			{ 5, 5, 5, 4, 4, 2 },
			{ 5, 5, 5, 4, 4, 2, 1 },
			{ 5, 5, 5, 5, 5, 2, 1 },
			{ 5, 5, 5, 5, 5, 3, 2, 1 },
			{ 5, 5, 5, 5, 5, 3, 3, 2 },
			{ 5, 5, 5, 5, 5, 3, 3, 2, 1 },
			{ 5, 5, 5, 5, 5, 3, 3, 3, 1 },
			{ 5, 5, 5, 5, 5, 4, 3, 3, 2 },
		};

		// A priest's slots, one row per level from 1 to 20.
		const std::vector<std::vector<int>> PRIEST_SLOTS = {
			{ 1 },
			{ 2 },
			{ 2, 1 },
			{ 3, 2 },
			{ 3, 3, 1 },
			{ 3, 3, 2 },
			{ 3, 3, 2, 1 },
			{ 3, 3, 3, 2 },
			{ 4, 4, 3, 2, 1 },
			{ 4, 4, 3, 3, 2 },
			{ 5, 4, 4, 3, 2, 1 },
			{ 6, 5, 5, 3, 2, 2 },
			{ 6, 6, 6, 4, 2, 2 },
			{ 6, 6, 6, 5, 3, 2, 1 },
			{ 6, 6, 6, 6, 4, 2, 1 },
			{ 7, 7, 7, 6, 4, 3, 1 },
			{ 7, 7, 7, 7, 5, 3, 2 },
			{ 8, 8, 8, 8, 6, 4, 2 },
			{ 9, 9, 8, 8, 6, 4, 2 },
			{ 9, 9, 9, 8, 7, 5, 2 },
		};
	} // namespace

	// Wisdom 18 is used wherever a case is about the table's own reach rather
	// than about the Wisdom gate: it opens the sixth and seventh spell levels,
	// so nothing is withheld.
	class SpellProgressionTest : public ::testing::Test
	{
	protected:
		void SetUp() override { dataManager.load_all_data(messages); }

		static constexpr int UNGATED_WISDOM = 18;

		DataManager dataManager{};
		MessageSystem messages{};
	};

	TEST_F(SpellProgressionTest, EveryWizardLevelGrantsItsSlots)
	{
		for (int level = 1; level <= 20; ++level)
		{
			EXPECT_EQ(
				SpellSystem::progression_slots(CasterClass::WIZARD, level),
				WIZARD_SLOTS.at(static_cast<std::size_t>(level) - 1))
				<< "wizard level " << level;
		}
	}

	TEST_F(SpellProgressionTest, EveryPriestLevelGrantsItsSlots)
	{
		for (int level = 1; level <= 20; ++level)
		{
			EXPECT_EQ(
				SpellSystem::progression_slots(CasterClass::CLERIC, level),
				PRIEST_SLOTS.at(static_cast<std::size_t>(level) - 1))
				<< "priest level " << level;
		}
	}

	// The number a level-up announces is the number the table grants, so the
	// two cannot come apart - which is the whole defect this replaces.
	TEST_F(SpellProgressionTest, TheHighestSpellLevelIsWhatTheTableGrants)
	{
		for (int level = 1; level <= 20; ++level)
		{
			EXPECT_EQ(
				SpellSystem::highest_spell_level(
					CasterClass::WIZARD,
					level,
					UNGATED_WISDOM,
					dataManager),
				static_cast<int>(
					WIZARD_SLOTS.at(static_cast<std::size_t>(level) - 1)
						.size()))
				<< "wizard level " << level;
			EXPECT_EQ(
				SpellSystem::highest_spell_level(
					CasterClass::CLERIC,
					level,
					UNGATED_WISDOM,
					dataManager),
				static_cast<int>(
					PRIEST_SLOTS.at(static_cast<std::size_t>(level) - 1)
						.size()))
				<< "priest level " << level;
		}
	}

	// A wizard's sixth spell level comes at 12th and the seventh at 14th, so
	// the reach cannot be worked out as (level + 1) / 2, which gives a sixth at
	// 11th.
	TEST_F(
		SpellProgressionTest,
		AWizardReachesSixthLevelSpellsAtTwelfthNotEleventh)
	{
		EXPECT_EQ(
			SpellSystem::highest_spell_level(
				CasterClass::WIZARD,
				10,
				UNGATED_WISDOM,
				dataManager),
			5);
		EXPECT_EQ(
			SpellSystem::highest_spell_level(
				CasterClass::WIZARD,
				11,
				UNGATED_WISDOM,
				dataManager),
			5)
			<< "11th grants no new level";
		EXPECT_EQ(
			SpellSystem::highest_spell_level(
				CasterClass::WIZARD,
				12,
				UNGATED_WISDOM,
				dataManager),
			6);
		EXPECT_EQ(
			SpellSystem::highest_spell_level(
				CasterClass::WIZARD,
				13,
				UNGATED_WISDOM,
				dataManager),
			6)
			<< "13th grants no new level";
		EXPECT_EQ(
			SpellSystem::highest_spell_level(
				CasterClass::WIZARD,
				14,
				UNGATED_WISDOM,
				dataManager),
			7);
	}

	// A caster past the table's last row keeps what 20th level gave it rather
	// than growing forever, and a non-caster has nothing at any level.
	TEST_F(
		SpellProgressionTest,
		PastTwentiethTheTableHoldsAndANonCasterHasNothing)
	{
		EXPECT_EQ(
			SpellSystem::highest_spell_level(
				CasterClass::WIZARD,
				25,
				UNGATED_WISDOM,
				dataManager),
			SpellSystem::highest_spell_level(
				CasterClass::WIZARD,
				20,
				UNGATED_WISDOM,
				dataManager));
		EXPECT_EQ(
			SpellSystem::highest_spell_level(
				CasterClass::CLERIC,
				25,
				UNGATED_WISDOM,
				dataManager),
			SpellSystem::highest_spell_level(
				CasterClass::CLERIC,
				20,
				UNGATED_WISDOM,
				dataManager));

		EXPECT_EQ(
			SpellSystem::highest_spell_level(
				CasterClass::NONE,
				10,
				UNGATED_WISDOM,
				dataManager),
			0);
		EXPECT_TRUE(
			SpellSystem::progression_slots(CasterClass::NONE, 10).empty());
	}

	// The announcement itself: a level-up says so only when the table opened
	// something.
	class SpellAnnouncementTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			ctx = mock.to_game_context();
			ctx.dataManager = &dataManager;
			dataManager.load_all_data(messages);
		}

		// Levels a fresh caster and reports what spell level it was told it had
		// reached, or 0 for no such message.
		int announced_level_at(CreatureClass creatureClass, int newLevel)
		{
			return announced_level_at(creatureClass, newLevel, 18);
		}

		// Wisdom matters to a priest: the sixth and seventh spell levels each
		// ask for a score of their own.
		int announced_level_at(
			CreatureClass creatureClass,
			int newLevel,
			int wisdom)
		{
			Creature caster{
				Vector2D{ 0, 0 },
				ActorData{ TileRef{}, "caster", ColorPairId::WHITE_BLACK },
			};
			caster.set_wisdom(wisdom);
			caster.healthPool = std::make_unique<HealthPool>(50);
			caster.armorClass = std::make_unique<ArmorClass>(10);
			caster.experienceReward = std::make_unique<ExperienceReward>(0);
			caster.set_creature_class(creatureClass);
			caster.set_creature_level(newLevel);

			const std::size_t before = mock.messages.get_stored_message_count();
			LevelUpSystem::apply_level_up_benefits(caster, newLevel, ctx);

			for (
				std::size_t index = before;
				index < mock.messages.get_stored_message_count();
				++index)
			{
				const auto& parts = mock.messages.get_attack_message_at(index);
				bool isSpellMessage = false;
				for (const auto& part : parts)
				{
					if (part.text.find("New spell level!") != std::string::npos)
					{
						isSpellMessage = true;
					}
				}
				if (!isSpellMessage)
				{
					continue;
				}
				for (const auto& part : parts)
				{
					const std::string& text = part.text;
					if (!text.empty() &&
						std::isdigit(static_cast<unsigned char>(text.front())))
					{
						return std::stoi(text);
					}
				}
			}
			return 0;
		}

		// Whether any message this level-up produced contains that text.
		bool said(
			CreatureClass creatureClass,
			int newLevel,
			std::string_view fragment)
		{
			Creature caster{
				Vector2D{ 0, 0 },
				ActorData{ TileRef{}, "caster", ColorPairId::WHITE_BLACK },
			};
			caster.set_wisdom(18);
			caster.healthPool = std::make_unique<HealthPool>(50);
			caster.armorClass = std::make_unique<ArmorClass>(10);
			caster.experienceReward = std::make_unique<ExperienceReward>(0);
			caster.set_creature_class(creatureClass);
			caster.set_creature_level(newLevel);

			const std::size_t before = mock.messages.get_stored_message_count();
			LevelUpSystem::apply_level_up_benefits(caster, newLevel, ctx);

			for (
				std::size_t index = before;
				index < mock.messages.get_stored_message_count();
				++index)
			{
				for (
					const auto& part :
					mock.messages.get_attack_message_at(index))
				{
					if (part.text.find(fragment) != std::string::npos)
					{
						return true;
					}
				}
			}
			return false;
		}

		MockGameContext mock{};
		GameContext ctx{};
		DataManager dataManager{};
		MessageSystem messages{};
	};

	// A sixth spell level opens at 12th, and nothing opens at 11th or 13th.
	TEST_F(SpellAnnouncementTest, AWizardIsToldOnlyWhenTheTableOpensALevel)
	{
		EXPECT_EQ(announced_level_at(CreatureClass::WIZARD, 11), 0)
			<< "11th opens nothing";
		EXPECT_EQ(announced_level_at(CreatureClass::WIZARD, 12), 6);
		EXPECT_EQ(announced_level_at(CreatureClass::WIZARD, 13), 0)
			<< "13th opens nothing";
		EXPECT_EQ(announced_level_at(CreatureClass::WIZARD, 14), 7);
	}

	// The cleric gains spell levels on the same terms and was never told at
	// all.
	TEST_F(SpellAnnouncementTest, AClericIsToldOnTheLevelsThatOpenASpellLevel)
	{
		EXPECT_EQ(announced_level_at(CreatureClass::CLERIC, 11), 6);
		EXPECT_EQ(announced_level_at(CreatureClass::CLERIC, 12), 0)
			<< "12th opens nothing";
		EXPECT_EQ(announced_level_at(CreatureClass::CLERIC, 14), 7);
	}

	// A priest short of the Wisdom those rows ask for never reaches them, so it
	// is never told about them however high its level goes.
	TEST_F(
		SpellAnnouncementTest,
		APriestTooUnwiseForASpellLevelIsNotToldAboutIt)
	{
		EXPECT_EQ(announced_level_at(CreatureClass::CLERIC, 11, 16), 0)
			<< "the sixth needs Wisdom 17";
		EXPECT_EQ(announced_level_at(CreatureClass::CLERIC, 11, 17), 6);
		EXPECT_EQ(announced_level_at(CreatureClass::CLERIC, 14, 17), 0)
			<< "the seventh needs Wisdom 18";
		EXPECT_EQ(announced_level_at(CreatureClass::CLERIC, 14, 18), 7);
	}

	// A fighter has no spell table, so it is never told about one - and the
	// levels that used to carry "Your martial prowess improves!" now carry
	// nothing of their own.
	TEST_F(SpellAnnouncementTest, AFighterIsNeverToldAboutSpells)
	{
		for (const int level : { 3, 6, 9, 12 })
		{
			EXPECT_EQ(announced_level_at(CreatureClass::FIGHTER, level), 0)
				<< "level " << level;
		}
	}

	// Three lines used to fire on schedules of their own - every third fighter
	// level, every cleric level from 2nd, every wizard level - and claimed an
	// improvement that had not happened. Their real gains announce themselves
	// where they are applied.
	TEST_F(SpellAnnouncementTest, NoLevelClaimsAnImprovementThatDidNotHappen)
	{
		for (const int level : { 2, 3, 6, 9, 12 })
		{
			EXPECT_FALSE(said(CreatureClass::FIGHTER, level, "martial prowess"))
				<< "level " << level;
			EXPECT_FALSE(said(CreatureClass::CLERIC, level, "divine power"))
				<< "level " << level;
			EXPECT_FALSE(said(CreatureClass::WIZARD, level, "arcane knowledge"))
				<< "level " << level;
		}
	}

	// A priest's bonus spells by Wisdom, which add up row by row: a 1st-level
	// spell at 13 and another at 14, a 2nd at 15 and another at 16, a 3rd at
	// 17, a 4th at 18, and a 1st and a 3rd at 19.
	class PriestSpellsTest : public ::testing::Test
	{
	protected:
		void SetUp() override { dataManager.load_all_data(messages); }

		DataManager dataManager{};
		MessageSystem messages{};
	};

	// The case that can only pass if the rows add up: at Wisdom 15 the two
	// 1st-level bonuses come from rows 13 and 14.
	TEST_F(PriestSpellsTest, WisdomFifteenGivesTwoFirstLevelBonusesAndOneSecond)
	{
		const std::vector<int> bonus =
			SpellSystem::bonus_priest_spells(15, dataManager);

		ASSERT_GE(bonus.size(), 2u);
		EXPECT_EQ(bonus.at(0), 2) << "two 1st-level bonus spells";
		EXPECT_EQ(bonus.at(1), 1) << "one 2nd-level bonus spell";
	}

	TEST_F(PriestSpellsTest, BonusSpellsAccumulateRowByRow)
	{
		EXPECT_TRUE(SpellSystem::bonus_priest_spells(12, dataManager).empty())
			<< "nothing below 13";
		EXPECT_EQ(
			SpellSystem::bonus_priest_spells(13, dataManager),
			(std::vector<int>{ 1 }));
		EXPECT_EQ(
			SpellSystem::bonus_priest_spells(14, dataManager),
			(std::vector<int>{ 2 }));
		EXPECT_EQ(
			SpellSystem::bonus_priest_spells(16, dataManager),
			(std::vector<int>{ 2, 2 }));
		EXPECT_EQ(
			SpellSystem::bonus_priest_spells(17, dataManager),
			(std::vector<int>{ 2, 2, 1 }));
		EXPECT_EQ(
			SpellSystem::bonus_priest_spells(18, dataManager),
			(std::vector<int>{ 2, 2, 1, 1 }));

		// Row 19 adds a 1st and a 3rd.
		EXPECT_EQ(
			SpellSystem::bonus_priest_spells(19, dataManager),
			(std::vector<int>{ 3, 2, 2, 1 }));
	}

	// A bonus spell needs a row of its own level to join: a 1st-level priest
	// has one row of slots, so a 4th-level bonus has nowhere to go.
	TEST_F(PriestSpellsTest, ABonusNeedsARowToLandOn)
	{
		const std::vector<int> atFirst = SpellSystem::get_spell_slots(
			CasterClass::CLERIC,
			1,
			18,
			dataManager);

		ASSERT_EQ(atFirst.size(), 1u)
			<< "1st level grants one row, whatever the Wisdom";
		EXPECT_EQ(atFirst.at(0), 1 + 2)
			<< "one from the level, two 1st-level bonuses";
	}

	// The sixth spell level needs Wisdom 17 and the seventh needs 18.
	TEST_F(
		PriestSpellsTest,
		TheSixthAndSeventhRowsNeedWisdomSeventeenAndEighteen)
	{
		// A priest's first sixth-level slot comes at 11th level.
		EXPECT_EQ(
			SpellSystem::get_spell_slots(
				CasterClass::CLERIC,
				11,
				16,
				dataManager)
				.size(),
			5u)
			<< "Wisdom 16 cannot reach the sixth";
		EXPECT_EQ(
			SpellSystem::get_spell_slots(
				CasterClass::CLERIC,
				11,
				17,
				dataManager)
				.size(),
			6u);

		// 14th is where the seventh first appears.
		EXPECT_EQ(
			SpellSystem::get_spell_slots(
				CasterClass::CLERIC,
				14,
				17,
				dataManager)
				.size(),
			6u)
			<< "Wisdom 17 cannot reach the seventh";
		EXPECT_EQ(
			SpellSystem::get_spell_slots(
				CasterClass::CLERIC,
				14,
				18,
				dataManager)
				.size(),
			7u);
	}

	// Wisdom gives a wizard no bonus spells, and gates none of its rows.
	TEST_F(PriestSpellsTest, AWizardTakesNoWisdomBonusAndNoWisdomGate)
	{
		EXPECT_EQ(
			SpellSystem::get_spell_slots(
				CasterClass::WIZARD,
				12,
				18,
				dataManager),
			SpellSystem::progression_slots(CasterClass::WIZARD, 12));
		EXPECT_EQ(
			SpellSystem::get_spell_slots(
				CasterClass::WIZARD,
				12,
				9,
				dataManager),
			SpellSystem::progression_slots(CasterClass::WIZARD, 12));
	}

	// end of file: SpellProgressionTest.cpp

} // namespace CppRL
