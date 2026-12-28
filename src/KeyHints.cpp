// file: KeyHints.cpp

#include <algorithm>
#include <cassert>
#include <limits>
#include <span>
#include <vector>

#include <raylib.h>

#include "Colors.h"
#include "KeyHints.h"
#include "PanelDrawing.h"
#include "Renderer.h"
#include "Vector2D.h"

namespace CppRL
{

	namespace
	{
		// How much of a cap lies on each side of its name.
		constexpr int KEY_CAP_PADDING = 10;
		constexpr PlateColors KEY_CAP_COLORS{
			.lightEdge = Color{ 92, 72, 54, 255 },
			.darkEdge = Color{ 10, 7, 6, 255 },
			.face = KEY_CAP_FACE,
		};

		// From a cap to its action, from there to the next hint, and from the
		// top of one row of caps to the top of the next.
		constexpr int ACTION_GAP = 10;
		constexpr int HINT_GAP = 24;
		constexpr int CAP_ROW_PITCH = 42;

		// What a panel keeps empty above its caps, and what lies below them,
		// the beam included.
		constexpr int AIR_ABOVE_THE_CAPS = 16;
		constexpr int SPACE_BELOW_THE_CAPS = 52;

		// Between two columns of hints.
		constexpr int COLUMN_GAP = 20;

		// One hint at its place: its cap is as wide as its key needs.
		KeyCap cap_of(
			const Renderer& renderer,
			const KeyHint& hint,
			Vector2D topLeft)
		{
			const int capWidth =
				renderer.measure_text(hint.key) + 2 * KEY_CAP_PADDING;
			return KeyCap{
				.hint = hint,
				.topLeft = topLeft,
				.capWidth = capWidth,
				.width =
					capWidth + ACTION_GAP + renderer.measure_text(hint.action),
			};
		}

		int height_of(std::span<const KeyCap> caps)
		{
			return caps.back().topLeft.y - caps.front().topLeft.y +
				KEY_CAP_HEIGHT;
		}

		// A panel's hints, counted from the top of their first row.
		std::vector<KeyCap> caps_from_zero(
			const Renderer& renderer,
			std::span<const KeyHint> hints,
			int panelWidth)
		{
			const TextColumn column = panel_text_column(0, panelWidth);
			return key_caps(
				renderer,
				hints,
				Vector2D{ column.left, 0 },
				column.width);
		}

		// What a panel needs below its last row of text.
		int space_below_the_text(
			const Renderer& renderer,
			std::span<const KeyHint> hints,
			int panelWidth)
		{
			return AIR_ABOVE_THE_CAPS +
				height_of(caps_from_zero(renderer, hints, panelWidth)) +
				SPACE_BELOW_THE_CAPS;
		}
	} // namespace

	bool KeyCap::contains(int pixelX, int pixelY) const
	{
		return pixelX >= topLeft.x && pixelX < topLeft.x + width &&
			pixelY >= topLeft.y && pixelY < topLeft.y + KEY_CAP_HEIGHT;
	}

	std::vector<KeyCap> key_caps(
		const Renderer& renderer,
		std::span<const KeyHint> hints,
		Vector2D topLeft,
		int width)
	{
		assert(!hints.empty() && "key_caps: there is no hint to place");

		std::vector<KeyCap> caps{};
		Vector2D place = topLeft;
		for (const KeyHint& hint : hints)
		{
			KeyCap cap = cap_of(renderer, hint, place);
			const bool isFirstInItsRow = place.x == topLeft.x;
			if (!isFirstInItsRow && place.x + cap.width > topLeft.x + width)
			{
				place = Vector2D{ topLeft.x, place.y + CAP_ROW_PITCH };
				cap.topLeft = place;
			}
			caps.push_back(cap);
			place.x += cap.width + HINT_GAP;
		}
		return caps;
	}

