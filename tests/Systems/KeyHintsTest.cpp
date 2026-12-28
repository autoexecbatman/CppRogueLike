// file: KeyHintsTest.cpp
//
// Where a screen's key hints stand and how a cap looks. Hints go in one row
// while they fit and in another when they do not, none reaches past its
// columns, and a panel sized for them keeps them clear of its text and of its
// bottom beam. A cap is a flat key, light on two edges and dark on the other
// two, and no letter touches an edge.
//
// Placing hints measures text, and text needs the game's fonts, so every test
// runs in a child with a hidden window (tests/mocks/HiddenRenderer.h) and skips
// where no OpenGL driver exists, as on the CI runner.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=KeyHintsTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <span>
#include <string_view>
#include <vector>

#include <raylib.h>

#include "src/Colors.h"
#include "src/KeyHints.h"
#include "src/Renderer.h"
#include "src/Vector2D.h"
#include "tests/mocks/HiddenRenderer.h"

namespace CppRL
{

	namespace
	{
		// Every length differs, so two hints that changed places show.
		constexpr std::array HINTS{
			KeyHint{ "Up / Down", "choose an ability" },
			KeyHint{ "Backspace", "take a die back" },
			KeyHint{ "d", "drop" },
			KeyHint{ KeyName::ESCAPE, "back" },
		};

		// Where the sample hints begin. The two numbers differ, so a swap of
		// them shows.
		constexpr Vector2D HINTS_PLACE{ 101, 67 };
		constexpr int WIDE_ENOUGH{ 1150 };

		// The least that keeps two things apart: a cap from its own action, a
		// hint from the next, and hints from the text above or the beam below.
		constexpr int CLEAR_GAP{ 6 };

		// From the top of a cap to the top of the one below it.
		constexpr int CAP_AND_ITS_GAP{ KEY_CAP_HEIGHT + CLEAR_GAP };

		// The most rows of text a panel is tried with.
		constexpr int MOST_ROWS{ 24 };

		// Past the last row of the tallest panel tried here, which reaches
		// below the window.
		constexpr int END_OF_ROWS{ 2 * HIDDEN_WINDOW_HEIGHT };

		// The rows of pixels a hint is on.
		struct Rows
		{
			int first{ 0 };
			int last{ -1 };
		};

		Rows rows_of(const KeyCap& cap)
		{
			Rows rows{ .first = END_OF_ROWS, .last = -1 };
			for (int row = 0; row < END_OF_ROWS; ++row)
			{
				if (cap.contains(cap.topLeft.x, row))
				{
					rows.first = std::min(rows.first, row);
					rows.last = std::max(rows.last, row);
				}
			}
			return rows;
		}

		[[noreturn]] void hints_that_fit_stand_in_one_row()
		{
			HiddenRenderer hidden{};
			const std::vector<KeyCap> caps =
				key_caps(hidden.renderer, HINTS, HINTS_PLACE, WIDE_ENOUGH);
			EXPECT_EQ(caps.size(), HINTS.size());
			EXPECT_EQ(caps.front().topLeft.x, HINTS_PLACE.x);

			const int gap =
				caps.at(1).topLeft.x - caps.at(0).topLeft.x - caps.at(0).width;
			EXPECT_GE(gap, 2 * CLEAR_GAP) << "two hints run together";
			for (size_t index = 0; index < caps.size(); ++index)
			{
				const KeyCap& cap = caps.at(index);
				const std::string_view key = HINTS.at(index).key;
				const std::string_view action = HINTS.at(index).action;
				EXPECT_EQ(cap.hint.key, key);
				EXPECT_EQ(cap.hint.action, action);
				EXPECT_EQ(cap.topLeft.y, HINTS_PLACE.y) << key;
				EXPECT_GE(
					cap.capWidth,
					hidden.renderer.measure_text(key) + 2 * CLEAR_GAP)
					<< key << " has no room on its cap";
				EXPECT_GE(
					cap.width,
					cap.capWidth + CLEAR_GAP +
						hidden.renderer.measure_text(action))
					<< action << " touches its cap";
				if (index > 0)
				{
					const KeyCap& before = caps.at(index - 1);
					EXPECT_EQ(
						cap.topLeft.x,
						before.topLeft.x + before.width + gap)
						<< key;
				}
			}
			EXPECT_EQ(
				key_hints_width(hidden.renderer, HINTS),
				caps.back().topLeft.x + caps.back().width - HINTS_PLACE.x);
			finish_the_child();
		}

