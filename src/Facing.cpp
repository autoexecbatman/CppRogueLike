// file: Facing.cpp
//
// The bodies of Facing's functions and of facing_toward. The contracts and
// examples are on the declarations in Facing.h.
#include <cassert>
#include <cmath>
#include <numbers>

#include "Facing.h"
#include "Vector2D.h"

namespace CppRL
{
	Facing::Facing(int turns) :
		eighthTurns{ turns }
	{
		assert(turns >= 0 && turns < FACING_COUNT && "Facing: no such facing");
	}

	int Facing::row() const noexcept
	{
		return eighthTurns;
	}

	Facing Facing::mirrored() const
	{
		return Facing{ (FACING_COUNT - eighthTurns) % FACING_COUNT };
	}

	double Facing::angle() const noexcept
	{
		return eighthTurns * 2 * std::numbers::pi / FACING_COUNT;
	}

	bool Facing::shows_back() const noexcept
	{
		return eighthTurns >= 3 && eighthTurns <= 5;
	}

	bool Facing::is_right_arm_near() const noexcept
	{
		return eighthTurns <= 3;
	}

	bool Facing::is_left_arm_near() const noexcept
	{
		return eighthTurns == 0 || eighthTurns >= 5;
	}

	Facing facing_toward(Vector2D delta)
	{
		// atan2 of x over y measures from south, counterclockwise on screen.
		const double angle = std::atan2(delta.x, delta.y);
		const double facingAngle = 2 * std::numbers::pi / FACING_COUNT;
		const int signedTurns =
			static_cast<int>(std::round(angle / facingAngle));
		// West of south comes out negative; wrap it into 0 to FACING_COUNT - 1.
		return Facing{ (signedTurns + FACING_COUNT) % FACING_COUNT };
	}
} // namespace CppRL
