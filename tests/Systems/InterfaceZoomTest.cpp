// file: InterfaceZoomTest.cpp
//
// The map's zoom moves the map. A menu or a panel that fills the window keeps
// its place, its size and its frame, and a centred menu stands in the middle.
//
// Eight screens, listed in screens() below, are drawn into a picture each at
// the zoom the game opens with and again at every other one, and the pictures
// are compared pixel by pixel. It runs in a child with a hidden window
// (tests/mocks/HiddenRenderer.h), and skips where no OpenGL driver exists, as
// on the CI runner.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=InterfaceZoomTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <raylib.h>

#include "src/ArmorClass.h"
#include "src/BalanceViewer.h"
#include "src/BaseMenu.h"
#include "src/CharacterSheetUI.h"
#include "src/CreatureClass.h"
#include "src/DeathMenu.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/Gui.h"
#include "src/HealthPool.h"
#include "src/InventoryUI.h"
#include "src/ListMenu.h"
#include "src/MenuEntry.h"
#include "src/MenuName.h"
#include "src/MenuTrade.h"
#include "src/NotificationMenu.h"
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
		// More steps than there are zooms, so stepping this often from any one
		// of them ends at the smallest or the largest.
		constexpr int MORE_STEPS_THAN_ZOOMS{ 10 };

		// How far apart the two margins of a centred menu may be: an odd
		// number of pixels cannot be shared evenly.
		constexpr int UNEVEN_PIXEL{ 1 };

		// Long enough that its menus take many widths, one per length.
		constexpr std::string_view SAMPLE_TITLE{
			"The title is the widest line"
		};

		// The first and last column and row a picture has any colour in.
		struct PaintedBox
		{
			int left{ 0 };
			int right{ -1 };
			int top{ 0 };
			int bottom{ -1 };
		};

		// Whether a pixel is any colour but black.
		bool is_painted(Color pixel)
		{
			return pixel.r > 0 || pixel.g > 0 || pixel.b > 0;
		}

		PaintedBox painted_box(const std::vector<Color>& pixels)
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
					const size_t index = static_cast<size_t>(row) *
							static_cast<size_t>(HIDDEN_WINDOW_WIDTH) +
						static_cast<size_t>(col);
					if (is_painted(pixels.at(index)))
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

		// How many pixels two pictures of one size differ in.
		int differing_pixels(
			const std::vector<Color>& first,
			const std::vector<Color>& second)
		{
			int count{ 0 };
			for (size_t index = 0; index < first.size(); ++index)
			{
				const Color& one = first.at(index);
				const Color& other = second.at(index);
				if (one.r != other.r || one.g != other.g || one.b != other.b)
				{
					++count;
				}
			}
			return count;
		}

		// A hidden window, the game's context on it, and a player with every
		// part a screen reads.
		class DrawnInterface
		{
		public:
			HiddenRenderer hidden{};
			MockGameContext mock{};
			GameContext ctx{};

			DrawnInterface()
			{
				load_menu_art(hidden.renderer);
				// The pack's equipment page draws its slots.
				load_sheet(hidden.renderer, TileSheet::SHEET_SLOTS);
				ctx = mock.to_game_context();
				ctx.renderer = &hidden.renderer;

				mock.player = std::make_unique<Player>(Vector2D{ 1, 1 });
				Player& player = *mock.player;
				player.healthPool = std::make_unique<HealthPool>(20);
				player.armorClass = std::make_unique<ArmorClass>(10);
				player.experienceReward = std::make_unique<ExperienceReward>(0);
				player.set_creature_class(CreatureClass::FIGHTER);
				player.set_creature_level(1);
				player.set_strength(13);
				player.set_dexterity(12);
				player.set_constitution(11);
			}

			// One frame of a menu, drawn on black, as a list of pixels.
			std::vector<Color> picture_of(BaseMenu& menu)
			{
				const RenderTexture2D canvas = LoadRenderTexture(
					HIDDEN_WINDOW_WIDTH,
					HIDDEN_WINDOW_HEIGHT);
				BeginTextureMode(canvas);
				ClearBackground(Color{ 0, 0, 0, 255 });
				menu.menu(ctx);
				EndTextureMode();

				Image image = LoadImageFromTexture(canvas.texture);
				// A texture that was drawn into is stored bottom row first.
				ImageFlipVertical(&image);
				Color* colors = LoadImageColors(image);
				std::vector<Color> pixels(
					colors,
					colors + image.width * image.height);
				UnloadImageColors(colors);
				UnloadImage(image);
				UnloadRenderTexture(canvas);
				return pixels;
			}
		};

		// Runs a check once at every zoom, smallest first, and leaves the
		// renderer at the largest.
		void at_every_zoom(
			Renderer& renderer,
			const std::function<void()>& check)
		{
			for (int step = 0; step < MORE_STEPS_THAN_ZOOMS; ++step)
			{
				renderer.zoom_out();
			}
			int checkedTileSize{ 0 };
			while (renderer.get_tile_size() != checkedTileSize)
			{
				checkedTileSize = renderer.get_tile_size();
				check();
				renderer.zoom_in();
			}
		}

		std::unique_ptr<BaseMenu> list_menu(
			std::string_view title,
			GameContext& ctx)
		{
			const auto choose_nothing = [](GameContext&) {};
			return std::make_unique<ListMenu>(
				std::string{ title },
				std::vector<MenuEntry>{
					MenuEntry{
						.label = "Up",
						.hotkey = 0,
						.command = choose_nothing,
					},
					MenuEntry{
						.label = "Down",
						.hotkey = 0,
						.command = choose_nothing,
					},
				},
				choose_nothing,
				choose_nothing,
				ctx);
		}

		// One screen of the game, by the name a failure prints.
		struct NamedScreen
		{
			std::string_view name{};
			std::function<std::unique_ptr<BaseMenu>(GameContext&)> open{};
		};

		std::vector<NamedScreen> screens()
		{
			return {
				{
					"list menu",
					[](GameContext& ctx)
					{ return list_menu("Main menu", ctx); },
				},
				{
					"notice",
					[](GameContext& ctx) -> std::unique_ptr<BaseMenu>
					{
						return std::make_unique<NotificationMenu>(
							"Notice",
							std::vector<std::string>{ "One line of it" },
							ctx);
					},
				},
				{
					"name",
					[](GameContext& ctx) -> std::unique_ptr<BaseMenu>
					{ return std::make_unique<MenuName>(ctx); },
				},
				{
					"trade",
					[](GameContext& ctx) -> std::unique_ptr<BaseMenu>
					{
						return std::make_unique<MenuTrade>(
							*ctx.player(),
							*ctx.player(),
							ctx);
					},
				},
				{
					"death",
					[](GameContext& ctx) -> std::unique_ptr<BaseMenu>
					{ return std::make_unique<DeathMenu>(ctx); },
				},
				{
					"character sheet",
					[](GameContext& ctx) -> std::unique_ptr<BaseMenu>
					{
						return std::make_unique<CharacterSheetUI>(
							ctx.player_concrete());
					},
				},
				{
					"pack",
					[](GameContext& ctx) -> std::unique_ptr<BaseMenu>
					{
						return std::make_unique<InventoryUI>(
							ctx.player_concrete(),
							InventoryScreen::EQUIPMENT,
							ctx);
					},
				},
				{
					"balance viewer",
					[](GameContext& ctx) -> std::unique_ptr<BaseMenu>
					{ return std::make_unique<BalanceViewer>(1, ctx); },
				},
			};
		}

		// Draws every screen at the zoom the game opens with and at each of
		// the others, and checks the pictures are the same.
		[[noreturn]] void every_screen_looks_the_same_at_every_zoom()
		{
			DrawnInterface drawn{};
			Renderer& renderer = drawn.hidden.renderer;
			std::vector<std::vector<Color>> expected{};
			const std::vector<NamedScreen> all = screens();
			for (const NamedScreen& screen : all)
			{
				expected.push_back(drawn.picture_of(*screen.open(drawn.ctx)));
				EXPECT_GE(painted_box(expected.back()).right, 0)
					<< screen.name << " drew nothing, so nothing is compared";
			}

			const auto compare = [&]()
			{
				for (size_t index = 0; index < all.size(); ++index)
				{
					const std::vector<Color> picture =
						drawn.picture_of(*all.at(index).open(drawn.ctx));
					EXPECT_EQ(differing_pixels(expected.at(index), picture), 0)
						<< all.at(index).name << " at a tile of "
						<< renderer.get_tile_size();
				}
			};
			at_every_zoom(renderer, compare);
			finish_the_child();
		}

		// Draws a list menu at every length of its title and every zoom, and
		// checks its margins are even on both axes.
		[[noreturn]] void a_centred_menu_stands_in_the_middle()
		{
			DrawnInterface drawn{};
			Renderer& renderer = drawn.hidden.renderer;
			const auto check_margins = [&]()
			{
				for (size_t length = 1; length <= SAMPLE_TITLE.size(); ++length)
				{
					const std::string_view title =
						SAMPLE_TITLE.substr(0, length);
					const PaintedBox box = painted_box(
						drawn.picture_of(*list_menu(title, drawn.ctx)));
					EXPECT_NEAR(
						box.left,
						HIDDEN_WINDOW_WIDTH - 1 - box.right,
						UNEVEN_PIXEL)
						<< "left and right, \"" << title << "\", tile "
						<< renderer.get_tile_size();
					EXPECT_NEAR(
						box.top,
						HIDDEN_WINDOW_HEIGHT - 1 - box.bottom,
						UNEVEN_PIXEL)
						<< "top and bottom, \"" << title << "\", tile "
						<< renderer.get_tile_size();
				}
			};
			at_every_zoom(renderer, check_margins);
			finish_the_child();
		}

		// Checks the bottom panel's columns against the ones the game opens
		// with.
		[[noreturn]] void the_bottom_panels_columns_stay_put()
		{
			HiddenRenderer hidden{};
			const HudColumns expected = hud_columns(hidden.renderer);
			const auto compare = [&]()
			{
				const HudColumns columns = hud_columns(hidden.renderer);
				const int tileSize = hidden.renderer.get_tile_size();
				EXPECT_EQ(columns.barLeft, expected.barLeft) << tileSize;
				EXPECT_EQ(columns.barWidth, expected.barWidth) << tileSize;
				EXPECT_EQ(columns.firstDivider, expected.firstDivider)
					<< tileSize;
				EXPECT_EQ(columns.statLeft, expected.statLeft) << tileSize;
				EXPECT_EQ(columns.secondDivider, expected.secondDivider)
					<< tileSize;
				EXPECT_EQ(columns.logLeft, expected.logLeft) << tileSize;
			};
			at_every_zoom(hidden.renderer, compare);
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

	TEST(InterfaceZoomTest, EveryScreenLooksTheSameAtEveryZoom)
	{
		expect_child_passes(&every_screen_looks_the_same_at_every_zoom);
	}

	TEST(InterfaceZoomTest, ACentredMenuStandsInTheMiddle)
	{
		expect_child_passes(&a_centred_menu_stands_in_the_middle);
	}

	TEST(InterfaceZoomTest, TheBottomPanelsColumnsStayPut)
	{
		expect_child_passes(&the_bottom_panels_columns_stay_put);
	}

	// end of file: InterfaceZoomTest.cpp

} // namespace CppRL
