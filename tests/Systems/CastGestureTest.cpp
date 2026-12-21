// file: CastGestureTest.cpp
// When the player's casting gesture plays. A spell the player casts plays it,
// toward the creature the spell picked or the player's own tile when it picked
// none; a monster's casting moves the player not at all. The test builds a
// Renderer of its own, which records the gesture without a window, and reads it
// back through Renderer::get_player_motion.
//
// Facing rows come from Facing.h's file block: 0 is south, then
// counterclockwise on screen, so 2 is east.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=CastGestureTest.*

#include <gtest/gtest.h>

#include <memory>
#include <string_view>

#include "src/Actor.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/GameContext.h"
#include "src/Player.h"
#include "src/PlayerMotion.h"
#include "src/Renderer.h"
#include "src/SpellAnimations.h"
#include "src/SpellSystem.h"
#include "src/TileRef.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{
	namespace
	{
		// Facing rows, from Facing.h's file block.
		constexpr int FACING_SOUTH_ROW{ 0 };
		constexpr int FACING_EAST_ROW{ 2 };
	} // namespace

	class CastGestureTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			mock.player = std::make_unique<Player>(Vector2D{ 5, 5 });
			ctx = mock.to_game_context();
			ctx.renderer = &renderer;
		}

		// Casts the spell from memory, as the spell menu does.
		void cast(std::string_view key, Creature& caster)
		{
			const auto casting_spent = [](GameContext&) {};
			SpellSystem::cast_spell_by_key(
				key,
				caster,
				SpellSource::MEMORIZED,
				casting_spent,
				ctx);
		}

		[[nodiscard]] const PlayerMotion& motion() const
		{
			return renderer.get_player_motion();
		}

		MockGameContext mock{};
		GameContext ctx{};
		Renderer renderer{};
		Creature kobold{
			Vector2D{ 9, 5 },
			ActorData{ TileRef{}, "kobold", ColorPairId::WHITE_BLACK },
		};
	};

	// Sleep with no creature in sight still spends the spell, and the player
	// is seen casting it.
	TEST_F(CastGestureTest, SleepWithNobodyInSightStillGestures)
	{
		cast("sleep", *mock.player);

		EXPECT_EQ(motion().action, PlayerAction::CAST);
	}

	// Hold Person with no creature in sight, the same.
	TEST_F(CastGestureTest, HoldPersonWithNobodyInSightStillGestures)
	{
		cast("hold_person", *mock.player);

		EXPECT_EQ(motion().action, PlayerAction::CAST);
	}

	// A spell on the caster plays the gesture where the player stands, keeping
	// the facing.
	TEST_F(CastGestureTest, ASpellOnThePlayerGesturesInPlace)
	{
		cast("invisibility", *mock.player);

		EXPECT_EQ(motion().action, PlayerAction::CAST);
		EXPECT_EQ(motion().facing.row(), FACING_SOUTH_ROW);
	}

	// The gesture turns the player toward a target off its own tile.
	TEST_F(CastGestureTest, TheGestureFacesItsTarget)
	{
		SpellAnimations::player_cast(*mock.player, kobold.position, ctx);

		EXPECT_EQ(motion().action, PlayerAction::CAST);
		EXPECT_EQ(motion().facing.row(), FACING_EAST_ROW);
	}

	// A monster casting toward the player plays nothing.
	TEST_F(CastGestureTest, AMonsterCastingPlaysNothing)
	{
		SpellAnimations::player_cast(kobold, mock.player->position, ctx);

		EXPECT_EQ(motion().action, PlayerAction::IDLE);
		EXPECT_FALSE(motion().tracked);
	}

	// A monster's spell leaves the player standing.
	TEST_F(CastGestureTest, AMonstersSpellLeavesThePlayerStill)
	{
		cast("invisibility", kobold);

		EXPECT_EQ(motion().action, PlayerAction::IDLE);
		EXPECT_FALSE(motion().tracked);
	}
} // namespace CppRL