		[[noreturn]] void a_hint_that_does_not_fit_begins_a_row()
		{
			HiddenRenderer hidden{};
			const Renderer& renderer = hidden.renderer;
			const int oneRow = key_hints_width(renderer, HINTS);
			const std::vector<KeyCap> fitting =
				key_caps(renderer, HINTS, HINTS_PLACE, oneRow);
			EXPECT_EQ(fitting.back().topLeft.y, HINTS_PLACE.y)
				<< "a row exactly wide enough was broken";

			// One pixel less, and only the last hint moves.
			const std::vector<KeyCap> broken =
				key_caps(renderer, HINTS, HINTS_PLACE, oneRow - 1);
			const KeyCap& lastOfTheFirst = broken.at(HINTS.size() - 2);
			const KeyCap& moved = broken.back();
			EXPECT_EQ(lastOfTheFirst.topLeft.y, HINTS_PLACE.y);
			EXPECT_EQ(moved.topLeft.x, HINTS_PLACE.x);
			EXPECT_GE(
				moved.topLeft.y,
				rows_of(lastOfTheFirst).last + 1 + CLEAR_GAP)
				<< "two rows of caps run together";

			// Room for no hint at all: each has a row, the first stays put.
			const std::vector<KeyCap> stacked =
				key_caps(renderer, HINTS, HINTS_PLACE, 1);
			const int pitch = moved.topLeft.y - HINTS_PLACE.y;
			EXPECT_GT(pitch, UI_TEXT_ROW_PITCH) << "the hint did not move down";
			for (size_t index = 0; index < stacked.size(); ++index)
			{
				EXPECT_EQ(stacked.at(index).topLeft.x, HINTS_PLACE.x);
				EXPECT_EQ(
					stacked.at(index).topLeft.y,
					HINTS_PLACE.y + static_cast<int>(index) * pitch);
			}
			finish_the_child();
		}

		[[noreturn]] void a_pixel_belongs_to_the_hint_it_lies_on()
		{
			HiddenRenderer hidden{};
			const std::vector<KeyCap> caps =
				key_caps(hidden.renderer, HINTS, HINTS_PLACE, WIDE_ENOUGH);
			const KeyCap& cap = caps.at(1);
			const Rows rows = rows_of(cap);
			const int right = cap.topLeft.x + cap.width - 1;
			EXPECT_EQ(rows.first, cap.topLeft.y);
			EXPECT_GE(rows.last, rows.first + UI_TEXT_ROW_PITCH - 1)
				<< "a cap lower than a row of text";
			EXPECT_TRUE(cap.contains(right, rows.last))
				<< "the action belongs to the hint";
			EXPECT_FALSE(cap.contains(right + 1, rows.last));
			EXPECT_FALSE(cap.contains(cap.topLeft.x - 1, rows.first));
			EXPECT_FALSE(cap.contains(cap.topLeft.x, rows.first - 1));
			EXPECT_FALSE(cap.contains(cap.topLeft.x, rows.last + 1));
			finish_the_child();
		}

		// Checks panels of every number of rows, one wide enough for the hints
		// and one where they take a second row.
		[[noreturn]] void a_panel_has_room_for_its_rows_and_its_hints()
		{
			HiddenRenderer hidden{};
			const Renderer& renderer = hidden.renderer;
			const int oneRow =
				panel_width_for_text(key_hints_width(renderer, HINTS));
			for (const int panelWidth : { oneRow, oneRow - 1 })
			{
				for (int rows = 1; rows <= MOST_ROWS; ++rows)
				{
					const int height = panel_height_with_hints(
						renderer,
						HINTS,
						panelWidth,
						rows);
					EXPECT_EQ(
						panel_rows_above_hints(
							renderer,
							HINTS,
							panelWidth,
							height),
						rows);
					EXPECT_EQ(
						panel_rows_above_hints(
							renderer,
							HINTS,
							panelWidth,
							height - 1),
						rows - 1);

					const std::vector<KeyCap> caps = panel_key_caps(
						renderer,
						HINTS,
						HINTS_PLACE,
						panelWidth,
						height);
					const int textEnd = panel_text_row_y(HINTS_PLACE.y, rows);
					const int beam =
						HINTS_PLACE.y + height - GUI_FRAME_BOTTOM_RULE_DEPTH;
					EXPECT_GE(rows_of(caps.front()).first, textEnd + CLEAR_GAP)
						<< "hints touch the text above, " << rows << " rows";
					EXPECT_LT(rows_of(caps.back()).last + CLEAR_GAP, beam)
						<< "hints touch the beam, " << rows << " rows";
					for (const KeyCap& cap : caps)
					{
						EXPECT_GE(
							cap.topLeft.x,
							HINTS_PLACE.x + UI_PANEL_SIDE_BORDER);
						EXPECT_LE(
							cap.topLeft.x + cap.width,
							HINTS_PLACE.x + panelWidth - UI_PANEL_SIDE_BORDER);
					}
				}
			}
			EXPECT_EQ(panel_rows_above_hints(renderer, HINTS, oneRow, 1), 0)
				<< "a panel lower than its hints holds no row";
			finish_the_child();
		}