	std::vector<KeyCap> key_cap_columns(
		const Renderer& renderer,
		std::span<const KeyHint> hints,
		Vector2D topLeft,
		size_t columnCount)
	{
		assert(!hints.empty() && "key_cap_columns: there is no hint to place");
		assert(columnCount > 0 && "key_cap_columns: there is no column");

		const size_t rowsPerColumn =
			(hints.size() + columnCount - 1) / columnCount;
		std::vector<KeyCap> caps{};
		for (const KeyHint& hint : hints)
		{
			caps.push_back(cap_of(renderer, hint, topLeft));
		}

		// How wide a column is shows once all its caps are measured.
		int columnLeft = topLeft.x;
		for (size_t first = 0; first < caps.size(); first += rowsPerColumn)
		{
			const size_t rows = std::min(rowsPerColumn, caps.size() - first);
			const std::span<KeyCap> column =
				std::span{ caps }.subspan(first, rows);
			int widestCap{ 0 };
			int widestAction{ 0 };
			for (const KeyCap& cap : column)
			{
				widestCap = std::max(widestCap, cap.capWidth);
				widestAction = std::max(widestAction, cap.width - cap.capWidth);
			}

			int capTop = topLeft.y;
			for (KeyCap& cap : column)
			{
				cap.topLeft =
					Vector2D{ columnLeft + widestCap - cap.capWidth, capTop };
				capTop += CAP_ROW_PITCH;
			}
			columnLeft += widestCap + widestAction + COLUMN_GAP;
		}
		return caps;
	}

	std::vector<KeyCap> panel_key_caps(
		const Renderer& renderer,
		std::span<const KeyHint> hints,
		Vector2D panelTopLeft,
		int panelWidth,
		int panelHeight)
	{
		std::vector<KeyCap> caps = caps_from_zero(renderer, hints, panelWidth);
		const Vector2D firstRow{
			panelTopLeft.x,
			panelTopLeft.y + panelHeight - SPACE_BELOW_THE_CAPS -
				height_of(caps),
		};
		for (KeyCap& cap : caps)
		{
			cap.topLeft = cap.topLeft + firstRow;
		}
		return caps;
	}

	int key_hints_width(
		const Renderer& renderer,
		std::span<const KeyHint> hints)
	{
		const std::vector<KeyCap> oneRow = key_caps(
			renderer,
			hints,
			Vector2D{ 0, 0 },
			std::numeric_limits<int>::max());
		const KeyCap& last = oneRow.back();
		return last.topLeft.x + last.width;
	}

	int panel_height_with_hints(
		const Renderer& renderer,
		std::span<const KeyHint> hints,
		int panelWidth,
		int rows)
	{
		return panel_text_row_y(0, rows) +
			space_below_the_text(renderer, hints, panelWidth);
	}

	int panel_rows_above_hints(
		const Renderer& renderer,
		std::span<const KeyHint> hints,
		int panelWidth,
		int panelHeight)
	{
		const int textHeight = panelHeight - panel_text_row_y(0, 0) -
			space_below_the_text(renderer, hints, panelWidth);
		return std::max(0, textHeight / UI_TEXT_ROW_PITCH);
	}

	void draw_key_caps(const Renderer& renderer, std::span<const KeyCap> caps)
	{
		for (const KeyCap& cap : caps)
		{
			draw_plate(
				cap.topLeft,
				cap.capWidth,
				KEY_CAP_HEIGHT,
				KEY_CAP_COLORS);
			// The face's letters stand low in their line, so a line that begins
			// where the cap does has them in its middle.
			renderer.draw_text(
				Vector2D{ cap.topLeft.x + KEY_CAP_PADDING, cap.topLeft.y },
				cap.hint.key,
				ColorPairId::WHITE_BLACK);
			renderer.draw_text(
				Vector2D{
					cap.topLeft.x + cap.capWidth + ACTION_GAP,
					cap.topLeft.y,
				},
				cap.hint.action,
				ColorPairId::BROWN_BLACK);
		}
	}

	// end of file: KeyHints.cpp

} // namespace CppRL
