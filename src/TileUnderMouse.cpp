// file: TileUnderMouse.cpp
#include <cassert>
#include <optional>

#include <raylib.h>

#include "GameContext.h"
#include "Gui.h"
#include "InputSystem.h"
#include "Map.h"
#include "Minimap.h"
#include "Renderer.h"
#include "TileUnderMouse.h"
#include "Vector2D.h"

namespace CppRL
{

	std::optional<Vector2D> tile_under_mouse(const GameContext& ctx)
	{
		assert(ctx.map && "tile_under_mouse: called without a map");
		assert(ctx.minimap && "tile_under_mouse: called without a minimap");
		assert(
			ctx.inputSystem &&
			"tile_under_mouse: called without an inputSystem");
		if (!ctx.renderer)
		{
			return std::nullopt;
		}

		const Renderer& renderer = *ctx.renderer;
		const ::Vector2 pointer = GetMousePosition();
		const Vector2D pixel{
			static_cast<int>(pointer.x),
			static_cast<int>(pointer.y),
		};
		// The map is drawn from the window's top down to the panels.
		const bool isOnMapView = pixel.x >= 0 && pixel.y >= 0 &&
			pixel.x < renderer.get_screen_width() &&
			pixel.y < hud_top(renderer);
		if (!isOnMapView || ctx.minimap->covers(pixel, *ctx.map, renderer))
		{
			return std::nullopt;
		}

		const Vector2D tile = ctx.inputSystem->get_mouse_world_tile(
			renderer.get_camera_x(),
			renderer.get_camera_y(),
			renderer.get_tile_size());
		if (!ctx.map->is_in_bounds(tile))
		{
			return std::nullopt;
		}
		return tile;
	}

} // namespace CppRL
