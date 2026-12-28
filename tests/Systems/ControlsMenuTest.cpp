// file: ControlsMenuTest.cpp
//
// The list of the game's keys. It shows every command of Controls.h, stays
// inside a small window, and any key closes it.
//
// It measures its text and draws, so each test runs in a child with a hidden
// window (tests/mocks/HiddenRenderer.h) and skips where no OpenGL driver
// exists, as on the CI runner.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=ControlsMenuTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include <raylib.h>

#include "src/BaseMenu.h"
#include "src/Controls.h"
#include "src/DisplayManager.h"
#include "src/GameContext.h"
#include "src/InputSystem.h"
#include "src/KeyHints.h"
#include "src/Renderer.h"
#include "src/Vector2D.h"
#include "tests/mocks/HiddenRenderer.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		constexpr Vector2D ROOMY_WINDOW{
			HIDDEN_WINDOW_WIDTH,
			HIDDEN_WINDOW_HEIGHT,
		};
		// What a browser gives on the smallest laptops.
		constexpr Vector2D SMALLEST_WINDOW{ 1024, 576 };

		// The controls opened as the game opens them.
		class OpenControls
		{
		public:
			HiddenRenderer hidden{};
			MockGameContext mock{};
			GameContext ctx{};
			DisplayManager display{};

			OpenControls()
			{
				load_menu_art(hidden.renderer);
				ctx = mock.to_game_context();
				ctx.renderer = &hidden.renderer;
			}

			// The list in a window of this size.
			std::vector<Color> picture_in(Vector2D window)
			{
				SetWindowSize(window.x, window.y);
				mock.menus.clear();
				display.display_help(ctx);
				const auto draw_menu = [&]()
				{
					mock.menus.back()->menu(ctx);
				};
				return picture_of(draw_menu);
			}
		};

		// What the list has to say, from the table the game reads its keys by.
		struct Command
		{
			std::string key{};
			std::string action{};
		};

		std::vector<Command> commands()
		{
			std::vector<Command> all{};
			for (const NamedCommand& named : NAMED_COMMANDS)
			{
				all.push_back(
					Command{
						std::string{ named.keys },
						std::string{ named.description },
					});
			}
			for (const CommandHelp& command : CHARACTER_COMMANDS)
			{
				all.push_back(
					Command{
						std::string{ static_cast<char>(command.control) },
						std::string{ command.description },
					});
			}
			return all;
		}

		// Checks the list against a bare panel with every command drawn on it
		// in this many columns: between its title and its own key they are
		// the same. Returns the panel's height.
		int expect_every_command(
			OpenControls& open,
			Vector2D window,
			size_t columnCount)
		{
			const std::vector<Color> picture = open.picture_in(window);
			const PaintedBox panel = painted_box(picture);
			EXPECT_LT(panel.bottom, window.y);
			EXPECT_LT(panel.right, window.x);

			const std::vector<Command> all = commands();
			std::vector<KeyHint> hints{};
			for (const Command& command : all)
			{
				hints.push_back(KeyHint{ command.key, command.action });
			}
			const std::vector<KeyCap> caps = key_cap_columns(
				open.hidden.renderer,
				hints,
				Vector2D{
					panel.left + UI_PANEL_SIDE_BORDER,
					panel.top + UI_PANEL_ROW_BORDER,
				},
				columnCount);
			const auto draw_expected = [&]()
			{
				open.hidden.renderer.draw_frame(
					Vector2D{ panel.left, panel.top },
					panel.right - panel.left + 1,
					panel.bottom - panel.top + 1,
					*open.ctx.tileConfig);
				draw_key_caps(open.hidden.renderer, caps);
			};
			const std::vector<Color> expected = picture_of(draw_expected);

			int lastCapRow{ 0 };
			int right{ 0 };
			for (const KeyCap& cap : caps)
			{
				lastCapRow =
					std::max(lastCapRow, cap.topLeft.y + KEY_CAP_HEIGHT - 1);
				right = std::max(right, cap.topLeft.x + cap.width);
			}
			EXPECT_LE(right, panel.right + 1 - UI_PANEL_SIDE_BORDER)
				<< "a command reaches into the border";
			int different{ 0 };
			for (
				int row = panel.top + UI_PANEL_ROW_BORDER; row <= lastCapRow;
				++row)
			{
				for (int col = panel.left; col <= panel.right; ++col)
				{
					if (!is_same_colour(
							pixel_at(picture, col, row),
							pixel_at(expected, col, row)))
					{
						++different;
					}
				}
			}
			EXPECT_EQ(different, 0)
				<< "in a window " << window.x << " by " << window.y << ", "
				<< columnCount << " columns";
			return panel.bottom - panel.top + 1;
		}

		// Two columns as long as they fit, down to the very pixel, and three
		// from there on.
		[[noreturn]] void every_command_is_shown_in_a_low_window()
		{
			OpenControls open{};
			const int height = expect_every_command(open, ROOMY_WINDOW, 2);
			const Vector2D asHighAsTheList{ ROOMY_WINDOW.x, height };
			const Vector2D aPixelLower{ ROOMY_WINDOW.x, height - 1 };
			EXPECT_EQ(expect_every_command(open, asHighAsTheList, 2), height);
			EXPECT_LT(expect_every_command(open, aPixelLower, 3), height);
			expect_every_command(open, SMALLEST_WINDOW, 3);
			finish_the_child();
		}

		// It stays while nothing is pressed, and any key or click closes it.
		[[noreturn]] void any_key_closes_the_list()
		{
			OpenControls open{};
			for (
				const GameKey key :
				{ GameKey::ESCAPE, GameKey::ENTER, GameKey::MOUSE_LEFT })
			{
				open.picture_in(ROOMY_WINDOW);
				EXPECT_TRUE(open.mock.menus.back()->run);
				open.ctx.inputSystem->queue_key(key, 0);
				open.mock.menus.back()->menu(open.ctx);
				EXPECT_FALSE(open.mock.menus.back()->run)
					<< static_cast<int>(key);
			}
			open.picture_in(ROOMY_WINDOW);
			open.ctx.inputSystem->queue_key(GameKey::NONE, 'z');
			open.mock.menus.back()->menu(open.ctx);
			EXPECT_FALSE(open.mock.menus.back()->run) << "a letter";
			finish_the_child();
		}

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

	TEST(ControlsMenuTest, EveryCommandIsShownInALowWindow)
	{
		expect_child_passes(&every_command_is_shown_in_a_low_window);
	}

	TEST(ControlsMenuTest, AnyKeyClosesTheList)
	{
		expect_child_passes(&any_key_closes_the_list);
	}

} // namespace CppRL
