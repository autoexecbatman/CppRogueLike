// file: PanelDrawingTest.cpp
//
// How the inside of a panel looks: an even face in the middle that gets darker
// towards every beam round it, and never brighter than the colour the text was
// chosen for.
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
#include "src/CreatureClass.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/Gui.h"
#include "src/HealthPool.h"
#include "src/Player.h"
#include "src/Renderer.h"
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

		// Whether two pixels look the same. Their transparency is left out:
		// nothing stands behind the picture.
		bool is_same_colour(Color one, Color other)
		{
			return one.r == other.r && one.g == other.g && one.b == other.b;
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

	TEST(PanelDrawingTest, TheDividersShadeTheBottomPanel)
	{
		expect_child_passes(&the_dividers_shade_the_bottom_panel);
	}

	// end of file: PanelDrawingTest.cpp

} // namespace CppRL
