#pragma once

// file: HiddenRenderer.h
//
// A renderer for the tests that ask for one: a hidden raylib window, the
// game's fonts and a viewport, built by a test and gone when it ends. The
// plain MockGameContext keeps ctx.renderer null, by the owner's ruling of 2026-10-17;
// there is no process-wide window and nothing here is global.
//
// It only ever runs in a child process. Without an OpenGL driver - the CI runner has
// none - raylib's InitWindow does not fail cleanly: the debug GLFW asserts and aborts.
// The child watches raylib's log for GLFW's "API unavailable" error (65542), which
// arrives just before that abort, and exits with HIDDEN_RENDERER_NO_OPENGL_DRIVER
// instead, so the parent can skip with the reason rather than fail.
//
// Usage. The test's body is a function that runs in the child and ends with
// finish_the_child, the only way it passes; the parent reads the exit code and
// skips, passes or fails on it:
//
//   [[noreturn]] void sell_through_the_menu()               // runs in the child
//   {
//       HiddenRenderer hidden{}; // the window and the fonts
//       load_menu_art(hidden.renderer); // the menu draws its frame
//       MockGameContext mock{};
//       GameContext ctx = mock.to_game_context();
//       ctx.renderer = &hidden.renderer;                    // only this test has one
//       ...                                                 // build the menu, drive it
//       exit_unless(sold, "not sold"); // stderr, then exit 43
//       finish_the_child(); // 44, or 43 on a failure
//   }
//
//   TEST(SellMenuTest, ...)
//   {
//       const int childExitCode = exit_code_in_child(&sell_through_the_menu);
//       if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
//       {
//           GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;         // CI, with no driver
//       }
//       EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED);    // the child's message says why
//   }
//
// A failing code shows the child's stderr in the parent's failure: an
// exit_unless message, an assert's text, or a GoogleTest expectation made in
// the child, which finish_the_child writes there. A child that crashes, or
// fails a check before its call, never reaches finish_the_child; test_main
// writes what that child recorded instead.
//
// An assertion probe opens a renderer in a first child with
// open_and_close_hidden_renderer to learn whether it can, and only then expects
// the death; without the first, a missing driver reads as a probe matching the
// wrong message.
//
// The window comes with no art, because all of it takes seconds to load in
// Debug. A test that draws a menu calls load_menu_art, and load_sheet adds any
// other sheet it draws from. In Debug, drawing from a sheet nobody loaded
// aborts and names the function that drew.
//
// A test that checks how something looks draws it through picture_of, which
// returns the pixels, and reads one of them with pixel_at. difference_of
// shows where two pictures differ, and painted_box how far that reaches.
//
// The renderer draws without Renderer::init, which opens a full-screen window
// of its own. Text comes out in the game's own colours, since those are a table
// and need no window.

#include <gtest/gtest.h>

#include <algorithm>
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string_view>
#include <vector>

#include <raylib.h>

#include "src/Paths.h"
#include "src/Renderer.h"
#include "src/TileRef.h"
#include "tests/mocks/FailedParts.h"

namespace CppRL
{

	// What a child reports. Distinct from 0 and 1, which a child's test runner
	// returns, and from 3, which an abort gives; so PASSED comes only from
	// finish_the_child.
	inline constexpr int HIDDEN_RENDERER_NO_OPENGL_DRIVER = 40;
	inline constexpr int HIDDEN_RENDERER_WINDOW_NOT_READY = 41;
	inline constexpr int HIDDEN_RENDERER_FONT_FELL_BACK = 42;
	inline constexpr int HIDDEN_RENDERER_EXPECTATION_FAILED = 43;
	inline constexpr int HIDDEN_RENDERER_PASSED = 44;
	static_assert(
		HIDDEN_RENDERER_PASSED != 0 && HIDDEN_RENDERER_PASSED != 1 &&
			HIDDEN_RENDERER_PASSED != 3,
		"a pass must be a code no runner exit or abort can give");

	// What a test says when it skips for the missing driver.
	inline constexpr std::string_view NO_OPENGL_DRIVER_REASON =
		"no OpenGL driver on this machine (GLFW error 65542, API unavailable), so a raylib window cannot open";