		// How often a colour stands in a part of a picture, its first and last
		// column and row included.
		int pixels_of(
			Color color,
			const std::vector<Color>& picture,
			Vector2D first,
			Vector2D last)
		{
			int count{ 0 };
			for (int row = first.y; row <= last.y; ++row)
			{
				for (int col = first.x; col <= last.x; ++col)
				{
					if (is_same_colour(pixel_at(picture, col, row), color))
					{
						++count;
					}
				}
			}
			return count;
		}

		[[noreturn]] void a_cap_is_a_flat_key()
		{
			HiddenRenderer hidden{};
			const std::vector<KeyCap> caps =
				key_caps(hidden.renderer, HINTS, HINTS_PLACE, WIDE_ENOUGH);
			const auto draw_caps = [&]()
			{
				draw_key_caps(hidden.renderer, caps);
			};
			const std::vector<Color> picture = picture_of(draw_caps);
			const Color keyColor =
				Renderer::get_color_pair(ColorPairId::WHITE_BLACK).foreground;
			const Color actionColor =
				Renderer::get_color_pair(ColorPairId::BROWN_BLACK).foreground;

			for (const KeyCap& cap : caps)
			{
				const std::string_view key = cap.hint.key;
				const int left = cap.topLeft.x;
				const int right = left + cap.capWidth - 1;
				const int top = cap.topLeft.y;
				const int bottom = rows_of(cap).last;
				const int middleCol = (left + right) / 2;
				const int middleRow = (top + bottom) / 2;
				EXPECT_GT(pixel_at(picture, middleCol, top).r, KEY_CAP_FACE.r)
					<< key << " has no light along its top";
				EXPECT_GT(pixel_at(picture, left, middleRow).r, KEY_CAP_FACE.r)
					<< key << " has no light along its left";
				EXPECT_LT(
					pixel_at(picture, middleCol, bottom).r,
					KEY_CAP_FACE.r)
					<< key << " has no shade along its bottom";
				EXPECT_LT(pixel_at(picture, right, middleRow).r, KEY_CAP_FACE.r)
					<< key << " has no shade along its right";

				// Just inside the edges the face is untouched: no letter
				// reaches them.
				int inner = top;
				while (
					inner < bottom &&
					!is_same_colour(
						pixel_at(picture, left + CLEAR_GAP, inner),
						KEY_CAP_FACE))
				{
					++inner;
				}
				const int edge = inner - top;
				const Vector2D faceFirst{ left + edge, top + edge };
				const Vector2D faceLast{ right - edge, bottom - edge };
				const int faceWidth = faceLast.x - faceFirst.x + 1;
				const int faceHeight = faceLast.y - faceFirst.y + 1;
				EXPECT_EQ(
					pixels_of(
						KEY_CAP_FACE,
						picture,
						faceFirst,
						Vector2D{ faceLast.x, faceFirst.y }),
					faceWidth)
					<< key << " touches its top edge";
				EXPECT_EQ(
					pixels_of(
						KEY_CAP_FACE,
						picture,
						Vector2D{ faceFirst.x, faceLast.y },
						faceLast),
					faceWidth)
					<< key << " touches its bottom edge";
				EXPECT_EQ(
					pixels_of(
						KEY_CAP_FACE,
						picture,
						faceFirst,
						Vector2D{ faceFirst.x, faceLast.y }),
					faceHeight)
					<< key << " touches its left edge";
				EXPECT_EQ(
					pixels_of(
						KEY_CAP_FACE,
						picture,
						Vector2D{ faceLast.x, faceFirst.y },
						faceLast),
					faceHeight)
					<< key << " touches its right edge";

				EXPECT_GT(pixels_of(keyColor, picture, faceFirst, faceLast), 0)
					<< key << " is not on its cap";
				// The action's last letter ends where the hint does.
				const int hintRight = left + cap.width - 1;
				EXPECT_GT(
					pixels_of(
						actionColor,
						picture,
						Vector2D{ hintRight - CLEAR_GAP, top },
						Vector2D{ hintRight, bottom }),
					0)
					<< key << " does not say what it does";
			}
			finish_the_child();
		}

