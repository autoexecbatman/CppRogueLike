// file: PlayerMotionTest.cpp
// The player's animation state: where a shot leaves the hand, which way the
// figure turns, how long an action shows and how a step plays.
//
// Expected launch points are derived here from the poses in tools/fighter,
// in metres, and export_human.py's camera: 32 pixels a metre, looking down
// from 3.55 m, ten metres away, at a point 0.88 m up. A hand at (across,
// forward, up) in the figure's frame lands at across * cos + forward * sin to
// the right and up + slant * (forward * cos - across * sin) down the screen,
// with the angle measured from south. The timings are the
// design's: a shot shows for 0.32 seconds, a cast for 0.44, and a step plays
// four frames in 0.2 seconds.
//
// tests/Combat/player_motion_mutations.json plants one fault per behaviour.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=PlayerMotion.*

#include <gtest/gtest.h>

#include <array>
#include <cmath>

#include "src/Facing.h"
#include "src/PlayerMotion.h"
#include "src/ProjectileLaunch.h"
#include "src/Vector2D.h"

namespace CppRL
{
	namespace
	{
		// export_human.py's scale: a tile is two metres.
		constexpr float PIXELS_PER_METRE{ 32.0f };
		constexpr float FIGURE_PIXELS{ 2.0f * PIXELS_PER_METRE };
		// Its camera drops 3.55 - 0.88 m over ten; these are that slope's
		// sine and cosine.
		constexpr float CAMERA_SLANT{ 0.258f };
		constexpr float CAMERA_UPRIGHT{ 0.966f };
		constexpr float CAMERA_HEIGHT{ 0.88f };

		// How far above the tile's centre a height in metres shows; up the
		// screen is negative.
		constexpr float up_screen(float height)
		{
			return (CAMERA_HEIGHT - height) * PIXELS_PER_METRE * CAMERA_UPRIGHT;
		}

		// The arrow's rest at shot frame three: archery.py's bow hand at
		// (0.156, -0.625, 1.325), and 0.052 along a bow that leans 0.15.
		constexpr float STAVE_ACROSS{ 0.156f * PIXELS_PER_METRE };
		constexpr float STAVE_FORWARD{ 0.625f * PIXELS_PER_METRE };
		constexpr float STAVE_UP{ up_screen(1.325f + 0.052f) };
		// shots.py's throwing hand at (-0.20, -0.56, 1.42), at frame three.
		constexpr float SLING_ACROSS{ -0.20f * PIXELS_PER_METRE };
		constexpr float SLING_FORWARD{ 0.56f * PIXELS_PER_METRE };
		constexpr float SLING_UP{ up_screen(1.42f) };
		// A dwarf is drawn this fraction of a human's height, feet down.
		constexpr float DWARF_SCALE{ 0.84f };
		// A launch point's tolerance in tiles: an eighth of a sheet pixel.
		constexpr float LAUNCH_TOLERANCE{ 0.002f };

		// Seconds a shot and a cast show; a shot releases halfway through.
		constexpr double SHOT_SECONDS{ 0.32 };
		constexpr double CAST_SECONDS{ 0.44 };
		// Seconds one step of the walk takes, over WALK_FRAMES_PER_STEP frames.
		constexpr double STEP_SECONDS{ 0.20 };
		constexpr double SECONDS_PER_WALK_FRAME{ STEP_SECONDS /
			WALK_FRAMES_PER_STEP };

		// Where a hand lands on screen, in tiles from the tile's centre, for
		// a figure facing east (cos 0, sin 1) or north (cos -1, sin 0).
		float east_across(float forward)
		{
			return forward / FIGURE_PIXELS;
		}

		float east_down(float across, float up)
		{
			return (up - CAMERA_SLANT * across) / FIGURE_PIXELS;
		}

		float north_across(float across)
		{
			return -across / FIGURE_PIXELS;
		}

		float north_down(float forward, float up)
		{
			return (up - CAMERA_SLANT * forward) / FIGURE_PIXELS;
		}

