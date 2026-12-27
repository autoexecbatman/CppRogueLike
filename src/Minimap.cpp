// file: Minimap.cpp
#include <algorithm>
#include <cassert>

#include <raylib.h>

#include "GameContext.h"
#include "Map.h"
#include "Minimap.h"
#include "Player.h"
#include "Renderer.h"
#include "Stairs.h"
#include "TileConfig.h"
#include "TileDefinition.h"
#include "Vector2D.h"

namespace CppRL
{

	namespace
	{
		// How much of the window the overlay may take across and down. The
		// pixels per map tile are worked out from this and the map's own size,
		// because a fixed two pixels a tile made a 120x80 map a 240x160 postage
		// stamp in which a single explored room was five pixels across.
		constexpr int MAX_WIDTH_PERCENT = 40;
		// The overlay's share of the window's height, beside the width's above.
		constexpr int MAX_HEIGHT_PERCENT = 55;
		// Pixels from the window's top and right edges to the map, frame
		// included.
		constexpr int PADDING = 8;
		// Pixels the opaque frame extends past the map on every side.
		constexpr int BORDER = 3;

		// Where the minimap lies in the window, its frame included, and how
		// many pixels one tile of the map takes in it.
		struct MinimapPlace
		{
			int left{ 0 };
			int top{ 0 };
			int width{ 0 };
			int height{ 0 };
			int tilePx{ 0 };
		};

		// In the top right corner. The tile takes the largest whole number of
		// pixels that keeps the map inside the overlay's share, so every cell
		// matches.
		MinimapPlace place_of_minimap(const Map& map, const Renderer& renderer)
		{
			const int screenW = renderer.get_screen_width();
			const int screenH = renderer.get_screen_height();
			const int tilePx = std::max(
				1,
				std::min(
					screenW * MAX_WIDTH_PERCENT / 100 / map.get_width(),
					screenH * MAX_HEIGHT_PERCENT / 100 / map.get_height()));
			const int width = map.get_width() * tilePx + 2 * BORDER;
			return MinimapPlace{
				.left = screenW - PADDING + BORDER - width,
				.top = PADDING - BORDER,
				.width = width,
				.height = map.get_height() * tilePx + 2 * BORDER,
				.tilePx = tilePx,
			};
		}
	} // namespace

	void Minimap::toggle() noexcept
	{
		visible = !visible;
	}

	bool Minimap::is_visible() const noexcept
	{
		return visible;
	}

	bool Minimap::covers(
		Vector2D pixel,
		const Map& map,
		const Renderer& renderer) const
	{
		if (!visible)
		{
			return false;
		}
		const MinimapPlace place = place_of_minimap(map, renderer);
		return pixel.x >= place.left && pixel.x < place.left + place.width &&
			pixel.y >= place.top && pixel.y < place.top + place.height;
	}

	void Minimap::render(const GameContext& ctx) const
	{
		assert(
			ctx.tileConfig && "Minimap::render: called without a tileConfig");
		assert(ctx.map && "Minimap::render: called without a map");
		if (!visible || !ctx.renderer || !ctx.player())
		{
			return;
		}

		const Map& map = *ctx.map;
		const MinimapPlace place = place_of_minimap(map, *ctx.renderer);
		const int tilePx = place.tilePx;
		const int originX = place.left + BORDER;
		const int originY = place.top + BORDER;

		// Opaque, with an edge: a translucent backdrop vanishes against
		// unexplored map and leaves no bounds.
		DrawRectangle(
			place.left,
			place.top,
			place.width,
			place.height,
			UI_PANEL_FILL);
		DrawRectangleLines(
			place.left,
			place.top,
			place.width,
			place.height,
			Color{ 120, 120, 150, 255 });

		for (int row = 0; row < map.get_height(); ++row)
		{
			for (int col = 0; col < map.get_width(); ++col)
			{
				Vector2D pos{ col, row };
				if (!map.is_explored(pos))
				{
					continue;
				}

				bool inFov = map.is_in_fov(pos);
				Color cellColor{};

				const TileDefinition& definition =
					ctx.tileConfig->get_tile_definition(map.get_tile_type(pos));
				const TileColor& authored = inFov ?
					definition.minimapVisible :
					definition.minimapRemembered;
				cellColor = Color{
					static_cast<unsigned char>(authored.red),
					static_cast<unsigned char>(authored.green),
					static_cast<unsigned char>(authored.blue),
					static_cast<unsigned char>(authored.alpha),
				};

				DrawRectangle(
					originX + col * tilePx,
					originY + row * tilePx,
					tilePx,
					tilePx,
					cellColor);
			}
		}

		assert(ctx.stairs && "Minimap::render: called without stairs");
		Vector2D stairsPos = ctx.stairs->position;
		if (map.is_explored(stairsPos))
		{
			DrawRectangle(
				originX + stairsPos.x * tilePx - 1,
				originY + stairsPos.y * tilePx - 1,
				tilePx + 2,
				tilePx + 2,
				Color{ 255, 210, 50, 255 });
		}

		Vector2D playerPos = ctx.player()->position;
		DrawRectangle(
			originX + playerPos.x * tilePx - 1,
			originY + playerPos.y * tilePx - 1,
			tilePx + 2,
			tilePx + 2,
			Color{ 255, 255, 0, 255 });
	}

} // namespace CppRL
