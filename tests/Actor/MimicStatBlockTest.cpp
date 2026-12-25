// file: MimicStatBlockTest.cpp
// The mimic: 9 or 10 Hit Dice, THAC0 11, a smash for 3-12, morale 16, and 2,000
// experience at 9 Hit Dice or 3,000 at 10. It first appears at depth 6, beside
// the monsters of the same THAC0 and experience.
//
// It is built from monsters.json like every other monster, and its Ai puts on
// its first disguise once it is whole. The scripted rolls are taken in the
// order the data path draws them: one 3d6 for each of the six scores
// (Constitution read on the large column), the number of hit dice, then each
// hit die.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=MimicStatBlockTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string_view>
#include <vector>

#include "src/Actor.h"
#include "src/Ai.h"
#include "src/AiMimic.h"
#include "src/Creature.h"
#include "src/GameContext.h"
#include "src/MonsterCreator.h"
#include "src/MonsterFactory.h"
#include "src/MonsterRegistry.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		// A large creature rolling 15 has Constitution 18, worth 4 a die.
		constexpr int CONSTITUTION_BONUS_PER_DIE = 4;
		constexpr int HIT_DIE_ROLLED = 1;

		bool lists(
			const std::vector<MonsterPercentage>& distribution,
			std::string_view name)
		{
			auto is_named = [name](const MonsterPercentage& entry)
			{
				return entry.name == name;
			};
			return std::ranges::any_of(distribution, is_named);
		}
	} // namespace

	class MimicStatBlockTest : public ::testing::Test
	{
	protected:
		void SetUp() override { ctx = mock.to_game_context(); }

		// The six scores, then how many hit dice, then a 1 on each of them.
		void script_a_mimic_of(int hitDice)
		{
			for (
				const int roll :
				{ 3, 3, 3, 3, 3, 3, 5, 5, 5, 1, 1, 1, 1, 1, 1, 1, 1, 1 })
			{
				mock.dice.set_next_roll(roll);
			}
			mock.dice.set_next_roll(hitDice);
			for (int die = 0; die < hitDice; ++die)
			{
				mock.dice.set_next_roll(HIT_DIE_ROLLED);
			}
		}

		// A mimic built from its record, as the spawn table builds one.
		std::unique_ptr<Creature> build_a_mimic()
		{
			return MonsterCreator::create(Vector2D{ 0, 0 }, "mimic", ctx);
		}

		MockGameContext mock{};
		GameContext ctx{};
	};

	TEST_F(MimicStatBlockTest, NineHitDiceMakeANinthLevelMimicWorthTwoThousand)
	{
		script_a_mimic_of(9);
		const auto mimic = build_a_mimic();

		EXPECT_EQ(mimic->get_creature_level(), 9);
		EXPECT_EQ(
			mimic->get_max_hp(),
			9 * (HIT_DIE_ROLLED + CONSTITUTION_BONUS_PER_DIE));
		EXPECT_EQ(mimic->get_xp(), 2000);
	}

	TEST_F(MimicStatBlockTest, TenHitDiceMakeATenthLevelMimicWorthThreeThousand)
	{
		script_a_mimic_of(10);
		const auto mimic = build_a_mimic();

		EXPECT_EQ(mimic->get_creature_level(), 10);
		EXPECT_EQ(
			mimic->get_max_hp(),
			10 * (HIT_DIE_ROLLED + CONSTITUTION_BONUS_PER_DIE));
		EXPECT_EQ(mimic->get_xp(), 3000);
	}

	TEST_F(MimicStatBlockTest, ItHitsAtElevenAndSmashesForThreeToTwelve)
	{
		script_a_mimic_of(9);
		const auto mimic = build_a_mimic();

		EXPECT_EQ(mimic->get_thaco(), 11);
		EXPECT_EQ(mimic->get_armor_class(), 7);
		// 3-12 is 3d4.
		EXPECT_EQ(mimic->attacker->get_damage_info().displayRoll, "3d4");
	}

	// A mimic holds on a 2d10 of 16 or less.
	TEST_F(MimicStatBlockTest, ItsMoraleIsSixteen)
	{
		EXPECT_EQ(mock.monsterRegistry.get_params("mimic").morale, 16);
	}

	TEST_F(MimicStatBlockTest, ItFirstAppearsAtDepthSix)
	{
		EXPECT_FALSE(lists(
			MonsterFactory::get_current_distribution(5, mock.monsterRegistry),
			"mimic"));
		EXPECT_TRUE(lists(
			MonsterFactory::get_current_distribution(6, mock.monsterRegistry),
			"mimic"));
	}

	// Built from data, it is already disguised when it first stands on the map:
	// it wears one of the appearances its Ai offers, under that appearance's
	// name, and does not block the way a creature does.
	TEST_F(MimicStatBlockTest, ItIsBuiltWearingADisguise)
	{
		script_a_mimic_of(9);
		const auto mimic = build_a_mimic();

		ASSERT_TRUE(mimic->ai);
		EXPECT_EQ(mimic->ai->get_ai_type(), AiType::MIMIC);
		const std::vector<Disguise> disguises = Appearance::build_mimic_list(
			*ctx.contentRegistry,
			*ctx.itemRegistry);
		const auto wears = [&mimic](const Disguise& disguise)
		{
			return disguise.name == mimic->actorData.name;
		};
		EXPECT_TRUE(std::ranges::any_of(disguises, wears))
			<< "the mimic stands as \"" << mimic->actorData.name
			<< "\", which is no disguise";
		EXPECT_FALSE(mimic->has_state(ActorState::BLOCKS))
			<< "a disguised mimic blocks like a creature";
	}

	// end of file: MimicStatBlockTest.cpp

} // namespace CppRL