		// A dwarf's figure shrinks toward its feet, half a tile below the
		// centre, so a point's distance above the feet shrinks with it.
		float dwarf_down(float humanDown)
		{
			constexpr float feet{ 0.5f };
			return feet + (humanDown - feet) * DWARF_SCALE;
		}
	} // namespace

	TEST(PlayerMotion, ShotLeavesTheBracedHandOnTheReleaseFrame)
	{
		// East: forward is screen right, the left hand points up the screen.
		const ProjectileLaunch east =
			PlayerMotion::release({ 4, 0 }, false, false);
		EXPECT_FLOAT_EQ(east.across, east_across(STAVE_FORWARD));
		EXPECT_NEAR(
			east.down,
			east_down(STAVE_ACROSS, STAVE_UP),
			LAUNCH_TOLERANCE);
		EXPECT_FLOAT_EQ(east.delay, static_cast<float>(SHOT_SECONDS / 2));
		EXPECT_EQ(east.look, ProjectileLook::ARROW);

		// North: the left hand is on the screen's left, forward is up.
		const ProjectileLaunch north =
			PlayerMotion::release({ 0, -3 }, false, false);
		EXPECT_NEAR(north.across, north_across(STAVE_ACROSS), LAUNCH_TOLERANCE);
		EXPECT_NEAR(
			north.down,
			north_down(STAVE_FORWARD, STAVE_UP),
			LAUNCH_TOLERANCE);
	}

	TEST(PlayerMotion, SlingStoneLeavesTheSwingingHand)
	{
		const ProjectileLaunch sling =
			PlayerMotion::release({ 0, -3 }, false, true);
		EXPECT_NEAR(sling.across, north_across(SLING_ACROSS), LAUNCH_TOLERANCE);
		EXPECT_NEAR(
			sling.down,
			north_down(SLING_FORWARD, SLING_UP),
			LAUNCH_TOLERANCE);
		EXPECT_EQ(sling.look, ProjectileLook::STONE);
	}

	TEST(PlayerMotion, DwarfHandSitsLowerOnAFigureShrunkTowardItsFeet)
	{
		const ProjectileLaunch dwarf =
			PlayerMotion::release({ 0, -3 }, true, false);
		const float humanDown = north_down(STAVE_FORWARD, STAVE_UP);
		EXPECT_NEAR(dwarf.across, north_across(STAVE_ACROSS), LAUNCH_TOLERANCE);
		EXPECT_NEAR(dwarf.down, dwarf_down(humanDown), LAUNCH_TOLERANCE);
	}

	TEST(PlayerMotion, TurnsToAllEightTargetsAndHoldsAfterTheSwing)
	{
		// One target per facing, in the sheets' row order from south.
		constexpr std::array<Vector2D, FACING_COUNT> targets{
			Vector2D{ 4, 5 },
			Vector2D{ 5, 5 },
			Vector2D{ 5, 4 },
			Vector2D{ 5, 3 },
			Vector2D{ 4, 3 },
			Vector2D{ 3, 3 },
			Vector2D{ 3, 4 },
			Vector2D{ 3, 5 },
		};
		PlayerMotion motion;
		const Vector2D origin{ 4, 4 };
		for (size_t row = 0; row < targets.size(); ++row)
		{
			// Each swing starts a second after the last, so the last has ended.
			const double start = static_cast<double>(row);
			motion.start(PlayerAction::MELEE, origin, targets[row], start);
			EXPECT_TRUE(motion.update(origin, start).is_standing());
			EXPECT_EQ(motion.facing.row(), static_cast<int>(row));
			EXPECT_EQ(motion.action, PlayerAction::MELEE);
			// Past the swing, the figure is idle and still faces the target.
			motion.update(origin, start + SHOT_SECONDS + 0.01);
			EXPECT_EQ(motion.action, PlayerAction::IDLE);
			EXPECT_EQ(motion.facing.row(), static_cast<int>(row));
		}
	}

