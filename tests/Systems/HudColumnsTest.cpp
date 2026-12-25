// file: HudColumnsTest.cpp
// The three columns along the bottom of the screen: each of the first two holds
// the widest line it can be asked to show, and the log gets the rest.
//
// A width here is a measured one, so the test opens a hidden window for the
// game's own font.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=HudColumnsTest.*

#include <gtest/gtest.h>

#include <string>
#include <string_view>

#include "src/Gui.h"
#include "src/HungerSystem.h"
#include "src/Renderer.h"
#include "tests/mocks/HiddenRenderer.h"

namespace CppRL
{

	namespace
	{
		// The least air between a label and its value for the two to read
		// apart.
		constexpr int LABEL_GAP{ 12 };

		// The air a reading keeps on either side of it inside its bar.
		constexpr int READING_AIR{ 4 };

		// Checks every word the hunger bar can show, and a hero of 999 hit
		// points, against the trough between the bar's two end plates, with
		// the air each keeps.
		[[noreturn]] void every_bar_reading_fits_between_the_end_plates()
		{
			HiddenRenderer hidden{};
			const HudColumns columns = hud_columns(hidden.renderer);
			const int room =
				columns.barWidth - 2 * (GUI_BAR_PLATE_WIDTH + READING_AIR);

			for (
				const HungerState state : {
					HungerState::WELL_FED,
					HungerState::SATIATED,
					HungerState::HUNGRY,
					HungerState::STARVING,
					HungerState::DYING,
				})
			{
				const std::string_view word = hunger_state_name(state);
				EXPECT_LE(hidden.renderer.measure_text(word), room) << word;
			}
			EXPECT_LE(hidden.renderer.measure_text("999/999"), room);
			finish_the_child();
		}

		// Checks the widest line of the stats, a purse of six figures.
		[[noreturn]] void a_six_figure_purse_fits_beside_its_label()
		{
			HiddenRenderer hidden{};
			const HudColumns columns = hud_columns(hidden.renderer);
			const int needed = hidden.renderer.measure_text("Gold") +
				LABEL_GAP + hidden.renderer.measure_text("999999 gp");
			EXPECT_GE(columns.statWidth, needed);
			finish_the_child();
		}

		// Checks the columns run left to right without touching, and that the
		// log is left more than half of the screen.
		[[noreturn]] void the_log_gets_more_than_half_of_the_screen()
		{
			HiddenRenderer hidden{};
			const HudColumns columns = hud_columns(hidden.renderer);

			EXPECT_LT(columns.barLeft + columns.barWidth, columns.firstDivider);
			EXPECT_LT(columns.firstDivider, columns.statLeft);
			EXPECT_LT(
				columns.statLeft + columns.statWidth,
				columns.secondDivider);
			EXPECT_LT(columns.secondDivider, columns.logLeft);

			const int screenWidth = hidden.renderer.get_screen_width();
			EXPECT_GT(screenWidth - columns.logLeft, screenWidth / 2);
			finish_the_child();
		}
	} // namespace

	TEST(HudColumnsTest, EveryBarReadingFitsBetweenTheEndPlates)
	{
		const int childExitCode =
			exit_code_in_child(&every_bar_reading_fits_between_the_end_plates);
		if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
		{
			GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
		}
		EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED);
	}

	TEST(HudColumnsTest, ASixFigurePurseFitsBesideItsLabel)
	{
		const int childExitCode =
			exit_code_in_child(&a_six_figure_purse_fits_beside_its_label);
		if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
		{
			GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
		}
		EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED);
	}

	TEST(HudColumnsTest, TheLogGetsMoreThanHalfOfTheScreen)
	{
		const int childExitCode =
			exit_code_in_child(&the_log_gets_more_than_half_of_the_screen);
		if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
		{
			GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
		}
		EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED);
	}

	// end of file: HudColumnsTest.cpp

} // namespace CppRL
