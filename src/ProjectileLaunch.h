// file: ProjectileLaunch.h
//
// Where, when and as what a projectile leaves its shooter, relative to the
// shooter's tile. AnimationSystem::spawn_projectile takes one. A default
// launch leaves the tile's centre at once as a glowing missile, as spells
// and monster missiles do; PlayerMotion::release computes one that leaves
// the player's hand as an arrow or a sling stone.
//
// Example:
//   animSystem.spawn_projectile(from, to, ProjectileLaunch{}, ...);
//   // -> a glowing missile from the centre of from, immediately
//
//   const ProjectileLaunch shot =
//       PlayerMotion::release({ 4, 0 }, false, false);   // shoot east
//   // -> across 0.3125, down -0.270312, delay 0.16, look ARROW
#pragma once

namespace CppRL
{
	// How a projectile is drawn in flight.
	enum class ProjectileLook
	{
		// The missile tile, glowing and trailing sparks.
		SPELL,
		// A shaft with a head and fletching, from a bow or crossbow.
		ARROW,
		// A small stone, from a sling.
		STONE
	};

	// Where, when and as what a projectile leaves its shooter. See the file
	// block.
	struct ProjectileLaunch
	{
		// Tiles right of the shooter's tile centre.
		float across{ 0.0f };
		// Tiles down from the shooter's tile centre.
		float down{ 0.0f };
		// Seconds after the shot starts that the projectile appears.
		float delay{ 0.0f };
		// How the projectile is drawn.
		ProjectileLook look{ ProjectileLook::SPELL };
	};
} // namespace CppRL
