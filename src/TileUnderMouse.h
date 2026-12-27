#pragma once

// file: TileUnderMouse.h
//
// Which tile of the map the mouse means. A click and the hover text both ask
// here, so the tile that is named is the tile that is walked to.
//
// Usage:
//
//   const std::optional<Vector2D> tile = tile_under_mouse(ctx);
//   if (!tile)
//   {
//       return;   // the mouse is on a panel, on the minimap or off the map
//   }

#include <optional>

#include "Vector2D.h"

namespace CppRL
{

	struct GameContext;

	// The tile of the map drawn under the mouse, known to the player or not.
	// None where something covers the map, which is the panels at the bottom
	// and the open minimap, and none beyond the map's edge. None without a
	// renderer.
	//
	// Example, at a tile size of 64 with the camera at the map's corner:
	//   tile_under_mouse(ctx);   // -> { 2, 1 }, the mouse at pixel 130, 70
	//   tile_under_mouse(ctx);   // -> std::nullopt, the mouse on the log
	[[nodiscard]] std::optional<Vector2D> tile_under_mouse(
		const GameContext& ctx);

} // namespace CppRL
