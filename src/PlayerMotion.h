// file: PlayerMotion.h
//
// How the player's figure is animated: which way it faces, which walk frame
// to draw, and what attack or spell it is showing. It is visual state only;
// no game rule reads it. The Renderer owns one PlayerMotion, calls update()
// every frame with the player's tile, and calls start() when an attack, shot
// or spell resolves. release() places an arrow or sling stone at the hand.
//
// Example:
//   PlayerMotion motion;
//   motion.update({ 5, 5 }, 10.0).column();   // -> 0, standing, first frame
//   motion.update({ 6, 5 }, 10.0).column();   // -> 5, a step east begins
//   motion.facing.row();                      // -> 2, east
//
//   motion.start(PlayerAction::SHOOT, { 6, 5 }, { 6, 1 }, 12.0);
//   motion.facing.row();                      // -> 4, turned north to shoot
//   motion.duration();                        // -> 0.32 seconds
//
//   PlayerMotion::release({ 4, 0 }, false, false);   // a human shoots east
//   // -> across 0.3125, down -0.260938, delay 0.16, look ARROW
#pragma once

#include "Facing.h"
#include "ProjectileLaunch.h"
#include "Vector2D.h"

namespace CppRL
{
	// Frames in one walk step; a walk cycle is two steps, one for each foot.
	inline constexpr int WALK_FRAMES_PER_STEP{ 4 };
	// A tile in the pixels of tools/fighter/export_human.py's sheets, which
	// draw 32 to the metre.
	inline constexpr float FIGURE_RENDER_PIXELS{ 64.0f };
	// A dwarf's drawn height as a fraction of a human's, feet on the floor.
	inline constexpr float DWARF_SPRITE_HEIGHT{ 0.84f };

	// What the figure is showing besides walking.
	enum class PlayerAction
	{
		// Standing or walking.
		IDLE,
		// A melee swing.
		MELEE,
		// A bow, crossbow or sling shot.
		SHOOT,
		// A spell being cast.
		CAST
	};

	// Which column of a layer's walk block to draw: 0 stands still, and
	// 1 to 8 are two steps of WALK_FRAMES_PER_STEP frames, one per foot.
	//
	// Example:
	//   WalkFrame{}.is_standing();            // -> true
	//   WalkFrame{ 2 }.mirrored().column();   // -> 6, the other foot
	//   WalkFrame{ 9 };                       // asserts: no ninth column
	class WalkFrame
	{
	private:
		// The sheet column within the walk block.
		int frameColumn{ 0 };

	public:
		// Standing still.
		//
		// Example:
		//   WalkFrame{}.column();   // -> 0
		WalkFrame() = default;

		// The frame at a walk column, 0 to 2 * WALK_FRAMES_PER_STEP.
		//
		// Example:
		//   WalkFrame{ 3 }.column();   // -> 3
		//   WalkFrame{ 9 };            // asserts: no ninth column
		explicit WalkFrame(int column);

		// The sheet column to draw.
		//
		// Example:
		//   WalkFrame{ 3 }.column();   // -> 3
		[[nodiscard]] int column() const noexcept;

		// Whether this is the standing frame, column 0.
		//
		// Example:
		//   WalkFrame{}.is_standing();      // -> true
		//   WalkFrame{ 3 }.is_standing();   // -> false
		[[nodiscard]] bool is_standing() const noexcept;

		// The same moment on the other foot, for a flipped sprite. Standing
		// has no other foot and stays standing.
		//
		// Example:
		//   WalkFrame{ 2 }.mirrored().column();   // -> 6
		//   WalkFrame{ 7 }.mirrored().column();   // -> 3
		//   WalkFrame{}.mirrored().column();      // -> 0
		[[nodiscard]] WalkFrame mirrored() const;
	};

	// The player's animation state. A target can die and be removed before
	// the next frame, so start() stores its direction at the instant the
	// action resolves.
	struct PlayerMotion
	{
		// The player's tile at the last update() or start().
		Vector2D tile{};
		// Whether tile holds a real position: false until update() or start().
		bool tracked{};
		// The way the figure faces.
		Facing facing{};
		// The walk column before the current step's first frame: 0 or
		// WALK_FRAMES_PER_STEP, alternating feet.
		int strideStart{};
		// Game clock seconds when the current step began; -1 for none.
		double stepTime{ -1.0 };
		// Game clock seconds when the current action began; -1 for none.
		double actionTime{ -1.0 };
		// The action being shown.
		PlayerAction action{ PlayerAction::IDLE };

		// Shows action next, aimed from tile from at tile to, beginning at
		// game clock now, and stops any walk. A target on the figure's own
		// tile, as a spell cast on oneself, leaves the facing as it was.
		//
		// Example:
		//   motion.start(PlayerAction::SHOOT, { 7, 5 }, { 7, 1 }, 12.0);
		//   motion.facing.row();   // -> 4, north
		//   motion.start(PlayerAction::CAST, { 7, 5 }, { 7, 5 }, 13.0);
		//   motion.facing.row();   // -> 4, unchanged
		void start(PlayerAction next, Vector2D from, Vector2D to, double now);

		// Where a shot toward delta leaves the shooter's hand, and when.
		// A bow or crossbow shot leaves the left hand, a sling stone the
		// right; a dwarf's hand sits lower, as its figure is shorter.
		//
		// Example:
		//   PlayerMotion::release({ 4, 0 }, false, false);   // human, east
		//   // -> across 0.3125, down -0.260938, delay 0.16, look ARROW
		//   PlayerMotion::release({ 0, -3 }, true, false);   // dwarf, north
		//   // -> across -0.078125, down -0.190375, delay 0.16, look ARROW
		//   PlayerMotion::release({ 0, -3 }, false, true);   // sling, north
		//   // -> across 0.1, down -0.333656, delay 0.16, look STONE
		static ProjectileLaunch release(
			Vector2D delta,
			bool isDwarf,
			bool isSling);

		// Seconds the current action is shown: a cast's length for a cast, a
		// shot's for anything else, a melee swing included.
		//
		// Example:
		//   motion.start(PlayerAction::CAST, { 7, 5 }, { 7, 5 }, 13.0);
		//   motion.duration();   // -> 0.44
		//   motion.action = PlayerAction::IDLE;
		//   motion.duration();   // -> 0.32
		double duration() const;

		// Follows the player to pos at game clock now and returns the walk
		// frame to draw. A move of one tile starts a step on the other foot
		// and ends any action; a longer move, as down stairs, resets all
		// state and faces south. An action ends after duration() seconds.
		//
		// Example:
		//   motion.update({ 5, 5 }, 10.0).column();    // -> 0, first sight
		//   motion.update({ 6, 5 }, 10.0).column();    // -> 5, step east
		//   motion.update({ 6, 5 }, 10.12).column();   // -> 7, mid-step
		//   motion.update({ 6, 5 }, 10.25).column();   // -> 0, step done
		//   motion.update({ 20, 20 }, 14.05).column(); // -> 0, a jump
		//   motion.facing.row();                       // -> 0, south
		WalkFrame update(Vector2D pos, double now);
	};
} // namespace CppRL
