#pragma once

// file: EditorColors.h
// The colours every editor shares.
//
// Usage, in a hint bar:
//   renderer.draw_text_color(where, *saveError, SAVE_FAILED_COLOR);

#include <raylib.h>

namespace CppRL
{

	// A refused save, text or removal.
	inline constexpr Color SAVE_FAILED_COLOR{ 255, 90, 90, 255 };

} // namespace CppRL
