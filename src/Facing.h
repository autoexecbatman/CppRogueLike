// file: Facing.h
//
// Which of eight ways a figure faces, in the order the sprite sheets stack
// their rows: 0 is south, then counterclockwise on screen through east at
// 2, north at 4 and west at 6. Make one with facing_toward, draw its row(),
// and ask it which parts of the figure the viewer sees. The viewer looks
// from the south, down the screen.
//
// Example:
//   const Facing east = facing_toward({ 3, 0 });   // a target 3 tiles east
//   east.row();                 // -> 2, the sheet row to draw
//   east.mirrored().row();      // -> 6, a flipped sprite shows west
//   east.shows_back();          // -> false
//   east.is_right_arm_near();   // -> true, the right side points south
//   east.is_left_arm_near();    // -> false, drawn behind the body
//   Facing{ 9 };                // asserts: there is no ninth facing
#pragma once

#include "Vector2D.h"

namespace CppRL
{
	// The number of facings, and of rows in each layer's block.
	inline constexpr int FACING_COUNT{ 8 };

	// One of eight facings, as an eighth turn from south. See the file block.
	class Facing
	{
	private:
		// Eighth turns counterclockwise from south.
		int eighthTurns{ 0 };

	public:
		// Facing south, toward the viewer.
		//
		// Example:
		//   Facing{}.row();   // -> 0
		Facing() = default;

		// The facing turns eighth turns from south, 0 to FACING_COUNT - 1.
		//
		// Example:
		//   Facing{ 6 }.row();   // -> 6, west
		//   Facing{ 9 };         // asserts: there is no ninth facing
		explicit Facing(int turns);

		// The row of this facing within a layer's block of FACING_COUNT rows.
		//
		// Example:
		//   facing_toward({ 3, 0 }).row();   // -> 2, east
		[[nodiscard]] int row() const noexcept;

		// The facing a horizontally flipped sprite shows: east and west swap,
		// south and north stay.
		//
		// Example:
		//   Facing{ 2 }.mirrored().row();   // -> 6, east becomes west
		//   Facing{}.mirrored().row();      // -> 0, south stays south
		[[nodiscard]] Facing mirrored() const;

		// Radians counterclockwise on screen from south.
		//
		// Example:
		//   Facing{ 2 }.angle();   // -> 1.5708, a quarter turn
		//   Facing{}.angle();      // -> 0
		[[nodiscard]] double angle() const noexcept;

		// Northeast, north and northwest turn the back to the viewer.
		//
		// Example:
		//   Facing{ 4 }.shows_back();   // -> true, north
		//   Facing{ 2 }.shows_back();   // -> false, east
		[[nodiscard]] bool shows_back() const noexcept;

		// Whether the right arm is drawn in front of the body: facing the
		// viewer, or with the right side toward the viewer, south to northeast.
		//
		// Example:
		//   Facing{ 2 }.is_right_arm_near();   // -> true, east
		//   Facing{ 4 }.is_right_arm_near();   // -> false, north
		[[nodiscard]] bool is_right_arm_near() const noexcept;

		// Whether the left arm is drawn in front of the body: facing the
		// viewer, or with the left side toward the viewer, northwest to
		// southwest.
		//
		// Example:
		//   Facing{ 6 }.is_left_arm_near();   // -> true, west
		//   Facing{ 2 }.is_left_arm_near();   // -> false, east
		[[nodiscard]] bool is_left_arm_near() const noexcept;

		// Two facings are equal when they face the same way.
		//
		// Example:
		//   facing_toward({ 3, 0 }) == facing_toward({ 1, 0 });   // -> true
		//   facing_toward({ 3, 0 }) == Facing{ 6 };               // -> false
		[[nodiscard]] bool operator==(const Facing&) const = default;
	};

	// The facing nearest the direction of delta; a zero delta faces south.
	//
	// Example:
	//   facing_toward({ 3, 0 }).row();     // -> 2, east
	//   facing_toward({ -2, -2 }).row();   // -> 5, northwest
	//   facing_toward({ 0, 0 }).row();     // -> 0, south
	Facing facing_toward(Vector2D delta);
} // namespace CppRL
