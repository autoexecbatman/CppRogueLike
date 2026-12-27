// file: TileUnderMouseTest.cpp
//
// Which tile of the map the mouse means: the one drawn under it, and none where
// the panels at the bottom or the open minimap cover the map. A left click, a
// right click and the hover text are each asked.
//
// Where the panels and the minimap lie is read from a picture of each, so the
// tests follow what is drawn. Every edge is tried on both sides, at every zoom
// and in a small window too.
//
// The tests run in a child process with a hidden window
// (tests/mocks/HiddenRenderer.h), and skip where no OpenGL driver exists.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     cd build/bin/Debug
//     ./test_exe.exe --gtest_filter=TileUnderMouseTest.*

#include <gtest/gtest.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <raylib.h>

#include "src/ArmorClass.h"
#include "src/CreatureClass.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/GameLoopCoordinator.h"
#include "src/HealthPool.h"
#include "src/InputSystem.h"
#include "src/Map.h"
#include "src/Player.h"
#include "src/PlayerController.h"
#include "src/Renderer.h"
#include "src/TileRef.h"
#include "src/TileType.h"
#include "src/TileUnderMouse.h"
#include "src/Vector2D.h"
#include "tests/mocks/HiddenRenderer.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		// The windows tried: the one the game's pictures are taken in, and a
		// small one that no tile size but 16 and 32 divides.
		constexpr Vector2D ROOMY_WINDOW{ 1280, 900 };
		constexpr Vector2D SMALL_WINDOW{ 736, 608 };

		// Columns and rows of a level that fills only a part of the window.
		constexpr Vector2D SMALL_LEVEL{ 10, 6 };

		// Zooming in this often from any tile size ends at the largest one.
		constexpr int ZOOM_STEPS{ 6 };

		// What one click did.
		struct Click
		{
			bool startsWalk{ false };
			Vector2D walksTo{ -1, -1 };
			bool opensMenu{ false };
			int time{ 0 };
		};

		// Lets a test draw the hover text alone, on a black picture.
		class HoverText : public GameLoopCoordinator
		{
		public:
			using GameLoopCoordinator::draw_hover_tooltip;
		};

		// A level of bare floor, all of it known, with the hero in the middle
		// and the camera over the hero, as in play.
		class OpenFloor
		{
			// Names a place in a failure.
			[[nodiscard]] std::string place_name(Vector2D pixel) const
			{
				return "tile size " +
					std::to_string(hidden.renderer.get_tile_size()) +
					", window " + std::to_string(GetScreenWidth()) + " by " +
					std::to_string(GetScreenHeight()) + ", pixel " +
					std::to_string(pixel.x) + "," + std::to_string(pixel.y);
			}

		public:
			HiddenRenderer hidden{};
			MockGameContext mock{};
			GameContext ctx{};
			HoverText hoverText{};

			OpenFloor()
			{
				load_menu_art(hidden.renderer);
				load_sheet(hidden.renderer, TileSheet::SHEET_GUI0);
				load_sheet(hidden.renderer, TileSheet::SHEET_BARS);

				lay_unseen_floor();
				mock.map.reveal();
				place_the_hero();
				ctx = mock.to_game_context();
				ctx.renderer = &hidden.renderer;
				ctx.gameState->set_game_status(GameStatus::IDLE);
				centre_the_camera();
			}

			// Makes the whole map floor that nobody has seen.
			void lay_unseen_floor()
			{
				mock.map.init_tiles();
				for (int row = 0; row < mock.map.get_height(); ++row)
				{
					for (int col = 0; col < mock.map.get_width(); ++col)
					{
						mock.map.set_tile(
							Vector2D{ col, row },
							TileType::FLOOR);
					}
				}
			}

			// Puts a hero who has clicked nothing yet in the middle.
			void place_the_hero()
			{
				mock.player = std::make_unique<Player>(Vector2D{
					mock.map.get_width() / 2,
					mock.map.get_height() / 2,
				});
				mock.player->healthPool = std::make_unique<HealthPool>(20);
				mock.player->armorClass = std::make_unique<ArmorClass>(10);
				mock.player->experienceReward =
					std::make_unique<ExperienceReward>(0);
				mock.player->set_creature_class(CreatureClass::FIGHTER);
				mock.player->set_creature_level(1);
			}

			void centre_the_camera()
			{
				hidden.renderer.set_camera_center(
					mock.player->position.x,
					mock.player->position.y,
					mock.map.get_width(),
					mock.map.get_height());
			}

			[[nodiscard]] PaintedBox panels_box()
			{
				const auto draw_the_panels = [this]()
				{
					mock.gui.gui_render(ctx);
				};
				return painted_box(picture_of(draw_the_panels));
			}

			// Where the minimap is drawn. It has to be open.
			[[nodiscard]] PaintedBox minimap_box()
			{
				const auto draw_the_minimap = [this]()
				{
					mock.minimap.render(ctx);
				};
				return painted_box(picture_of(draw_the_minimap));
			}

			// Whether the hover text marks or names anything.
			[[nodiscard]] bool hovers_at(Vector2D pixel)
			{
				SetMousePosition(pixel.x, pixel.y);
				const auto draw_the_hover_text = [this]()
				{
					hoverText.draw_hover_tooltip(ctx);
				};
				return painted_box(picture_of(draw_the_hover_text)).right != -1;
			}

			// One click by a hero who stands in the middle, as the game loop
			// runs it.
			Click click(GameKey button, Vector2D pixel)
			{
				mock.menus.clear();
				mock.mousePathOverlay.clear();
				place_the_hero();
				SetMousePosition(pixel.x, pixel.y);

				const int before = ctx.gameState->get_time();
				ctx.inputSystem->queue_key(button, 0);
				ctx.inputHandler->reset_key();
				ctx.inputSystem->poll();
				ctx.inputHandler->key_store();
				ctx.inputHandler->key_listen(*ctx.inputSystem);
				mock.player->controller->update(ctx);

				Click result{
					.startsWalk = !mock.mousePathOverlay.empty(),
					.opensMenu = !mock.menus.empty(),
					.time = ctx.gameState->get_time() - before,
				};
				if (result.startsWalk)
				{
					result.walksTo = mock.mousePathOverlay.back();
				}
				return result;
			}

			void expect_no_tile_at(Vector2D pixel)
			{
				SCOPED_TRACE(place_name(pixel));
				const Click left = click(GameKey::MOUSE_LEFT, pixel);
				EXPECT_FALSE(left.startsWalk) << "a covered tile was walked to";
				EXPECT_EQ(left.time, 0);
				EXPECT_FALSE(click(GameKey::MOUSE_RIGHT, pixel).opensMenu)
					<< "a covered tile opened its menu";
				EXPECT_FALSE(hovers_at(pixel)) << "a covered tile was named";
				EXPECT_FALSE(tile_under_mouse(ctx).has_value())
					<< "a tile was given where none is drawn";
			}

			void expect_the_tile_drawn_at(Vector2D pixel)
			{
				SCOPED_TRACE(place_name(pixel));
				const Click left = click(GameKey::MOUSE_LEFT, pixel);
				EXPECT_TRUE(left.startsWalk) << "a tile in sight was refused";

				const int tileSize = hidden.renderer.get_tile_size();
				const int tileLeft =
					left.walksTo.x * tileSize - hidden.renderer.get_camera_x();
				const int tileTop =
					left.walksTo.y * tileSize - hidden.renderer.get_camera_y();
				EXPECT_LE(tileLeft, pixel.x);
				EXPECT_GT(tileLeft + tileSize, pixel.x);
				EXPECT_LE(tileTop, pixel.y);
				EXPECT_GT(tileTop + tileSize, pixel.y);

				EXPECT_TRUE(click(GameKey::MOUSE_RIGHT, pixel).opensMenu)
					<< "a tile in sight opened no menu";
				EXPECT_TRUE(hovers_at(pixel)) << "a tile in sight has no name";
			}

			// Runs a check in both windows at every zoom.
			void at_every_size(const std::function<void()>& check)
			{
				for (const Vector2D window : { ROOMY_WINDOW, SMALL_WINDOW })
				{
					SetWindowSize(window.x, window.y);
					for (int step = 0; step < ZOOM_STEPS; ++step)
					{
						hidden.renderer.zoom_out();
					}
					for (int step = 0; step < ZOOM_STEPS; ++step)
					{
						centre_the_camera();
						check();
						hidden.renderer.zoom_in();
					}
				}
			}
		};

		// The panels run from side to side at the bottom of the window. Their
		// first row of pixels is theirs, and the row above it is the map's.
		[[noreturn]] void the_panels_cover_the_map()
		{
			OpenFloor open{};
			const auto check = [&open]()
			{
				const PaintedBox panels = open.panels_box();
				const int middle = (panels.left + panels.right) / 2 + 1;
				for (const int col : { panels.left, middle, panels.right })
				{
					open.expect_no_tile_at(Vector2D{ col, panels.top });
					open.expect_no_tile_at(Vector2D{ col, panels.bottom });
					open.expect_the_tile_drawn_at(
						Vector2D{ col, panels.top - 1 });
					open.expect_the_tile_drawn_at(Vector2D{ col, 0 });
				}
			};
			open.at_every_size(check);
			finish_the_child();
		}

		// The open minimap covers the map up to the edges of its frame. The
		// strip of map round it is in sight.
		[[noreturn]] void the_open_minimap_covers_the_map()
		{
			OpenFloor open{};
			open.mock.minimap.toggle();
			const auto check = [&open]()
			{
				const PaintedBox minimap = open.minimap_box();
				const int col = (minimap.left + minimap.right) / 2;
				const int row = (minimap.top + minimap.bottom) / 2;
				open.expect_no_tile_at(Vector2D{ col, row });
				open.expect_no_tile_at(Vector2D{ minimap.left, minimap.top });
				open.expect_no_tile_at(
					Vector2D{ minimap.right, minimap.bottom });

				open.expect_the_tile_drawn_at(
					Vector2D{ minimap.left - 1, row });
				open.expect_the_tile_drawn_at(
					Vector2D{ minimap.right + 1, row });
				open.expect_the_tile_drawn_at(Vector2D{ col, minimap.top - 1 });
				open.expect_the_tile_drawn_at(
					Vector2D{ col, minimap.bottom + 1 });
			};
			open.at_every_size(check);
			finish_the_child();
		}

		// The same place on the map answers again once the minimap is closed.
		[[noreturn]] void a_closed_minimap_covers_nothing()
		{
			OpenFloor open{};
			open.mock.minimap.toggle();
			const PaintedBox minimap = open.minimap_box();
			const Vector2D middle{
				(minimap.left + minimap.right) / 2,
				(minimap.top + minimap.bottom) / 2,
			};
			open.expect_no_tile_at(middle);
			open.mock.minimap.toggle();
			open.expect_the_tile_drawn_at(middle);
			finish_the_child();
		}

		// A level smaller than the window ends before the window does.
		[[noreturn]] void nothing_lies_beyond_the_map()
		{
			OpenFloor open{};
			open.mock.map = Map{ SMALL_LEVEL.x, SMALL_LEVEL.y };
			open.lay_unseen_floor();
			open.mock.map.reveal();
			open.place_the_hero();
			open.centre_the_camera();

			const int tileSize = open.hidden.renderer.get_tile_size();
			const int right = SMALL_LEVEL.x * tileSize;
			const int bottom = SMALL_LEVEL.y * tileSize;
			open.expect_the_tile_drawn_at(Vector2D{ right - 1, bottom - 1 });
			open.expect_no_tile_at(Vector2D{ right, bottom - 1 });
			open.expect_no_tile_at(Vector2D{ right - 1, bottom });
			finish_the_child();
		}

		// The map goes on past the window's edges, and none of it is in sight
		// there.
		[[noreturn]] void nothing_lies_outside_the_window()
		{
			OpenFloor open{};
			const int width = open.hidden.renderer.get_screen_width();
			open.expect_the_tile_drawn_at(Vector2D{ width - 1, 0 });
			open.expect_no_tile_at(Vector2D{ width, 0 });
			open.expect_the_tile_drawn_at(Vector2D{ 0, 0 });
			open.expect_no_tile_at(Vector2D{ -1, 0 });
			open.expect_no_tile_at(Vector2D{ 0, -1 });
			finish_the_child();
		}

		[[noreturn]] void an_unseen_tile_is_not_named()
		{
			OpenFloor open{};
			EXPECT_TRUE(open.hovers_at(Vector2D{ 0, 0 }));
			open.lay_unseen_floor();
			EXPECT_FALSE(open.hovers_at(Vector2D{ 0, 0 }))
				<< "an unseen tile was named";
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

	TEST(TileUnderMouseTest, ThePanelsCoverTheMap)
	{
		expect_child_passes(&the_panels_cover_the_map);
	}

	TEST(TileUnderMouseTest, TheOpenMinimapCoversTheMap)
	{
		expect_child_passes(&the_open_minimap_covers_the_map);
	}

	TEST(TileUnderMouseTest, AClosedMinimapCoversNothing)
	{
		expect_child_passes(&a_closed_minimap_covers_nothing);
	}

	TEST(TileUnderMouseTest, NothingLiesBeyondTheMap)
	{
		expect_child_passes(&nothing_lies_beyond_the_map);
	}

	TEST(TileUnderMouseTest, NothingLiesOutsideTheWindow)
	{
		expect_child_passes(&nothing_lies_outside_the_window);
	}

	TEST(TileUnderMouseTest, AnUnseenTileIsNotNamed)
	{
		expect_child_passes(&an_unseen_tile_is_not_named);
	}

} // namespace CppRL