	// What the harness says when a child exits 0, which no finished body gives.
	inline constexpr std::string_view CHILD_NEVER_RAN_ITS_BODY_REASON =
		"the child exited 0 without finishing its body: its re-run of the TEST "
		"skipped or returned before reaching exit_code_in_child";

	// The window's size: twenty tiles by fourteen at the game's 64-pixel tiles,
	// enough for every menu to lay out. Hidden, so nothing appears on the
	// desktop.
	inline constexpr int HIDDEN_WINDOW_WIDTH = 1280;
	inline constexpr int HIDDEN_WINDOW_HEIGHT = 900;

	// GLFW's GLFW_API_UNAVAILABLE, as raylib's log prints it when the driver
	// has no OpenGL.
	inline constexpr std::string_view NO_OPENGL_ERROR = "GLFW: Error: 65542";

	// Raylib's log, echoed to stderr and watched for the one line that means
	// there is no OpenGL driver. The child exits on it, before the assert that
	// follows it in InitWindow.
	//
	// Example:
	//   SetTraceLogCallback(exit_on_missing_opengl);
	//   InitWindow(...); // on a machine with no driver: exits 40 here
	inline void exit_on_missing_opengl(
		int logLevel,
		const char* text,
		va_list args)
	{
		char line[512]{};
		std::vsnprintf(line, sizeof(line), text, args);
		std::fprintf(stderr, "raylib [%d]: %s\n", logLevel, line);
		if (std::string_view{ line }.starts_with(NO_OPENGL_ERROR))
		{
			std::fflush(stderr);
			std::_Exit(HIDDEN_RENDERER_NO_OPENGL_DRIVER);
		}
	}

	// In a child, a check that ends the child when it fails: the message to
	// stderr, then exit 43. Stderr because the parent's failure for a 43
	// carries the child's stderr.
	//
	// Example:
	//   exit_unless(player.get_gold() == 12, "the seller was not paid");
	//   // passes, returns
	//   exit_unless(false, "never true"); // prints "never true", exits 43
	inline void exit_unless(bool holds, std::string_view what)
	{
		if (!holds)
		{
			std::fprintf(
				stderr,
				"child check failed: %.*s\n",
				static_cast<int>(what.size()),
				what.data());
			std::fflush(stderr);
			std::_Exit(HIDDEN_RENDERER_EXPECTATION_FAILED);
		}
	}

	// Ends a child body: 44 when nothing failed; otherwise it writes every
	// failure the child recorded to stderr and exits 43. A death-test child
	// forwards no gtest events, so it prints no failure itself, and this is
	// where its text leaves.
	//
	// Example, in a child:
	//   finish_the_child(); // nothing failed: exits 44, prints nothing
	//   ADD_FAILURE() << "late"; finish_the_child();
	//   // exits 43, having printed:
	//   //   <file of the ADD_FAILURE>:<its line>: Failed
	//   //   late
	[[noreturn]] inline void finish_the_child()
	{
		const ::testing::TestInfo* test =
			::testing::UnitTest::GetInstance()->current_test_info();
		assert(test != nullptr && "finish_the_child called outside a test");
		const int failedParts = write_failed_parts(*test->result());
		std::fflush(stderr);
		if (failedParts > 0)
		{
			std::_Exit(HIDDEN_RENDERER_EXPECTATION_FAILED);
		}
		std::_Exit(HIDDEN_RENDERER_PASSED);
	}

	// A hidden window and a renderer that draws into it, for one child's
	// lifetime. Builds or exits: 40 with no OpenGL driver, 41 if the window
	// does not come up, 42 if the game font did not load and measuring falls
	// back to raylib's default.
	//
	// Example, in a child:
	//   HiddenRenderer hidden{};
	//   hidden.renderer.get_viewport_cols(); // -> 20
	//   hidden.renderer.measure_text("Hello");
	//   // -> the game font's width, not the default's
	class HiddenRenderer
	{
	public:
		Renderer renderer{};