	TEST(PlayerMotion, RangedAndSpellTargetsUseNearestOctant)
	{
		PlayerMotion motion;
		const Vector2D origin{ 9, 9 };
		// Six east and one north is nearer east than northeast.
		motion.start(PlayerAction::SHOOT, origin, { 15, 8 }, 0);
		EXPECT_EQ(motion.facing.row(), 2);
		// Three west and five north is nearer northwest than north.
		motion.start(PlayerAction::CAST, origin, { 6, 4 }, 1);
		EXPECT_EQ(motion.facing.row(), 5);
		// A spell on oneself keeps the facing.
		motion.start(PlayerAction::CAST, origin, origin, 2);
		EXPECT_EQ(motion.facing.row(), 5);
	}

	TEST(PlayerMotion, ACastShowsLongerThanAShot)
	{
		PlayerMotion motion;
		const Vector2D origin{ 4, 4 };
		// Between the two lengths a cast still shows and a shot has ended.
		const double between = (SHOT_SECONDS + CAST_SECONDS) / 2;
		motion.start(PlayerAction::CAST, origin, { 4, 1 }, 0);
		motion.update(origin, between);
		EXPECT_EQ(motion.action, PlayerAction::CAST);
		motion.update(origin, CAST_SECONDS + 0.01);
		EXPECT_EQ(motion.action, PlayerAction::IDLE);

		motion.start(PlayerAction::SHOOT, origin, { 4, 1 }, 10);
		motion.update(origin, 10 + between);
		EXPECT_EQ(motion.action, PlayerAction::IDLE);
	}

	TEST(PlayerMotion, AStepPlaysItsFramesInOrderThenStands)
	{
		PlayerMotion motion;
		motion.update({ 5, 5 }, 0);
		const double stepStart = 1;
		const int firstColumn = motion.update({ 6, 5 }, stepStart).column();
		ASSERT_GE(firstColumn, 1);
		// Sample each frame at its middle, clear of the frame boundaries.
		for (int frame = 0; frame < WALK_FRAMES_PER_STEP; ++frame)
		{
			const double middle =
				stepStart + (frame + 0.5) * SECONDS_PER_WALK_FRAME;
			EXPECT_EQ(
				motion.update({ 6, 5 }, middle).column(),
				firstColumn + frame)
				<< "frame " << frame;
		}
		EXPECT_TRUE(motion.update({ 6, 5 }, stepStart + STEP_SECONDS + 0.01)
				.is_standing());
	}

	TEST(PlayerMotion, ConsecutiveStepsAlternateFeet)
	{
		PlayerMotion motion;
		motion.update({ 5, 5 }, 0);
		// One block of frames per foot: columns 1 to 4 and 5 to 8.
		const int firstFoot = motion.update({ 6, 5 }, 1).column();
		const int secondFoot = motion.update({ 7, 5 }, 2).column();
		const int thirdFoot = motion.update({ 8, 5 }, 3).column();
		EXPECT_EQ(std::abs(secondFoot - firstFoot), WALK_FRAMES_PER_STEP);
		EXPECT_EQ(thirdFoot, firstFoot);
	}

	TEST(PlayerMotion, AttackInterruptsWalkAndNextStepTakesOver)
	{
		PlayerMotion motion;
		motion.update({ 2, 2 }, 0);
		EXPECT_FALSE(motion.update({ 3, 2 }, .1).is_standing());
		// Swinging west stops the step and turns the figure.
		motion.start(PlayerAction::MELEE, { 3, 2 }, { 2, 2 }, .12);
		EXPECT_TRUE(motion.update({ 3, 2 }, .13).is_standing());
		EXPECT_EQ(motion.facing.row(), 6);
		// A step north ends the swing and turns the figure again.
		EXPECT_FALSE(motion.update({ 3, 1 }, .18).is_standing());
		EXPECT_EQ(motion.action, PlayerAction::IDLE);
		EXPECT_EQ(motion.facing.row(), 4);
		// A jump of several tiles stands the figure facing south.
		EXPECT_TRUE(motion.update({ 8, 8 }, .21).is_standing());
		EXPECT_EQ(motion.facing.row(), 0);
	}
} // namespace CppRL