		// Checks some hints stand under one another, the first at top. Their
		// caps end at one line, so their actions begin at one. Returns the
		// first pixel to the right of them all.
		int expect_a_column(std::span<const KeyCap> caps, int left, int top)
		{
			int columnLeft = caps.front().topLeft.x;
			int columnRight{ 0 };
			int lowestTop = top;
			for (const KeyCap& cap : caps)
			{
				EXPECT_EQ(cap.topLeft.y, lowestTop) << cap.hint.key;
				EXPECT_EQ(
					cap.topLeft.x + cap.capWidth,
					caps.front().topLeft.x + caps.front().capWidth)
					<< cap.hint.key;
				columnLeft = std::min(columnLeft, cap.topLeft.x);
				columnRight = std::max(columnRight, cap.topLeft.x + cap.width);
				lowestTop += CAP_AND_ITS_GAP;
			}
			EXPECT_EQ(columnLeft, left);
			return columnRight;
		}

		// Five hints in two columns are three and two, in the order they were
		// given. In more columns than there are hints each has one of its own.
		[[noreturn]] void hints_in_columns_line_up()
		{
			const HiddenRenderer hidden{};
			constexpr std::array FIVE_HINTS{
				KeyHint{ "d", "drop" },
				KeyHint{ "Up / Down", "choose an ability" },
				KeyHint{ KeyName::ESCAPE, "back" },
				KeyHint{ "Backspace", "take a die back" },
				KeyHint{ "g", "pick up" },
			};
			constexpr size_t IN_THE_FIRST_COLUMN{ 3 };
			const std::vector<KeyCap> caps =
				key_cap_columns(hidden.renderer, FIVE_HINTS, HINTS_PLACE, 2);
			exit_unless(
				caps.size() == FIVE_HINTS.size(),
				"a hint is missing or stands twice");
			for (size_t index = 0; index < caps.size(); ++index)
			{
				EXPECT_EQ(caps.at(index).hint.key, FIVE_HINTS.at(index).key);
			}
			const std::span<const KeyCap> all{ caps };
			const int firstEnds = expect_a_column(
				all.first(IN_THE_FIRST_COLUMN),
				HINTS_PLACE.x,
				HINTS_PLACE.y);
			const std::span<const KeyCap> second =
				all.subspan(IN_THE_FIRST_COLUMN);
			const int secondBegins = std::ranges::min(
				second,
				{},
				[](const KeyCap& cap)
				{
					return cap.topLeft.x;
				}).topLeft.x;
			EXPECT_GE(secondBegins, firstEnds + CLEAR_GAP);
			expect_a_column(second, secondBegins, HINTS_PLACE.y);

			// Four of them share two columns evenly.
			const std::vector<KeyCap> even = key_cap_columns(
				hidden.renderer,
				std::span{ FIVE_HINTS }.first(4),
				HINTS_PLACE,
				2);
			EXPECT_EQ(even.at(1).topLeft.y, HINTS_PLACE.y + CAP_AND_ITS_GAP);
			EXPECT_EQ(even.at(2).topLeft.y, HINTS_PLACE.y);

			const std::vector<KeyCap> single =
				key_cap_columns(hidden.renderer, FIVE_HINTS, HINTS_PLACE, 9);
			EXPECT_EQ(single.size(), FIVE_HINTS.size());
			for (const KeyCap& cap : single)
			{
				EXPECT_EQ(cap.topLeft.y, HINTS_PLACE.y) << cap.hint.key;
			}
			finish_the_child();
		}

		// Runs one child and turns its code into a pass, a skip or a failure.
		void expect_child_passes(void (*childBody)())
		{
			const int childExitCode = exit_code_in_child(childBody);
			if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
			{
				GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
			}
			EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED);
		}
	} // namespace

	TEST(KeyHintsTest, HintsThatFitStandInOneRow)
	{
		expect_child_passes(&hints_that_fit_stand_in_one_row);
	}

	TEST(KeyHintsTest, AHintThatDoesNotFitBeginsARow)
	{
		expect_child_passes(&a_hint_that_does_not_fit_begins_a_row);
	}

	TEST(KeyHintsTest, APixelBelongsToTheHintItLiesOn)
	{
		expect_child_passes(&a_pixel_belongs_to_the_hint_it_lies_on);
	}

	TEST(KeyHintsTest, APanelHasRoomForItsRowsAndItsHints)
	{
		expect_child_passes(&a_panel_has_room_for_its_rows_and_its_hints);
	}

	TEST(KeyHintsTest, HintsInColumnsLineUp)
	{
		expect_child_passes(&hints_in_columns_line_up);
	}

	TEST(KeyHintsTest, ACapIsAFlatKey)
	{
		expect_child_passes(&a_cap_is_a_flat_key);
	}

	// end of file: KeyHintsTest.cpp

} // namespace CppRL