		HiddenRenderer()
		{
			SetTraceLogCallback(exit_on_missing_opengl);
			SetConfigFlags(FLAG_WINDOW_HIDDEN);
			InitWindow(
				HIDDEN_WINDOW_WIDTH,
				HIDDEN_WINDOW_HEIGHT,
				"hidden renderer");
			if (!IsWindowReady())
			{
				std::_Exit(HIDDEN_RENDERER_WINDOW_NOT_READY);
			}

			renderer.load_fonts(
				Paths::resolve(Paths::TEXT_FONT).string(),
				Paths::resolve(Paths::TITLE_FONT).string(),
				UI_FONT_SIZE);

			// A face that did not load measures as raylib's default font, so a
			// measure equal to the default's means the game's is not in use.
			const int fallback = MeasureText("Hello", UI_FONT_SIZE);
			if (renderer.measure_text("Hello") == fallback ||
				renderer.measure_title("Hello") == fallback)
			{
				std::_Exit(HIDDEN_RENDERER_FONT_FELL_BACK);
			}
		}

		// Every load paired with its unload while the context is alive;
		// shutdown leaves the window alone because the renderer did not open
		// it.
		~HiddenRenderer()
		{
			renderer.shutdown();
			CloseWindow();
		}

		HiddenRenderer(const HiddenRenderer&) = delete;
		HiddenRenderer& operator=(const HiddenRenderer&) = delete;
		HiddenRenderer(HiddenRenderer&&) = delete;
		HiddenRenderer& operator=(HiddenRenderer&&) = delete;
	};

	// Loads one sheet of tiles into a renderer, the hidden window's or a Game's
	// own.
	//
	// Example, in a child:
	//   HiddenRenderer hidden{};
	//   load_sheet(hidden.renderer, TileSheet::SHEET_SLOTS);
	//   hidden.renderer.get_loaded_sheet_count();   // -> 1
	inline void load_sheet(Renderer& renderer, TileSheet sheet)
	{
		renderer.load_tile_sheet(
			Paths::resolve(Paths::ASSETS_DIR).string(),
			sheet);
	}

	// Loads what every menu draws: the sheet its frame comes from.
	//
	// Example, in a child:
	//   HiddenRenderer hidden{};
	//   load_menu_art(hidden.renderer);   // a menu can be drawn now
	inline void load_menu_art(Renderer& renderer)
	{
		load_sheet(renderer, TileSheet::SHEET_FRAME);
	}

	// Draws on black, over the size of the hidden window, and returns the
	// pixels row by row from the top.
	//
	// Example, in a child:
	//   HiddenRenderer hidden{};
	//   const auto draw_box = []()
	//   { DrawRectangle(10, 20, 5, 5, Color{ 9, 8, 7, 255 }); };
	//   const std::vector<Color> picture = picture_of(draw_box);
	//   pixel_at(picture, 10, 20).r;   // -> 9
	//   pixel_at(picture, 9, 20).r;    // -> 0
	inline std::vector<Color> picture_of(const std::function<void()>& draw)
	{
		const RenderTexture2D canvas =
			LoadRenderTexture(HIDDEN_WINDOW_WIDTH, HIDDEN_WINDOW_HEIGHT);
		BeginTextureMode(canvas);
		ClearBackground(Color{ 0, 0, 0, 255 });
		draw();
		EndTextureMode();

		Image image = LoadImageFromTexture(canvas.texture);
		// A texture that was drawn into is stored bottom row first.
		ImageFlipVertical(&image);
		Color* colors = LoadImageColors(image);
		std::vector<Color> pixels(colors, colors + image.width * image.height);
		UnloadImageColors(colors);
		UnloadImage(image);
		UnloadRenderTexture(canvas);
		return pixels;
	}

	// One pixel of what picture_of returned. Refuses, by exception, a place
	// outside the picture.
	inline Color pixel_at(const std::vector<Color>& picture, int col, int row)
	{
		return picture.at(
			static_cast<size_t>(row) *
				static_cast<size_t>(HIDDEN_WINDOW_WIDTH) +
			static_cast<size_t>(col));
	}

