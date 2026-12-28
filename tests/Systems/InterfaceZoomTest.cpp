// file: InterfaceZoomTest.cpp
//
// The map's zoom moves the map. A menu or a panel that fills the window keeps
// its place, its size and its frame, and a centred menu stands in the middle.
// Each of them has its title on a plate, and the row or tab that is chosen has
// one and the same highlight. Nothing is written on a panel's wooden beams, and
// the keys a screen names stand under its text. Aiming names its keys over the
// map, where they are read on lit stone as well.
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
#include <array>
#include <cstdlib>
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
#include "src/Colors.h"
#include "src/ControlsMenu.h"
#include "src/CreatureClass.h"
#include "src/DamageSource.h"
#include "src/DeathMenu.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/Gui.h"
#include "src/HealthPool.h"
#include "src/InventoryOperations.h"
#include "src/InventoryUI.h"
#include "src/ItemCreator.h"
#include "src/KeyHints.h"
#include "src/LevelUpUI.h"
#include "src/ListMenu.h"
#include "src/MenuAbilityScores.h"
#include "src/MenuEntry.h"
#include "src/MenuName.h"
#include "src/MenuSpellCast.h"
#include "src/MenuThiefSkills.h"
#include "src/MenuTrade.h"
#include "src/MessageSystem.h"
#include "src/NotificationMenu.h"
#include "src/PanelDrawing.h"
#include "src/Player.h"
#include "src/Renderer.h"
#include "src/TargetingMenu.h"
#include "src/ThiefSkills.h"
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

		// How far apart rounding may put two pixels of one shade, in one
		// channel. A letter differs from what is behind it by far more.
		constexpr int UNEVEN_SHADE{ 2 };

		// The text row the pack's first slot stands on, below its tabs.
		constexpr int FIRST_ROW_OF_THE_PACK{ 2 };

		// The least that lies between the last tab and the weight, in pixels.
		constexpr int CLEAR_BESIDE_THE_TABS{ 64 };

		// How many rows over the face of a cap may be its own edge, and up to
		// where above it a panel stays empty.
		constexpr int CAP_EDGE_AT_MOST{ 4 };
		constexpr int EMPTY_ABOVE_A_CAP{ 8 };
		// The most pixels between the faces of two caps, one row apart.
		constexpr int CAP_ROW_GAP_AT_MOST{ 14 };

		// More lines than a death screen has room for.
		constexpr int MANY_MESSAGES{ 12 };

		// A window in which the pack's longest weight line reaches its tabs,
		// and one in which a death screen has room for two of its messages.
		constexpr int NARROW_WINDOW_WIDTH{ 1024 };
		constexpr int LOW_WINDOW_HEIGHT{ 700 };

		// The lines of the character sheet, without and with the blank ones
		// between its six sections.
		constexpr int SHEET_LINES{ 14 };
		constexpr int SHEET_LINES_WITH_BLANKS{ 19 };

		// A wall in torchlight, as bright as all but a tenth of its pixels.
		constexpr Color LIT_STONE{ 114, 105, 92, 255 };

		// Long enough that its menus take many widths, one per length.
		constexpr std::string_view SAMPLE_TITLE{
			"The title is the widest line"
		};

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
				if (!is_same_colour(one, other))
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
			std::vector<Color> picture_of_menu(BaseMenu& menu)
			{
				const auto draw_menu = [&]()
				{
					menu.menu(ctx);
				};
				return picture_of(draw_menu);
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

		// A menu of two rows with the cursor on the first, whose letters and
		// brackets reach below the line the words stand on.
		std::unique_ptr<BaseMenu> list_menu(
			std::string_view title,
			GameContext& ctx)
		{
			const auto choose_nothing = [](GameContext&) {};
			return std::make_unique<ListMenu>(
				std::string{ title },
				std::vector<MenuEntry>{
					MenuEntry{
						.label = "Up [jpgqy]",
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

		// The screen of a player who drowned.
		std::unique_ptr<BaseMenu> death_screen(GameContext& ctx)
		{
			ctx.player()->die(DealtByNobody::DROWNING, ctx);
			return std::make_unique<DeathMenu>(ctx);
		}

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
							ANY_KEY_CONTINUES,
							ctx);
					},
				},
				{
					"controls",
					[](GameContext& ctx) -> std::unique_ptr<BaseMenu>
					{ return std::make_unique<ControlsMenu>(ctx); },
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
					&death_screen,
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
				expected.push_back(
					drawn.picture_of_menu(*screen.open(drawn.ctx)));
				EXPECT_GE(painted_box(expected.back()).right, 0)
					<< screen.name << " drew nothing, so nothing is compared";
			}

			const auto compare = [&]()
			{
				for (size_t index = 0; index < all.size(); ++index)
				{
					const std::vector<Color> picture =
						drawn.picture_of_menu(*all.at(index).open(drawn.ctx));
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
						drawn.picture_of_menu(*list_menu(title, drawn.ctx)));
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

		// The first and last column and row a colour stands in, of these rows
		// of a picture. Its right is -1 when the colour is in none of them.
		PaintedBox box_of_colour(
			const std::vector<Color>& picture,
			Color color,
			int firstRow,
			int lastRow)
		{
			PaintedBox box{
				.left = HIDDEN_WINDOW_WIDTH,
				.right = -1,
				.top = HIDDEN_WINDOW_HEIGHT,
				.bottom = -1,
			};
			for (int row = firstRow; row <= lastRow; ++row)
			{
				for (int col = 0; col < HIDDEN_WINDOW_WIDTH; ++col)
				{
					if (is_same_colour(pixel_at(picture, col, row), color))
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

		// Draws every screen and checks a title's plate hangs in the middle of
		// its top border.
		[[noreturn]] void every_screen_has_its_title_on_a_plate()
		{
			DrawnInterface drawn{};
			for (const NamedScreen& screen : screens())
			{
				const std::vector<Color> picture =
					drawn.picture_of_menu(*screen.open(drawn.ctx));
				const PaintedBox panel = painted_box(picture);
				const int firstTextRow = panel_text_row_y(panel.top, 0);
				const PaintedBox plate = box_of_colour(
					picture,
					TITLE_PLATE_FACE,
					panel.top,
					firstTextRow - 1);
				EXPECT_GE(plate.right, 0) << screen.name << " has no plate";
				EXPECT_NEAR(
					plate.left - panel.left,
					panel.right - plate.right,
					UNEVEN_PIXEL)
					<< screen.name << ": the plate is off the middle";
			}
			finish_the_child();
		}

		// The screens that name keys on a panel of their own.
		std::vector<NamedScreen> screens_with_hints()
		{
			std::vector<NamedScreen> named = screens();
			const auto names_no_key = [](const NamedScreen& screen)
			{
				return screen.name == "list menu" || screen.name == "trade";
			};
			std::erase_if(named, names_no_key);
			named.push_back(
				{
					"ability scores",
					[](GameContext& ctx) -> std::unique_ptr<BaseMenu>
					{ return std::make_unique<MenuAbilityScores>(ctx); },
				});
			named.push_back(
				{
					"thief skills",
					[](GameContext& ctx) -> std::unique_ptr<BaseMenu>
					{
						const auto keep_nothing =
						[](std::array<int, THIEF_SKILL_COUNT>, GameContext&) {};
						return std::make_unique<MenuThiefSkills>(
							ctx,
							thief_skill_allocation_for(
								ctx.player_concrete(),
								1),
							keep_nothing);
					},
				});
			named.push_back(
				{
					"spells",
					[](GameContext& ctx) -> std::unique_ptr<BaseMenu>
					{
						return std::make_unique<MenuSpellCast>(
							ctx.player_concrete(),
							ctx);
					},
				});
			named.push_back(
				{
					"the pack's list",
					[](GameContext& ctx) -> std::unique_ptr<BaseMenu>
					{
						return std::make_unique<InventoryUI>(
							ctx.player_concrete(),
							InventoryScreen::BACKPACK,
							ctx);
					},
				});
			return named;
		}

		// The caps a panel ends with. Those further up, past a gap wider than
		// the one between two rows of caps, are part of its text.
		PaintedBox caps_at_the_foot(
			const std::vector<Color>& picture,
			int firstRow,
			int lastRow)
		{
			const PaintedBox all =
				box_of_colour(picture, KEY_CAP_FACE, firstRow, lastRow);
			if (all.right < 0)
			{
				return all;
			}
			int top = all.bottom;
			for (
				int row = all.bottom;
				row >= all.top && row >= top - CAP_ROW_GAP_AT_MOST;
				--row)
			{
				if (box_of_colour(picture, KEY_CAP_FACE, row, row).right >= 0)
				{
					top = row;
				}
			}
			return box_of_colour(picture, KEY_CAP_FACE, top, lastRow);
		}

		// Checks one screen against its own panel with nothing on it: what was
		// written lies between the beams, but for the title's plate, and the
		// rows right over the caps are empty.
		void expect_clear_writing(
			DrawnInterface& drawn,
			const NamedScreen& screen)
		{
			const std::vector<Color> picture =
				drawn.picture_of_menu(*screen.open(drawn.ctx));
			const PaintedBox panel = painted_box(picture);
			const auto draw_bare_panel = [&]()
			{
				drawn.hidden.renderer.draw_frame(
					Vector2D{ panel.left, panel.top },
					panel.right - panel.left + 1,
					panel.bottom - panel.top + 1,
					*drawn.ctx.tileConfig);
			};
			const std::vector<Color> written =
				difference_of(picture, picture_of(draw_bare_panel));

			const int firstTextRow = panel_text_row_y(panel.top, 0);
			const PaintedBox plate = box_of_colour(
				picture,
				TITLE_PLATE_FACE,
				panel.top,
				firstTextRow - 1);
			const PaintedBox caps =
				caps_at_the_foot(picture, firstTextRow, panel.bottom);
			EXPECT_GE(plate.right, 0) << screen.name << " has no title";
			EXPECT_GE(caps.right, 0) << screen.name << " shows no key";

			int onTheBeams{ 0 };
			int overTheCaps{ 0 };
			int text{ 0 };
			for (int row = panel.top; row <= panel.bottom; ++row)
			{
				for (int col = panel.left; col <= panel.right; ++col)
				{
					if (pixel_at(written, col, row).r == 0)
					{
						continue;
					}
					const bool isOnABeam =
						row < panel.top + GUI_FRAME_TOP_RULE_DEPTH ||
						row > panel.bottom - GUI_FRAME_BOTTOM_RULE_DEPTH ||
						col < panel.left + GUI_FRAME_RULE_WIDTH ||
						col > panel.right - GUI_FRAME_RULE_WIDTH;
					const bool isTheTitle = row < firstTextRow &&
						col >= plate.left - CAP_EDGE_AT_MOST &&
						col <= plate.right + CAP_EDGE_AT_MOST;
					if (isOnABeam && !isTheTitle)
					{
						++onTheBeams;
					}
					if (row >= caps.top - EMPTY_ABOVE_A_CAP &&
						row < caps.top - CAP_EDGE_AT_MOST)
					{
						++overTheCaps;
					}
					if (row >= firstTextRow &&
						row < caps.top - EMPTY_ABOVE_A_CAP)
					{
						++text;
					}
				}
			}
			EXPECT_EQ(onTheBeams, 0) << screen.name << " writes on its beams";
			EXPECT_EQ(overTheCaps, 0)
				<< screen.name << ": the text runs into the keys";
			EXPECT_GT(text, 0) << screen.name << " has no text over its keys";
		}

		[[noreturn]] void writing_keeps_off_the_beams()
		{
			DrawnInterface drawn{};
			drawn.ctx.player_concrete().spellcasting.memorizedSpells = {
				"magic_missile"
			};
			for (int count = 0; count < MANY_MESSAGES; ++count)
			{
				drawn.mock.messages.message(
					ColorPairId::WHITE_BLACK,
					"The goblin hits you.",
					MessageCompletion::FINISHED);
			}
			for (const NamedScreen& screen : screens_with_hints())
			{
				expect_clear_writing(drawn, screen);
			}

			SetWindowSize(HIDDEN_WINDOW_WIDTH, LOW_WINDOW_HEIGHT);
			expect_clear_writing(
				drawn,
				NamedScreen{ "death in a low window", &death_screen });
			const auto open_worn = [](GameContext& ctx)
			{
				return std::make_unique<InventoryUI>(
					ctx.player_concrete(),
					InventoryScreen::EQUIPMENT,
					ctx);
			};
			expect_clear_writing(
				drawn,
				NamedScreen{ "the pack in a low window", open_worn });
			SetWindowSize(HIDDEN_WINDOW_WIDTH, HIDDEN_WINDOW_HEIGHT);

			// A level gained is written on no panel, so only its key is asked
			// for.
			LevelUpUI levelGained{ drawn.ctx.player_concrete(), 2 };
			const std::vector<Color> picture =
				drawn.picture_of_menu(levelGained);
			EXPECT_GE(
				box_of_colour(
					picture,
					KEY_CAP_FACE,
					0,
					HIDDEN_WINDOW_HEIGHT - 1)
					.right,
				0)
				<< "a level gained shows no key";
			finish_the_child();
		}

		// Whether two pixels have the same shade, but for its rounding.
		bool is_alike(Color one, Color other)
		{
			return std::abs(one.r - other.r) <= UNEVEN_SHADE &&
				std::abs(one.g - other.g) <= UNEVEN_SHADE &&
				std::abs(one.b - other.b) <= UNEVEN_SHADE;
		}

		// Draws the character sheet in a window with room to spare, and in
		// lower ones down to the lowest that holds its lines. What stands
		// around its key is the same in all of them, so no line runs into the
		// key. The blank lines go only where they do not fit.
		[[noreturn]] void the_sheet_keeps_clear_of_its_key_in_a_low_window()
		{
			DrawnInterface drawn{};
			constexpr std::array HINTS{
				KeyHint{ KeyName::ESCAPE_OR_SPACE, "close" },
			};
			const auto height_for = [&](int rows)
			{
				return panel_height_with_hints(
					drawn.hidden.renderer,
					HINTS,
					HIDDEN_WINDOW_WIDTH,
					rows);
			};
			const auto draw_sheet_in = [&](int windowHeight)
			{
				SetWindowSize(HIDDEN_WINDOW_WIDTH, windowHeight);
				CharacterSheetUI sheet{ drawn.ctx.player_concrete() };
				return drawn.picture_of_menu(sheet);
			};
			const std::vector<Color> roomy =
				draw_sheet_in(HIDDEN_WINDOW_HEIGHT);
			const PaintedBox cap =
				box_of_colour(roomy, KEY_CAP_FACE, 0, HIDDEN_WINDOW_HEIGHT - 1);
			exit_unless(cap.right >= 0, "the sheet shows no key");
			const Color xpColor =
				Renderer::get_color_pair(ColorPairId::CYAN_BLACK).foreground;

			const int lowest = height_for(SHEET_LINES);
			const int lowestWithBlanks = height_for(SHEET_LINES_WITH_BLANKS);
			const std::array windowHeights{
				lowest,
				lowestWithBlanks - 1,
				lowestWithBlanks,
				HIDDEN_WINDOW_HEIGHT,
			};
			for (const int height : windowHeights)
			{
				const std::vector<Color> picture = draw_sheet_in(height);
				const int moved = HIDDEN_WINDOW_HEIGHT - height;
				int different{ 0 };
				for (
					int row = cap.top - EMPTY_ABOVE_A_CAP;
					row < HIDDEN_WINDOW_HEIGHT - GUI_FRAME_BOTTOM_RULE_DEPTH;
					++row)
				{
					for (
						int col = GUI_FRAME_RULE_WIDTH;
						col < HIDDEN_WINDOW_WIDTH - GUI_FRAME_RULE_WIDTH;
						++col)
					{
						if (!is_alike(
								pixel_at(picture, col, row - moved),
								pixel_at(roomy, col, row)))
						{
							++different;
						}
					}
				}
				EXPECT_EQ(different, 0)
					<< "a line runs into the key, window " << height;

				// The experience is the second section.
				const PaintedBox experience =
					box_of_colour(picture, xpColor, 0, height - 1);
				const bool isAfterABlank =
					experience.top >= panel_text_row_y(0, 2);
				EXPECT_EQ(isAfterABlank, height >= lowestWithBlanks)
					<< "window " << height;
			}
			finish_the_child();
		}

		// Draws the aiming screen over lit stone. What lies behind its words is
		// no lighter than a title's plate, on which every colour of text can
		// be read (ColorPairTest). The map still shows through, and nothing
		// covers it under the words.
		[[noreturn]] void aiming_is_read_over_lit_stone()
		{
			DrawnInterface drawn{};
			drawn.mock.map.init_tiles();
			const auto aim_at_nothing = [](bool, Vector2D, GameContext&) {};
			TargetingMenu aiming{ 0, 0, aim_at_nothing, drawn.ctx };
			const auto picture_over = [&](Color ground)
			{
				const auto draw_aiming = [&]()
				{
					ClearBackground(ground);
					aiming.menu(drawn.ctx);
				};
				return picture_of(draw_aiming);
			};
			const std::vector<Color> onStone = picture_over(LIT_STONE);
			const std::vector<Color> onBlack =
				picture_over(Color{ 0, 0, 0, 255 });

			const PaintedBox caps = box_of_colour(
				onStone,
				KEY_CAP_FACE,
				0,
				HIDDEN_WINDOW_HEIGHT - 1);
			EXPECT_GE(caps.right, 0) << "aiming shows no key";
			// No word reaches the first column or the last.
			for (const int col : { 0, HIDDEN_WINDOW_WIDTH - 1 })
			{
				for (int row = 0; row <= caps.bottom; ++row)
				{
					const Color behind = pixel_at(onStone, col, row);
					EXPECT_LE(behind.r, TITLE_PLATE_FACE.r) << row;
					EXPECT_LE(behind.g, TITLE_PLATE_FACE.g) << row;
					EXPECT_LE(behind.b, TITLE_PLATE_FACE.b) << row;
					EXPECT_FALSE(
						is_same_colour(behind, pixel_at(onBlack, col, row)))
						<< "the map is hidden, row " << row;
				}
				EXPECT_TRUE(is_same_colour(
					pixel_at(onStone, col, caps.bottom + UI_TEXT_ROW_PITCH),
					LIT_STONE))
					<< "the map is dark under the words";
			}
			finish_the_child();
		}

		// Fills the pack past what the player can carry, and checks what that
		// changes on the screen: two lines in red, clear of the beam above and
		// of the first row below. The weight is as far from the last tab as the
		// tabs are from each other, in a narrow window as well, where it is cut
		// to what fits.
		[[noreturn]] void an_overloaded_pack_says_so_beside_its_tabs()
		{
			DrawnInterface drawn{};
			Player& player = drawn.ctx.player_concrete();
			const auto draw_pack = [&]()
			{
				InventoryUI pack{
					player,
					InventoryScreen::EQUIPMENT,
					drawn.ctx,
				};
				return drawn.picture_of_menu(pack);
			};
			const std::vector<Color> light = draw_pack();
			SetWindowSize(NARROW_WINDOW_WIDTH, HIDDEN_WINDOW_HEIGHT);
			const std::vector<Color> lightAndNarrow = draw_pack();
			while (!InventoryOperations::is_overloaded(
				player,
				*drawn.ctx.dataManager))
			{
				const auto added = InventoryOperations::add_item(
					player.inventoryData,
					ItemCreator::create(
						"plate_mail",
						player.position,
						drawn.ctx));
				exit_unless(added.has_value(), "the pack is full too soon");
			}
			const std::vector<Color> heavyAndNarrow = draw_pack();
			SetWindowSize(HIDDEN_WINDOW_WIDTH, HIDDEN_WINDOW_HEIGHT);
			const std::vector<Color> heavy = draw_pack();

			const InventoryActions::TabBox lastTab =
				InventoryActions::tab_boxes(drawn.hidden.renderer).back();
			const int tabsEnd = lastTab.pixelX + lastTab.width;
			const int warningRow = panel_text_row_y(0, 1);
			const auto expect_place = [&](const PaintedBox& changed, int width)
			{
				EXPECT_GE(changed.top, panel_text_row_y(0, 0)) << width;
				EXPECT_LT(
					changed.bottom,
					panel_text_row_y(0, FIRST_ROW_OF_THE_PACK))
					<< width;
				EXPECT_LT(changed.right, width - UI_PANEL_SIDE_BORDER) << width;
			};
			expect_place(
				painted_box(difference_of(light, heavy)),
				HIDDEN_WINDOW_WIDTH);
			expect_place(
				painted_box(difference_of(lightAndNarrow, heavyAndNarrow)),
				NARROW_WINDOW_WIDTH);

			const Color red =
				Renderer::get_color_pair(ColorPairId::RED_BLACK).foreground;
			for (
				const std::vector<Color>* picture : { &heavy, &heavyAndNarrow })
			{
				const PaintedBox weight = box_of_colour(
					*picture,
					red,
					panel_text_row_y(0, 0),
					warningRow - 1);
				const PaintedBox warning = box_of_colour(
					*picture,
					red,
					warningRow,
					warningRow + UI_TEXT_ROW_PITCH - 1);
				EXPECT_GE(weight.right, 0) << "the weight is not in red";
				EXPECT_GE(weight.left, tabsEnd + CLEAR_BESIDE_THE_TABS)
					<< "the weight is too near the tabs";
				EXPECT_GE(warning.right, 0) << "nothing warns of the load";
				EXPECT_NEAR(warning.right, weight.right, EMPTY_ABOVE_A_CAP)
					<< "the warning does not end where the weight does";
			}
			finish_the_child();
		}

		// Checks the highlight lies under one row: its gold line runs even
		// and untouched above and below exactly the text's columns, and is
		// fading one pixel past them.
		void expect_highlight(
			std::string_view name,
			const std::vector<Color>& picture,
			Vector2D textPlace,
			int textWidth)
		{
			const Color bar =
				Renderer::get_color_pair(ColorPairId::HIGHLIGHT_COLOR)
					.background;
			const int textRight = textPlace.x + textWidth - 1;
			const int lastRow = textPlace.y + UI_TEXT_ROW_PITCH - 1;
			const Color gold = pixel_at(picture, textPlace.x, textPlace.y);
			EXPECT_GT(gold.r, bar.r) << name << " has no gold line";
			for (const int line : { textPlace.y, lastRow })
			{
				for (int col = textPlace.x; col <= textRight; ++col)
				{
					EXPECT_TRUE(
						is_same_colour(pixel_at(picture, col, line), gold))
						<< name << ": the line is broken at " << col << ", "
						<< line;
				}
				EXPECT_LT(pixel_at(picture, textPlace.x - 1, line).r, gold.r)
					<< name << ": the bar begins too far left";
				EXPECT_LT(pixel_at(picture, textRight + 1, line).r, gold.r)
					<< name << ": the bar ends too far right";
			}
			// The row under the top line and the one over the bottom line
			// are free of letters.
			for (const int clear : { textPlace.y + 1, lastRow - 1 })
			{
				for (int col = textPlace.x; col <= textRight; ++col)
				{
					EXPECT_TRUE(
						is_same_colour(pixel_at(picture, col, clear), bar))
						<< name << ": a letter touches the line at " << col
						<< ", " << clear;
				}
			}
		}

		// Draws a menu and the pack, and checks the highlight on the menu's
		// chosen row, the pack's chosen row and the pack's open tab.
		[[noreturn]] void every_highlight_is_the_same()
		{
			DrawnInterface drawn{};
			const std::vector<Color> menu =
				drawn.picture_of_menu(*list_menu("Main menu", drawn.ctx));
			const PaintedBox panel = painted_box(menu);
			const int panelWidth = panel.right - panel.left + 1;
			expect_highlight(
				"list menu",
				menu,
				Vector2D{
					panel.left + UI_PANEL_SIDE_BORDER,
					panel_text_row_y(panel.top, 0),
				},
				panelWidth - 2 * UI_PANEL_SIDE_BORDER);

			InventoryUI packScreen{
				drawn.ctx.player_concrete(),
				InventoryScreen::EQUIPMENT,
				drawn.ctx,
			};
			const std::vector<Color> pack = drawn.picture_of_menu(packScreen);
			expect_highlight(
				"the pack's first row",
				pack,
				Vector2D{
					UI_PANEL_SIDE_BORDER,
					panel_text_row_y(0, FIRST_ROW_OF_THE_PACK),
				},
				HIDDEN_WINDOW_WIDTH - 2 * UI_PANEL_SIDE_BORDER);

			const InventoryActions::TabBox openTab =
				InventoryActions::tab_boxes(drawn.hidden.renderer).front();
			expect_highlight(
				"the pack's open tab",
				pack,
				Vector2D{ openTab.pixelX, panel_text_row_y(0, 0) },
				openTab.width);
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

	TEST(InterfaceZoomTest, EveryScreenHasItsTitleOnAPlate)
	{
		expect_child_passes(&every_screen_has_its_title_on_a_plate);
	}

	TEST(InterfaceZoomTest, WritingKeepsOffTheBeams)
	{
		expect_child_passes(&writing_keeps_off_the_beams);
	}

	TEST(InterfaceZoomTest, TheSheetKeepsClearOfItsKeyInALowWindow)
	{
		expect_child_passes(&the_sheet_keeps_clear_of_its_key_in_a_low_window);
	}

	TEST(InterfaceZoomTest, AimingIsReadOverLitStone)
	{
		expect_child_passes(&aiming_is_read_over_lit_stone);
	}

	TEST(InterfaceZoomTest, AnOverloadedPackSaysSoBesideItsTabs)
	{
		expect_child_passes(&an_overloaded_pack_says_so_beside_its_tabs);
	}

	TEST(InterfaceZoomTest, EveryHighlightIsTheSame)
	{
		expect_child_passes(&every_highlight_is_the_same);
	}

	TEST(InterfaceZoomTest, TheBottomPanelsColumnsStayPut)
	{
		expect_child_passes(&the_bottom_panels_columns_stay_put);
	}

	// end of file: InterfaceZoomTest.cpp

} // namespace CppRL
