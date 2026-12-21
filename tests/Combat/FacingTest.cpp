// file: FacingTest.cpp
// Which way a figure faces and what the viewer sees of it, and the walk
// frame's flip to the other foot.
//
// Expected values are computed from screen geometry. The viewer looks from
// the south, down the screen, so an arm is near when the side holding it
// points down the screen, and both arms are near when the figure faces the
// viewer.
//
// tests/Combat/facing_mutations.json plants one fault per rule.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=Facing.*:WalkFrame.*

#include <gtest/gtest.h>

#include <array>
#include <cmath>

#include "src/Facing.h"
#include "src/PlayerMotion.h"
#include "src/Vector2D.h"

namespace CppRL
{
	namespace
	{
		// One step in each of the eight directions, in the sheets' row order.
		constexpr std::array<Vector2D, FACING_COUNT> STEPS{
			Vector2D{ 0, 1 },
			Vector2D{ 1, 1 },
			Vector2D{ 1, 0 },
			Vector2D{ 1, -1 },
			Vector2D{ 0, -1 },
			Vector2D{ -1, -1 },
			Vector2D{ -1, 0 },
			Vector2D{ -1, 1 },
		};

		struct ScreenVector
		{
			double right{};
			double down{};
		};

		// Where an arm points on screen, from the step the figure faces.
		// Facing south, the right arm is on the screen's left.
		ScreenVector right_side_of(Vector2D step)
		{
			const double length = std::hypot(step.x, step.y);
			return { -step.y / length, step.x / length };
		}

		// The viewer looks from the south: a side pointing down the screen is
		// near, and facing the viewer brings both arms forward.
		bool is_near(ScreenVector side, Vector2D step)
		{
			constexpr double tolerance{ 1e-9 };
			if (side.down > tolerance)
			{
				return true;
			}
			return std::abs(side.down) <= tolerance && step.y > 0;
		}
	} // namespace

	TEST(Facing, EachStepFacesItsSheetRow)
	{
		for (size_t row = 0; row < STEPS.size(); ++row)
		{
			EXPECT_EQ(facing_toward(STEPS[row]).row(), static_cast<int>(row))
				<< "step " << STEPS[row].x << "," << STEPS[row].y;
		}
	}

	TEST(Facing, AStillTargetFacesSouth)
	{
		EXPECT_EQ(facing_toward({ 0, 0 }).row(), 0);
	}

	TEST(Facing, MirroringSwapsEastAndWestAndKeepsNorthAndSouth)
	{
		for (size_t row = 0; row < STEPS.size(); ++row)
		{
			const Vector2D flipped{ -STEPS[row].x, STEPS[row].y };
			EXPECT_EQ(
				facing_toward(STEPS[row]).mirrored(),
				facing_toward(flipped))
				<< "row " << row;
		}
	}

	TEST(Facing, TheBackShowsWhenTheStepPointsUpTheScreen)
	{
		for (size_t row = 0; row < STEPS.size(); ++row)
		{
			EXPECT_EQ(facing_toward(STEPS[row]).shows_back(), STEPS[row].y < 0)
				<< "row " << row;
		}
	}

	TEST(Facing, AnArmIsNearWhenItsSidePointsAtTheViewer)
	{
		for (size_t row = 0; row < STEPS.size(); ++row)
		{
			const Vector2D step = STEPS[row];
			const ScreenVector right = right_side_of(step);
			const ScreenVector left{ -right.right, -right.down };
			const Facing facing = facing_toward(step);
			EXPECT_EQ(facing.is_right_arm_near(), is_near(right, step))
				<< "right arm, row " << row;
			EXPECT_EQ(facing.is_left_arm_near(), is_near(left, step))
				<< "left arm, row " << row;
		}
	}

	TEST(WalkFrame, StandingHasNoOtherFoot)
	{
		EXPECT_TRUE(WalkFrame{}.is_standing());
		EXPECT_TRUE(WalkFrame{}.mirrored().is_standing());
	}

	TEST(WalkFrame, MirroringMovesToTheSameMomentOfTheOtherFoot)
	{
		const int steps = WALK_FRAMES_PER_STEP;
		for (int column = 1; column <= 2 * steps; ++column)
		{
			const int stepOffset = (column - 1) % steps;
			const int otherFootStart = column <= steps ? steps + 1 : 1;
			const WalkFrame mirrored = WalkFrame{ column }.mirrored();
			EXPECT_FALSE(mirrored.is_standing());
			EXPECT_EQ(mirrored.column(), otherFootStart + stepOffset)
				<< "column " << column;
		}
	}
} // namespace CppRL