	// Whether two pixels look the same. Their transparency is left out:
	// nothing stands behind a picture.
	inline bool is_same_colour(Color one, Color other)
	{
		return one.r == other.r && one.g == other.g && one.b == other.b;
	}

	// A picture that is white where two others differ and black where they
	// are the same. A word drawn in two colours leaves only its letters.
	//
	// Example, in a child:
	//   const std::vector<Color> letters =
	//       difference_of(picture_of(draw_in_gold), picture_of(draw_in_red));
	inline std::vector<Color> difference_of(
		const std::vector<Color>& one,
		const std::vector<Color>& other)
	{
		std::vector<Color> difference{};
		for (size_t index = 0; index < one.size(); ++index)
		{
			const bool isSame = is_same_colour(one.at(index), other.at(index));
			difference.push_back(
				isSame ? Color{ 0, 0, 0, 255 } : Color{ 255, 255, 255, 255 });
		}
		return difference;
	}

	// The first and last column and row a picture has any colour in.
	struct PaintedBox
	{
		int left{ 0 };
		int right{ -1 };
		int top{ 0 };
		int bottom{ -1 };
	};

	// Finds that box. A picture that is all black gives one whose right
	// is -1.
	inline PaintedBox painted_box(const std::vector<Color>& picture)
	{
		PaintedBox box{
			.left = HIDDEN_WINDOW_WIDTH,
			.right = -1,
			.top = HIDDEN_WINDOW_HEIGHT,
			.bottom = -1,
		};
		for (int row = 0; row < HIDDEN_WINDOW_HEIGHT; ++row)
		{
			for (int col = 0; col < HIDDEN_WINDOW_WIDTH; ++col)
			{
				if (!is_same_colour(
						pixel_at(picture, col, row),
						Color{ 0, 0, 0, 255 }))
				{
					box.left = std::min(box.left, col);
					box.right = std::max(box.right, col);
					box.top = std::min(box.top, row);
					box.bottom = std::max(box.bottom, row);
				}
			}
		}
		return box;
	}

	// A child body that opens a renderer, closes it, and passes: whether one
	// can be built here.
	//
	// Example:
	//   exit_code_in_child(&open_and_close_hidden_renderer);
	//   // -> 44 locally, 40 on CI
	[[noreturn]] inline void open_and_close_hidden_renderer()
	{
		{
			HiddenRenderer hidden{};
		}
		finish_the_child();
	}

	// Hands a child's exit code back to the parent, which decides between a
	// skip and a failure. It accepts only the codes the parent states itself -
	// a pass, the skip, and a 0, whose cause exit_code_in_child names - so on
	// any other code gtest fails and shows the child's stderr.
	//
	// Example:
	//   RecordExitCode{ &code }(44); // -> true, code is 44
	//   RecordExitCode{ &code }(43); // -> false, code is 43; the text is shown
	class RecordExitCode
	{
	private:
		int* exitCode{ nullptr };

	public:
		explicit RecordExitCode(int* destination) :
			exitCode(destination)
		{
		}

		bool operator()(int childExitCode) const
		{
			*exitCode = childExitCode;
			return childExitCode == HIDDEN_RENDERER_PASSED ||
				childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER ||
				childExitCode == 0;
		}
	};

	// Runs a child body in its own process and returns the code it exited with.
	// A 0 is a failure: the child re-runs the whole TEST, and a re-run that
	// skips or returns before this call exits 0 without running the body.
	//
	// Example:
	//   exit_code_in_child(&open_and_close_hidden_renderer);
	//   // -> 44, or 40 with no driver
	//   exit_code_in_child(&body); // its re-run skipped first: -> 0, a failure
	inline int exit_code_in_child(void (*childBody)())
	{
		int childExitCode = -1;
		EXPECT_EXIT(childBody(), RecordExitCode{ &childExitCode }, "");
		EXPECT_NE(childExitCode, 0) << CHILD_NEVER_RAN_ITS_BODY_REASON;
		return childExitCode;
	}

	// end of file: HiddenRenderer.h

} // namespace CppRL
