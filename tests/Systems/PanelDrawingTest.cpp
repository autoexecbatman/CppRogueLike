// file: PanelDrawingTest.cpp
//
// How the inside of a panel looks: an even face in the middle that gets darker
// towards every beam round it, and never brighter than the colour the text was
// chosen for. Its title, which stands on a plate of its own over the top
// beam, with no wood between its letters. And the highlight under the chosen
// row, which is even under the text and fades out past both ends.
//
// A menu's panel and the panel at the bottom of the screen are drawn in a child
// with a hidden window (tests/mocks/HiddenRenderer.h), and their pixels are
// read back. The tests skip where no OpenGL driver exists, as on the CI runner.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=PanelDrawingTest.*

#include <gtest/gtest.h>

#include <cstdlib>
#include <memory>
#include <string_view>
#include <vector>

#include <raylib.h>

#include "src/ArmorClass.h"
#include "src/Colors.h"
#include "src/CreatureClass.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/Gui.h"
#include "src/HealthPool.h"
#include "src/PanelDrawing.h"
#include "src/Player.h"
#include "src/Renderer.h"
#include "src/TileConfig.h"
#include "src/TileRef.h"
#include "src/Vector2D.h"
#include "tests/mocks/HiddenRenderer.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		// Where the sample panel stands. No two numbers are alike, so a swap
		// of two of them shows.
		constexpr Vector2D PANEL_PLACE{ 37, 53 };
		constexpr int PANEL_WIDTH{ 500 };
		constexpr int PANEL_HEIGHT{ 400 };

		// How far from a beam the panel has its own colour again, how far it
		// is darker for certain, and how bright it is at most beside the beam.
		constexpr int EVEN_FROM{ 48 };
		constexpr int STILL_DARKER_AT{ 32 };
		constexpr double BRIGHTEST_AT_THE_BEAM{ 0.5 };

		// The most two neighbouring pixels may differ by in one channel. More
		// would show as a line.
		constexpr int UNSEEN_STEP{ 1 };

		// The most two margins that should be even may differ by: an odd
		// number of pixels cannot be shared evenly.
		constexpr int UNEVEN_PIXEL{ 1 };

		// The same beside a word, whose first and last letter have empty
		// sides of their own.
		constexpr int LETTER_SIDE_BEARING{ 6 };

		// The least a title keeps from its plate's edges.
		constexpr int AIR_ROUND_A_TITLE{ 8 };

		// Where the sample highlight stands.
		constexpr Vector2D HIGHLIGHT_PLACE{ 101, 67 };
		constexpr int HIGHLIGHT_WIDTH{ 300 };

		// The least a highlight takes to fade out, and the most one channel
		// may change from one pixel to the next on the way.
		constexpr int SHORTEST_FADE{ 24 };
		constexpr int SOFT_STEP{ 8 };

		// How far the bottom panel stays free of text beside a beam.
		constexpr int CLEAR_OF_TEXT{ 10 };

		// A place on a panel right beside a beam, and the way that leads from
		// the beam into the panel.
		struct BeamFace
		{
			std::string_view name{};
			Vector2D place{};
			Vector2D inwards{};
		};

		// The first and last column and row a panel's beams leave open.
		struct OpenPart
		{
			int left{ 0 };
			int right{ 0 };
			int top{ 0 };
			int bottom{ 0 };
		};

		// The colours met on the way from a beam into the panel.
		std::vector<Color> colours_from(
			const std::vector<Color>& picture,
			const BeamFace& face,
			int count)
		{
			std::vector<Color> colours{};
			for (int distance = 0; distance < count; ++distance)
			{
				colours.push_back(pixel_at(
					picture,
					face.place.x + distance * face.inwards.x,
					face.place.y + distance * face.inwards.y));
			}
			return colours;
		}

		// Whether two pixels are at most one unseen step apart. Where two
		// shadows overlap, rounding can put them that far.
		bool is_alike(Color one, Color other)
		{
			return std::abs(one.r - other.r) <= UNSEEN_STEP &&
				std::abs(one.g - other.g) <= UNSEEN_STEP &&
				std::abs(one.b - other.b) <= UNSEEN_STEP;
		}

		// Checks one channel gets no darker on the way in, and no brighter by
		// a step the eye can see.
		void expect_soft_rise(
			std::string_view name,
			int before,
			int after,
			int distance)
		{
			EXPECT_GE(after, before) << name << ", " << distance;
			EXPECT_LE(after - before, UNSEEN_STEP) << name << ", " << distance;
		}

		void expect_soft_shadow(
			std::string_view name,
			const std::vector<Color>& colours)
		{
			EXPECT_LE(
				colours.front().r,
				BRIGHTEST_AT_THE_BEAM * UI_PANEL_FILL.r)
				<< name << ": no shadow beside the beam";
			for (size_t distance = 1; distance < colours.size(); ++distance)
			{
				const Color& before = colours.at(distance - 1);
				const Color& after = colours.at(distance);
				const int steps = static_cast<int>(distance);
				expect_soft_rise(name, before.r, after.r, steps);
				expect_soft_rise(name, before.g, after.g, steps);
				expect_soft_rise(name, before.b, after.b, steps);
			}
		}

		void expect_same_colours(
			std::string_view name,
			const std::vector<Color>& expected,
			const std::vector<Color>& actual)
		{
			for (size_t index = 0; index < expected.size(); ++index)
			{
				EXPECT_TRUE(
					is_same_colour(expected.at(index), actual.at(index)))
					<< name << ", " << index << " pixels from the beam";
			}
		}

		// Checks every pixel of a panel's open part: none is brighter than
		// the fill, those away from the beams are the fill, and each looks
		// like the one opposite, so a shadow runs the whole length of its
		// beam.
		void expect_an_even_face(
			const std::vector<Color>& picture,
			const OpenPart& open)
		{
			int tooBright{ 0 };
			int offTheFill{ 0 };
			int unlikeItsOpposite{ 0 };
			for (int row = open.top; row <= open.bottom; ++row)
			{
				for (int col = open.left; col <= open.right; ++col)
				{
					const Color pixel = pixel_at(picture, col, row);
					if (pixel.r > UI_PANEL_FILL.r ||
						pixel.g > UI_PANEL_FILL.g || pixel.b > UI_PANEL_FILL.b)
					{
						++tooBright;
					}
					const bool isAwayFromBeams = col - open.left >= EVEN_FROM &&
						open.right - col >= EVEN_FROM &&
						row - open.top >= EVEN_FROM &&
						open.bottom - row >= EVEN_FROM;
					if (isAwayFromBeams &&
						!is_same_colour(pixel, UI_PANEL_FILL))
					{
						++offTheFill;
					}
					const Color across =
						pixel_at(picture, open.left + open.right - col, row);
					const Color below =
						pixel_at(picture, col, open.top + open.bottom - row);
					if (!is_alike(pixel, across) || !is_alike(pixel, below))
					{
						++unlikeItsOpposite;
					}
				}
			}
			EXPECT_EQ(tooBright, 0) << "pixels brighter than the fill";
			EXPECT_EQ(offTheFill, 0) << "pixels off the fill in the middle";
			EXPECT_EQ(unlikeItsOpposite, 0) << "pixels unlike the opposite one";
		}

		// Draws a panel and checks it from all four beams to its middle.
		[[noreturn]] void a_panel_gets_darker_towards_its_beams()
		{
			HiddenRenderer hidden{};
			load_menu_art(hidden.renderer);
			MockGameContext mock{};
			const auto draw_panel = [&]()
			{
				hidden.renderer.draw_frame(
					PANEL_PLACE,
					PANEL_WIDTH,
					PANEL_HEIGHT,
					mock.tile_config);
			};
			const std::vector<Color> picture = picture_of(draw_panel);

			const OpenPart open{
				.left = PANEL_PLACE.x + GUI_FRAME_RULE_WIDTH,
				.right = PANEL_PLACE.x + PANEL_WIDTH - GUI_FRAME_RULE_WIDTH - 1,
				.top = PANEL_PLACE.y + GUI_FRAME_TOP_RULE_DEPTH,
				.bottom = PANEL_PLACE.y + PANEL_HEIGHT -
					GUI_FRAME_BOTTOM_RULE_DEPTH - 1,
			};
			const Vector2D middle{
				(open.left + open.right) / 2,
				(open.top + open.bottom) / 2,
			};

			const std::vector<BeamFace> faces{
				{ "left", { open.left, middle.y }, { 1, 0 } },
				{ "right", { open.right, middle.y }, { -1, 0 } },
				{ "top", { middle.x, open.top }, { 0, 1 } },
				{ "bottom", { middle.x, open.bottom }, { 0, -1 } },
			};
			const std::vector<Color> expected =
				colours_from(picture, faces.front(), EVEN_FROM + 1);
			for (const BeamFace& face : faces)
			{
				const std::vector<Color> colours =
					colours_from(picture, face, EVEN_FROM + 1);
				expect_soft_shadow(face.name, colours);
				expect_same_colours(face.name, expected, colours);
				EXPECT_LT(colours.at(STILL_DARKER_AT).r, UI_PANEL_FILL.r)
					<< face.name << ": the shadow is too narrow";
				EXPECT_TRUE(is_same_colour(colours.back(), UI_PANEL_FILL))
					<< face.name << ": the shadow reaches too far";
			}

			expect_an_even_face(picture, open);
			finish_the_child();
		}

		// Checks a plate lies over the whole beam, clear of the corners and of
		// the first text row, in the middle of its panel.
		void expect_a_plate_over_the_beam(
			std::string_view title,
			const PaintedBox& plate,
			int width)
		{
			const int panelRight = PANEL_PLACE.x + width - 1;
			EXPECT_GE(plate.top, PANEL_PLACE.y) << title;
			EXPECT_GE(plate.bottom, PANEL_PLACE.y + GUI_FRAME_TOP_RULE_DEPTH)
				<< title << ": the beam shows under the plate";
			EXPECT_LT(plate.bottom, panel_text_row_y(PANEL_PLACE.y, 0))
				<< title << ": the plate covers the first text row";
			EXPECT_GE(plate.left, PANEL_PLACE.x + GUI_FRAME_RULE_WIDTH)
				<< title << ": the plate covers a corner";
			EXPECT_NEAR(
				plate.left - PANEL_PLACE.x,
				panelRight - plate.right,
				UNEVEN_PIXEL)
				<< title << ": the plate is off the middle";
		}

		// Checks a title's letters stand in the middle of the plate, with air
		// on every side and nothing but its face between them.
		void expect_letters_on_the_plate(
			std::string_view title,
			const PaintedBox& plate,
			const std::vector<Color>& inGold,
			const std::vector<Color>& letterPixels)
		{
			const PaintedBox letters = painted_box(letterPixels);
			EXPECT_GE(letters.left - plate.left, AIR_ROUND_A_TITLE) << title;
			EXPECT_GE(letters.top - plate.top, AIR_ROUND_A_TITLE) << title;
			EXPECT_NEAR(
				letters.left - plate.left,
				plate.right - letters.right,
				LETTER_SIDE_BEARING)
				<< title << ": the letters lean to one side";
			EXPECT_NEAR(
				letters.top - plate.top,
				plate.bottom - letters.bottom,
				UNEVEN_PIXEL)
				<< title << ": the letters stand too high or too low";

			int offTheFace{ 0 };
			for (int row = letters.top; row <= letters.bottom; ++row)
			{
				for (int col = letters.left; col <= letters.right; ++col)
				{
					const bool isLetter =
						pixel_at(letterPixels, col, row).r > 0;
					if (!isLetter &&
						!is_alike(pixel_at(inGold, col, row), TITLE_PLATE_FACE))
					{
						++offTheFace;
					}
				}
			}
			EXPECT_EQ(offTheFace, 0)
				<< title
				<< ": pixels between the letters that are not the plate";
		}

		// Checks a plate's edges: light above and on the left, dark below and
		// on the right, and both lighter than the face.
		void expect_a_light_and_a_dark_edge(
			std::string_view title,
			const PaintedBox& plate,
			const std::vector<Color>& inGold)
		{
			const int middleCol = (plate.left + plate.right) / 2;
			const int middleRow = (plate.top + plate.bottom) / 2;
			const Color above = pixel_at(inGold, middleCol, plate.top);
			const Color below = pixel_at(inGold, middleCol, plate.bottom);
			EXPECT_GT(above.r, below.r) << title;
			EXPECT_GT(below.r, TITLE_PLATE_FACE.r) << title;
			EXPECT_TRUE(
				is_same_colour(above, pixel_at(inGold, plate.left, middleRow)))
				<< title << ": the left edge is not the light one";
			EXPECT_TRUE(
				is_same_colour(below, pixel_at(inGold, plate.right, middleRow)))
				<< title << ": the right edge is not the dark one";
		}

		// Draws one title on the narrowest panel it can have, and checks its
		// plate.
		void expect_a_title_on_its_plate(
			const Renderer& renderer,
			const TileConfig& tileConfig,
			std::string_view title)
		{
			const int width =
				panel_width_for_text(renderer.measure_title(title));
			const auto draw_panel = [&]()
			{
				renderer
					.draw_frame(PANEL_PLACE, width, PANEL_HEIGHT, tileConfig);
			};
			const auto draw_titled_in = [&](ColorPairId colour)
			{
				draw_panel();
				draw_panel_title(renderer, PANEL_PLACE, width, title, colour);
			};
			const std::vector<Color> bare = picture_of(draw_panel);
			const std::vector<Color> inGold = picture_of(
				[&]() { draw_titled_in(ColorPairId::YELLOW_BLACK); });
			const std::vector<Color> inSteel =
				picture_of([&]() { draw_titled_in(ColorPairId::CYAN_BLACK); });
			// What the title adds to the panel, and what of that changes with
			// its colour.
			const PaintedBox plate = painted_box(difference_of(bare, inGold));
			const std::vector<Color> letterPixels =
				difference_of(inGold, inSteel);

			expect_a_plate_over_the_beam(title, plate, width);
			expect_letters_on_the_plate(title, plate, inGold, letterPixels);
			expect_a_light_and_a_dark_edge(title, plate, inGold);
		}

		// Checks a short title and a longer one.
		[[noreturn]] void a_title_stands_on_its_plate()
		{
			HiddenRenderer hidden{};
			load_menu_art(hidden.renderer);
			MockGameContext mock{};
			for (const std::string_view title : { "TRADE", "INVENTORY" })
			{
				expect_a_title_on_its_plate(
					hidden.renderer,
					mock.tile_config,
					title);
			}
			finish_the_child();
		}

		// Checks one row of a highlight: the colour asked for all along the
		// text, and past both ends a fade that never gets brighter again and
		// has no hard edge.
		void expect_even_then_fading(
			const std::vector<Color>& picture,
			const PaintedBox& painted,
			int row,
			Color expected)
		{
			const int textRight = HIGHLIGHT_PLACE.x + HIGHLIGHT_WIDTH - 1;
			for (int col = HIGHLIGHT_PLACE.x; col <= textRight; ++col)
			{
				EXPECT_TRUE(
					is_same_colour(pixel_at(picture, col, row), expected))
					<< "column " << col << ", row " << row;
			}

			const std::vector<BeamFace> ends{
				{ "left end", { painted.left - 1, row }, { 1, 0 } },
				{ "right end", { painted.right + 1, row }, { -1, 0 } },
			};
			for (const BeamFace& end : ends)
			{
				const std::vector<Color> colours = colours_from(
					picture,
					end,
					HIGHLIGHT_PLACE.x - painted.left + 2);
				for (size_t step = 1; step < colours.size(); ++step)
				{
					const int rise =
						colours.at(step).r - colours.at(step - 1).r;
					EXPECT_GE(rise, 0) << end.name << ", row " << row;
					EXPECT_LE(rise, SOFT_STEP)
						<< end.name << ", row " << row << ": a hard edge";
				}
			}
		}

		// Draws a highlight on a panel's fill and checks every row of it.
		[[noreturn]] void a_highlight_fades_out_past_its_text()
		{
			HiddenRenderer hidden{};
			const auto draw_fill = []()
			{
				DrawRectangle(
					0,
					0,
					HIDDEN_WINDOW_WIDTH,
					HIDDEN_WINDOW_HEIGHT,
					UI_PANEL_FILL);
			};
			const auto draw_highlighted = [&]()
			{
				draw_fill();
				draw_highlight(HIGHLIGHT_PLACE, HIGHLIGHT_WIDTH);
			};
			const std::vector<Color> picture = picture_of(draw_highlighted);
			const PaintedBox painted =
				painted_box(difference_of(picture_of(draw_fill), picture));

			const int lastRow = HIGHLIGHT_PLACE.y + UI_TEXT_ROW_PITCH - 1;
			EXPECT_EQ(painted.top, HIGHLIGHT_PLACE.y);
			EXPECT_EQ(painted.bottom, lastRow);
			const int fade = HIGHLIGHT_PLACE.x - painted.left;
			EXPECT_GE(fade, SHORTEST_FADE);
			EXPECT_LE(fade, UI_PANEL_SIDE_BORDER - GUI_FRAME_RULE_WIDTH)
				<< "the fade reaches the panel's beam";
			EXPECT_NEAR(
				fade,
				painted.right - (HIGHLIGHT_PLACE.x + HIGHLIGHT_WIDTH - 1),
				UNEVEN_PIXEL)
				<< "one end is longer than the other";

			// One gold line above and one below, and the bar between them.
			const Color bar =
				Renderer::get_color_pair(ColorPairId::HIGHLIGHT_COLOR)
					.background;
			const Color gold =
				pixel_at(picture, HIGHLIGHT_PLACE.x, HIGHLIGHT_PLACE.y);
			EXPECT_GT(gold.r, bar.r + SOFT_STEP);
			EXPECT_GT(gold.r, gold.g);
			EXPECT_GT(gold.g, gold.b);
			for (int row = HIGHLIGHT_PLACE.y; row <= lastRow; ++row)
			{
				const bool isLine = row == HIGHLIGHT_PLACE.y || row == lastRow;
				expect_even_then_fading(
					picture,
					painted,
					row,
					isLine ? gold : bar);
			}
			finish_the_child();
		}

		// Draws the panel at the bottom of the screen and checks both faces of
		// its two dividers against the beams at its ends.
		[[noreturn]] void the_dividers_shade_the_bottom_panel()
		{
			HiddenRenderer hidden{};
			Renderer& renderer = hidden.renderer;
			load_menu_art(renderer);
			load_sheet(renderer, TileSheet::SHEET_GUI0);
			load_sheet(renderer, TileSheet::SHEET_BARS);
			MockGameContext mock{};
			mock.player = std::make_unique<Player>(Vector2D{ 1, 1 });
			mock.player->healthPool = std::make_unique<HealthPool>(20);
			mock.player->armorClass = std::make_unique<ArmorClass>(10);
			mock.player->experienceReward =
				std::make_unique<ExperienceReward>(0);
			mock.player->set_creature_class(CreatureClass::FIGHTER);
			mock.player->set_creature_level(1);
			GameContext ctx = mock.to_game_context();
			ctx.renderer = &renderer;
			const auto draw_bottom_panel = [&]()
			{
				mock.gui.gui_render(ctx);
			};
			const std::vector<Color> picture = picture_of(draw_bottom_panel);

			const HudColumns columns = hud_columns(renderer);
			const int firstRow = hud_top(renderer) + GUI_FRAME_TOP_RULE_DEPTH;
			const int lastRow =
				renderer.get_screen_height() - GUI_FRAME_BOTTOM_RULE_DEPTH - 1;
			const int rightEnd =
				renderer.get_screen_width() - GUI_FRAME_RULE_WIDTH - 1;
			for (int row = firstRow; row <= lastRow; ++row)
			{
				const std::vector<BeamFace> faces{
					{ "left end", { GUI_FRAME_RULE_WIDTH, row }, { 1, 0 } },
					{
						"first divider, left",
						{ columns.firstDivider - 1, row },
						{ -1, 0 },
					},
					{
						"first divider, right",
						{ columns.firstDivider + GUI_FRAME_RULE_WIDTH, row },
						{ 1, 0 },
					},
					{
						"second divider, left",
						{ columns.secondDivider - 1, row },
						{ -1, 0 },
					},
					{
						"second divider, right",
						{ columns.secondDivider + GUI_FRAME_RULE_WIDTH, row },
						{ 1, 0 },
					},
					{ "right end", { rightEnd, row }, { -1, 0 } },
				};
				const std::vector<Color> expected =
					colours_from(picture, faces.front(), CLEAR_OF_TEXT);
				for (const BeamFace& face : faces)
				{
					SCOPED_TRACE(row);
					const std::vector<Color> colours =
						colours_from(picture, face, CLEAR_OF_TEXT);
					expect_soft_shadow(face.name, colours);
					expect_same_colours(face.name, expected, colours);
				}
			}
			finish_the_child();
		}

		// How many pixels of one row are painted.
		int painted_in_row(const std::vector<Color>& picture, int row)
		{
			int painted{ 0 };
			for (int col = 0; col < HIDDEN_WINDOW_WIDTH; ++col)
			{
				painted += pixel_at(picture, col, row).r != 0 ? 1 : 0;
			}
			return painted;
		}

		// An arrow stands around the middle it is given and narrows to a tip
		// on the side it points to.
		[[noreturn]] void an_arrow_points_where_it_says()
		{
			const HiddenRenderer hidden{};
			for (const bool isPointingUp : { true, false })
			{
				const auto draw_it = [&]()
				{
					draw_arrow(PANEL_PLACE, isPointingUp);
				};
				const std::vector<Color> picture = picture_of(draw_it);
				const PaintedBox arrow = painted_box(picture);
				EXPECT_EQ(arrow.left + arrow.right, 2 * PANEL_PLACE.x);
				EXPECT_EQ(arrow.top + arrow.bottom, 2 * PANEL_PLACE.y);

				const int tip = isPointingUp ? arrow.top : arrow.bottom;
				const int foot = isPointingUp ? arrow.bottom : arrow.top;
				EXPECT_EQ(painted_in_row(picture, tip), 1) << isPointingUp;
				EXPECT_EQ(
					painted_in_row(picture, foot),
					arrow.right - arrow.left + 1)
					<< isPointingUp;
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

	TEST(PanelDrawingTest, APanelGetsDarkerTowardsItsBeams)
	{
		expect_child_passes(&a_panel_gets_darker_towards_its_beams);
	}

	TEST(PanelDrawingTest, ATitleStandsOnItsPlate)
	{
		expect_child_passes(&a_title_stands_on_its_plate);
	}

	TEST(PanelDrawingTest, AHighlightFadesOutPastItsText)
	{
		expect_child_passes(&a_highlight_fades_out_past_its_text);
	}

	TEST(PanelDrawingTest, AnArrowPointsWhereItSays)
	{
		expect_child_passes(&an_arrow_points_where_it_says);
	}

	TEST(PanelDrawingTest, TheDividersShadeTheBottomPanel)
	{
		expect_child_passes(&the_dividers_shade_the_bottom_panel);
	}

	// end of file: PanelDrawingTest.cpp

} // namespace CppRL
