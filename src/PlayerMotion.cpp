// file: PlayerMotion.cpp
//
// The bodies of WalkFrame's and PlayerMotion's functions, and the timings
// and hand positions only they use. The contracts and examples are on the
// declarations in PlayerMotion.h.
#include <cassert>
#include <cmath>

#include "Facing.h"
#include "PlayerMotion.h"
#include "ProjectileLaunch.h"
#include "Vector2D.h"

namespace CppRL
{
	namespace
	{
		// A hand's position in the figure's own frame, in render pixels.
		struct HandPosition
		{
			// Toward the figure's left.
			double across{};
			// The way the figure faces.
			double forward{};
			// Up the screen is negative, as in the render's image rows.
			double up{};
		};

		// Seconds a shot is shown; a melee swing takes the same.
		constexpr double SHOT_SECONDS{ 0.32 };
		// Seconds a cast is shown.
		constexpr double CAST_SECONDS{ 0.44 };
		// Seconds one step of the walk takes.
		constexpr double STEP_SECONDS{ 0.20 };
		// The arrow leaves at shot frame three of six, halfway through.
		constexpr double RELEASE_FRACTION{ 0.5 };
		// Copied from tools/fighter's scripts, which own these three: the
		// share of a distance toward the viewer that shows as screen height.
		constexpr double CAMERA_SLANT{ 0.26 };
		// Where the arrow rests on the bow, at archery.py's shot frame three;
		// a crossbow bolt starts there too.
		constexpr HandPosition STAVE_HAND{ 5.0, 20.0, -15.4 };
		// The hand swinging the sling, at shots.py's shot frame three.
		constexpr HandPosition SLING_HAND{ -6.4, 17.9, -16.7 };
		// A tile's centre, in tiles from its top or left edge.
		constexpr double HALF_TILE{ 0.5 };
	} // namespace

	WalkFrame::WalkFrame(int column) :
		frameColumn{ column }
	{
		assert(
			column >= 0 && column <= 2 * WALK_FRAMES_PER_STEP &&
			"WalkFrame: no such walk column");
	}

	int WalkFrame::column() const noexcept
	{
		return frameColumn;
	}

	bool WalkFrame::is_standing() const noexcept
	{
		return frameColumn == 0;
	}

	WalkFrame WalkFrame::mirrored() const
	{
		if (is_standing())
		{
			return *this;
		}
		// Half the cycle on, wrapping from the last column to the first.
		const int walkColumns = 2 * WALK_FRAMES_PER_STEP;
		return WalkFrame{ 1 +
			(frameColumn - 1 + WALK_FRAMES_PER_STEP) % walkColumns };
	}

	void PlayerMotion::start(
		PlayerAction next,
		Vector2D from,
		Vector2D to,
		double now)
	{
		if (from != to)
		{
			facing = facing_toward(to - from);
		}
		tile = from;
		tracked = true;
		stepTime = -1.0;
		actionTime = now;
		action = next;
	}

	ProjectileLaunch PlayerMotion::release(
		Vector2D delta,
		bool isDwarf,
		bool isSling)
	{
		// Turn the hand from the figure's frame onto the screen.
		const double angle = facing_toward(delta).angle();
		const double side = std::cos(angle);
		const double front = std::sin(angle);
		const HandPosition hand = isSling ? SLING_HAND : STAVE_HAND;
		const double horizontal = hand.across * side + hand.forward * front;
		// The hand's offset toward the viewer moves it down the screen.
		const double vertical = hand.up +
			CAMERA_SLANT * (hand.forward * side - hand.across * front);
		// A dwarf shrinks toward its feet, the tile's bottom edge.
		const double scale = isDwarf ? DWARF_SPRITE_HEIGHT : 1.0;
		const double belowFeet = vertical / FIGURE_RENDER_PIXELS - HALF_TILE;
		return {
			static_cast<float>(horizontal / FIGURE_RENDER_PIXELS),
			static_cast<float>(HALF_TILE + belowFeet * scale),
			static_cast<float>(SHOT_SECONDS * RELEASE_FRACTION),
			isSling ? ProjectileLook::STONE : ProjectileLook::ARROW,
		};
	}

	double PlayerMotion::duration() const
	{
		return action == PlayerAction::CAST ? CAST_SECONDS : SHOT_SECONDS;
	}

	WalkFrame PlayerMotion::update(Vector2D pos, double now)
	{
		const Vector2D delta = pos - tile;
		// A first sighting or a jump has no step to animate.
		if (!tracked || std::abs(delta.x) > 1 || std::abs(delta.y) > 1)
		{
			*this = {};
			tracked = true;
		}
		else if (pos != tile)
		{
			facing = facing_toward(delta);
			strideStart = WALK_FRAMES_PER_STEP - strideStart;
			stepTime = now;
			action = PlayerAction::IDLE;
		}
		tile = pos;
		if (now - actionTime >= duration())
		{
			action = PlayerAction::IDLE;
		}
		// Past the step's length the figure stands.
		const double elapsed = now - stepTime;
		if (elapsed >= STEP_SECONDS)
		{
			return WalkFrame{};
		}
		const double framesPerSecond = WALK_FRAMES_PER_STEP / STEP_SECONDS;
		return WalkFrame{ 1 + strideStart +
			static_cast<int>(elapsed * framesPerSecond) };
	}
} // namespace CppRL
