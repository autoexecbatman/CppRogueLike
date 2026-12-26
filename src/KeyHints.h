#pragma once

// file: KeyHints.h
//
// The key hints of a screen: which key does what. Each is drawn as a small
// flat key with its name on it, called a cap, and beside it what the key does.
//
// The hints are data, and one function says where each cap stands. What draws
// them and what looks for a click on them both ask that function.
//
// Usage. A screen lists its hints at the top of its .cpp:
//
//   constexpr std::array HINTS{
//       KeyHint{ KeyName::ENTER, "confirm" },
//       KeyHint{ KeyName::ESCAPE, "back" },
//   };
//
// A panel as tall as its text needs leaves room for them under its rows:
//
//   const int height = panel_height_with_hints(renderer, HINTS, 1024, 3);
//   // three rows of text, then the hints, then the bottom beam
//
// A panel of a given height asks how many rows of text are left instead:
//
//   panel_rows_above_hints(renderer, HINTS, 1280, 900);   // -> 22
//
// Then the panel draws them after its frame. A menu does that through
// BaseMenu::menu_draw_key_hints:
//
//   draw_key_caps(
//       renderer,
//       panel_key_caps(renderer, HINTS, Vector2D{ 0, 0 }, 1280, 900));
//
// Text that stands on no panel places its hints itself, with key_caps.
//
// draw_key_caps draws into the frame that is open, between
// Renderer::begin_frame and Renderer::end_frame. The others only calculate,
// but they measure text, so the renderer needs its fonts.

#include <span>
#include <string_view>
#include <vector>

#include <raylib.h>

#include "Vector2D.h"

namespace CppRL
{

	class Renderer;

	// The keys more than one screen names, in the one spelling they all use.
	// A letter is written as it is typed: t and T are two different keys.
	namespace KeyName
	{
		inline constexpr std::string_view ENTER{ "Enter" };
		inline constexpr std::string_view ESCAPE{ "Esc" };
		inline constexpr std::string_view SPACE{ "Space" };
		inline constexpr std::string_view ESCAPE_OR_SPACE{ "Esc / Space" };
		inline constexpr std::string_view UP_OR_DOWN{ "Up / Down" };
		inline constexpr std::string_view LEFT_OR_RIGHT{ "Left / Right" };
	} // namespace KeyName

	// What a key's name is read on, and how tall a cap is.
	inline constexpr Color KEY_CAP_FACE{ 58, 45, 38, 255 };
	inline constexpr int KEY_CAP_HEIGHT = 36;

	// One key and what it does.
	struct KeyHint
	{
		std::string_view key{};
		std::string_view action{};
	};

	// Where one hint stands: its cap, and to the right of it its action.
	struct KeyCap
	{
		KeyHint hint{};
		Vector2D topLeft{};
		// The key alone, and the key with its action.
		int capWidth{ 0 };
		int width{ 0 };

		// Whether a pixel lies on the hint, its action included.
		//
		// Example, for a hint 198 wide at 64, 800:
		//   cap.contains(64, 800);    // -> true
		//   cap.contains(262, 800);   // -> false, one pixel past it
		[[nodiscard]] bool contains(int pixelX, int pixelY) const;
	};

	// Places hints from topLeft to the right. One that would reach past width
	// begins the next row, and one wider than that by itself has a row alone.
	//
	// Example, for the two hints above, which take 198 and 128 pixels:
	//   key_caps(renderer, HINTS, Vector2D{ 64, 800 }, 1152);
	//   // -> at 64, 800 and at 286, 800
	//   key_caps(renderer, HINTS, Vector2D{ 64, 800 }, 200);
	//   // -> at 64, 800 and at 64, 842
	//
	// Refuses, by assertion, an empty list, as every function that takes
	// hints does.
	[[nodiscard]] std::vector<KeyCap> key_caps(
		const Renderer& renderer,
		std::span<const KeyHint> hints,
		Vector2D topLeft,
		int width);

	// Places hints in columns, each filled from top to bottom before the next
	// begins. In every column the caps end at one line and the actions begin
	// at one. topLeft is the corner of the whole.
	//
	// Example, for five hints in two columns:
	//   key_cap_columns(renderer, hints, Vector2D{ 64, 64 }, 2);
	//   // -> the first three in one column, the last two in the next
	//
	// Refuses, by assertion, an empty list and a count of no columns.
	[[nodiscard]] std::vector<KeyCap> key_cap_columns(
		const Renderer& renderer,
		std::span<const KeyHint> hints,
		Vector2D topLeft,
		size_t columnCount);

	// Places a panel's hints over its bottom beam, in the columns of its text.
	// The rest of the arguments are the panel's own.
	//
	// Example, for a panel that fills a window of 1280 by 900:
	//   panel_key_caps(renderer, HINTS, Vector2D{ 0, 0 }, 1280, 900);
	//   // -> the first at 64, 812; the beam begins at 869
	[[nodiscard]] std::vector<KeyCap> panel_key_caps(
		const Renderer& renderer,
		std::span<const KeyHint> hints,
		Vector2D panelTopLeft,
		int panelWidth,
		int panelHeight);

	// How wide a panel's text must be to hold all its hints in one row.
	//
	// Example:
	//   panel_width_for_text(key_hints_width(renderer, HINTS));
	[[nodiscard]] int key_hints_width(
		const Renderer& renderer,
		std::span<const KeyHint> hints);

	// How tall a panel is that holds this many rows of text and its hints.
	//
	// Example, for hints that fit in one row:
	//   panel_height_with_hints(renderer, HINTS, 1024, 3);   // -> 264
	[[nodiscard]] int panel_height_with_hints(
		const Renderer& renderer,
		std::span<const KeyHint> hints,
		int panelWidth,
		int rows);

	// How many rows of text a panel holds above its hints: the inverse of
	// panel_height_with_hints. Zero when it has room for none.
	//
	// Example, for hints that fit in one row:
	//   panel_rows_above_hints(renderer, HINTS, 1024, 264);   // -> 3
	//   panel_rows_above_hints(renderer, HINTS, 1024, 263);   // -> 2
	[[nodiscard]] int panel_rows_above_hints(
		const Renderer& renderer,
		std::span<const KeyHint> hints,
		int panelWidth,
		int panelHeight);

	// Draws each cap with its key's name on it and its action beside it.
	void draw_key_caps(const Renderer& renderer, std::span<const KeyCap> caps);

	// end of file: KeyHints.h

} // namespace CppRL
