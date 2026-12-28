// file: InventoryScrollTest.cpp
//
// The inventory in a window too low for all its rows. The chosen row is always
// on the screen and nothing is printed over it, the arrows in the border bring
// the rows past an edge, and the last slot can be reached with the keyboard
// alone and with the mouse alone. Between the rows and the keys the chosen item
// has a line of its own.
//
// first_shown_row only calculates. The other tests draw, so they run in a child
// with a hidden window (tests/mocks/HiddenRenderer.h) and skip where no OpenGL
// driver exists, as on the CI runner.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=InventoryScrollTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <memory>
#include <ranges>
#include <utility>
#include <vector>

#include <raylib.h>

#include "src/ArmorClass.h"
#include "src/Colors.h"
#include "src/EquipmentSlot.h"
#include "src/GameContext.h"
#include "src/HealthPool.h"
#include "src/InputSystem.h"
#include "src/InventoryOperations.h"
#include "src/InventoryUI.h"
#include "src/Item.h"
#include "src/ItemCreator.h"
#include "src/MenuManager.h"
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
		using InventoryActions::first_shown_row;
		using InventoryActions::scroll_arrow;
		using InventoryActions::ScrollDirection;
		using InventoryActions::ShownRows;

		constexpr Vector2D PLAYER_TILE{ 2, 2 };
		constexpr int CARRIER_STRENGTH{ 18 };

		// Heights a browser gives on small screens. The lower one shows nine
		// of the fifteen slots.
		constexpr int LOW_WINDOW{ 704 };
		constexpr int LOWEST_WINDOW{ 576 };
		constexpr size_t SLOTS{ 15 };
		constexpr size_t LAST_SLOT{ SLOTS - 1 };
		constexpr int SLOTS_HIDDEN_IN_THE_LOW_WINDOW{ 2 };

		// The text row a pane's first row stands on, below the tabs.
		constexpr int FIRST_ROW{ 2 };

		// Where a slot's icon ends. The icon is art drawn smaller than it is,
		// and rounding picks other dots of it on another row of the window.
		constexpr int ICON_END{ UI_PANEL_SIDE_BORDER + 28 };

		// More kinds of items than the lowest window has lines.
		constexpr std::array PACKED_ITEMS{
			"health_potion",
			"mana_potion",
			"scroll_teleport",
			"scroll_sleep",
			"scroll_lightning",
			"dagger",
			"club",
			"plate_mail",
			"helm_of_telepathy",
			"helm_of_brilliance",
			"lockpick",
			"torch",
		};

		// The least that keeps the chosen item's line from the rows above it
		// and the keys below it, its letters measured.
		constexpr int CLEAR_GAP{ 6 };

		// The inventory open on a player who wears a helm on the head and a
		// lockpick in the tool slot, the first slot and the last.
		class OpenPack
		{
		public:
			HiddenRenderer hidden{};
			MockGameContext mock{};
			GameContext ctx{};
			InventoryScreen screen{};

			explicit OpenPack(InventoryScreen openedScreen) :
				screen(openedScreen)
			{
				load_menu_art(hidden.renderer);
				load_sheet(hidden.renderer, TileSheet::SHEET_SLOTS);
				ctx = mock.to_game_context();
				ctx.renderer = &hidden.renderer;
				mock.player = std::make_unique<Player>(PLAYER_TILE);
				Player& player = *mock.player;
				player.healthPool = std::make_unique<HealthPool>(20);
				player.armorClass = std::make_unique<ArmorClass>(10);
				player.set_strength(CARRIER_STRENGTH);
				player.set_body_plan(ctx.bodyPlanRegistry->get("humanoid"));
				wear("helm_of_telepathy", EquipmentSlot::HEAD);
				wear("lockpick", EquipmentSlot::TOOL);
				for (const char* itemKey : PACKED_ITEMS)
				{
					exit_unless(
						InventoryOperations::add_item(
							player.inventoryData,
							ItemCreator::create(itemKey, PLAYER_TILE, ctx))
							.has_value(),
						"the item did not fit the pack");
				}
				mock.menus.push_back(
					std::make_unique<InventoryUI>(player, screen, ctx));
			}

			void wear(const char* itemKey, EquipmentSlot slot)
			{
				auto item = ItemCreator::create(itemKey, PLAYER_TILE, ctx);
				item->identify_all();
				load_sheet(hidden.renderer, item->get_display_tile().sheet);
				mock.player->wear(std::move(item), slot);
			}

			[[nodiscard]] bool is_worn(EquipmentSlot slot) const
			{
				return mock.player->get_equipped_item(slot) != nullptr;
			}

			// The picture of the frame that takes this key.
			std::vector<Color> press(GameKey key)
			{
				ctx.inputSystem->queue_key(key, 0);
				const auto run_the_menus = [&]()
				{
					ctx.menuManager->handle_menus(*ctx.menus, ctx);
				};
				return picture_of(run_the_menus);
			}

			std::vector<Color> press(GameKey key, size_t times)
			{
				std::vector<Color> picture = press(GameKey::NONE);
				for (size_t count = 0; count < times; ++count)
				{
					picture = press(key);
				}
				return picture;
			}

			std::vector<Color> click(int pixelX, int pixelY)
			{
				SetMousePosition(pixelX, pixelY);
				return press(GameKey::MOUSE_LEFT);
			}

			[[nodiscard]] Rectangle arrow_place(ScrollDirection direction) const
			{
				return scroll_arrow(hidden.renderer, screen, direction);
			}

			std::vector<Color> click_arrow(ScrollDirection direction)
			{
				const Rectangle arrow = arrow_place(direction);
				return click(
					static_cast<int>(arrow.x + arrow.width / 2),
					static_cast<int>(arrow.y + arrow.height / 2));
			}
		};

		// The top of the highlighted row under the tabs, or -1.
		int highlighted_row_top(const std::vector<Color>& picture)
		{
			const Color bar =
				Renderer::get_color_pair(ColorPairId::HIGHLIGHT_COLOR)
					.background;
			const int middle = HIDDEN_WINDOW_WIDTH / 2;
			for (
				int row = panel_text_row_y(0, FIRST_ROW);
				row < HIDDEN_WINDOW_HEIGHT;
				++row)
			{
				if (is_same_colour(pixel_at(picture, middle, row), bar))
				{
					// The bar begins under the highlight's gold line.
					return row - 1;
				}
			}
			return -1;
		}

		// The texts of one row of a picture, from the row's top.
		std::vector<Color> strip_of(
			const std::vector<Color>& picture,
			int rowTop)
		{
			std::vector<Color> strip{};
			for (int row = rowTop; row < rowTop + UI_TEXT_ROW_PITCH; ++row)
			{
				for (
					int col = ICON_END;
					col < HIDDEN_WINDOW_WIDTH - UI_PANEL_SIDE_BORDER;
					++col)
				{
					strip.push_back(pixel_at(picture, col, row));
				}
			}
			return strip;
		}

		int differing_pixels(
			const std::vector<Color>& one,
			const std::vector<Color>& other)
		{
			return static_cast<int>(std::ranges::count_if(
				difference_of(one, other),
				[](const Color& pixel) { return pixel.r != 0; }));
		}

		// Whether an arrow is painted in its place: the border there holds a
		// colour far brighter than the panel and its shadow. The first and the
		// last line of a row are left out, for a highlight's own end there.
		bool is_arrow_drawn(
			const OpenPack& open,
			const std::vector<Color>& picture,
			ScrollDirection direction)
		{
			constexpr int BRIGHTER_THAN_THE_PANEL{ 120 };
			const Rectangle arrow = open.arrow_place(direction);
			const int right = static_cast<int>(arrow.x + arrow.width);
			const int lastLine = static_cast<int>(arrow.y + arrow.height) - 1;
			for (int row = static_cast<int>(arrow.y) + 1; row < lastLine; ++row)
			{
				for (int col = static_cast<int>(arrow.x); col < right; ++col)
				{
					if (pixel_at(picture, col, row).r > BRIGHTER_THAN_THE_PANEL)
					{
						return true;
					}
				}
			}
			return false;
		}

		// Chooses every slot from the first to the last. In a low window each
		// looks as it does in one with room for all fifteen: a line printed
		// over it would show.
		[[noreturn]] void every_chosen_slot_is_whole()
		{
			OpenPack open{ InventoryScreen::EQUIPMENT };
			SetMousePosition(0, 0);
			std::vector<std::vector<Color>> whole{};
			for (size_t slot = 0; slot < SLOTS; ++slot)
			{
				const std::vector<Color> picture =
					open.press(slot == 0 ? GameKey::NONE : GameKey::DOWN);
				const int rowTop = highlighted_row_top(picture);
				EXPECT_EQ(
					rowTop,
					panel_text_row_y(0, FIRST_ROW + static_cast<int>(slot)))
					<< "with room for all, slot " << slot;
				whole.push_back(strip_of(picture, rowTop));
			}
			for (const int height : { LOW_WINDOW, LOWEST_WINDOW })
			{
				open.press(GameKey::UP, LAST_SLOT);
				SetWindowSize(HIDDEN_WINDOW_WIDTH, height);
				for (size_t slot = 0; slot < SLOTS; ++slot)
				{
					const std::vector<Color> picture =
						open.press(slot == 0 ? GameKey::NONE : GameKey::DOWN);
					const int rowTop = highlighted_row_top(picture);
					exit_unless(rowTop >= 0, "the chosen slot is not shown");
					EXPECT_EQ(
						differing_pixels(
							strip_of(picture, rowTop),
							whole.at(slot)),
						0)
						<< "slot " << slot << " in a window " << height;
				}
			}
			finish_the_child();
		}

		// Down to the last row and up again ends in the picture it began with,
		// the first heading included.
		[[noreturn]] void scrolling_back_shows_the_first_rows_again()
		{
			for (
				const InventoryScreen screen :
				{ InventoryScreen::EQUIPMENT, InventoryScreen::BACKPACK })
			{
				OpenPack open{ screen };
				SetWindowSize(HIDDEN_WINDOW_WIDTH, LOWEST_WINDOW);
				SetMousePosition(0, 0);
				const std::vector<Color> before = open.press(GameKey::NONE);
				const std::vector<Color> atTheEnd =
					open.press(GameKey::DOWN, SLOTS);
				EXPECT_GT(differing_pixels(before, atTheEnd), 0);
				const std::vector<Color> after = open.press(GameKey::UP, SLOTS);
				EXPECT_EQ(differing_pixels(before, after), 0)
					<< "pane " << static_cast<int>(screen);
			}
			finish_the_child();
		}

		// Clicks the lower arrow until the last slot is in, takes off what it
		// holds, and goes back up for the first.
		[[noreturn]] void the_mouse_alone_reaches_both_ends()
		{
			OpenPack open{ InventoryScreen::EQUIPMENT };
			std::vector<Color> picture = open.press(GameKey::NONE);
			EXPECT_FALSE(is_arrow_drawn(open, picture, ScrollDirection::UP));
			EXPECT_FALSE(is_arrow_drawn(open, picture, ScrollDirection::DOWN))
				<< "an arrow, and every slot is on the screen";

			SetWindowSize(HIDDEN_WINDOW_WIDTH, LOW_WINDOW);
			picture = open.press(GameKey::NONE);
			EXPECT_FALSE(is_arrow_drawn(open, picture, ScrollDirection::UP));
			EXPECT_TRUE(is_arrow_drawn(open, picture, ScrollDirection::DOWN));
			for (int count = 0; count < SLOTS_HIDDEN_IN_THE_LOW_WINDOW; ++count)
			{
				picture = open.click_arrow(ScrollDirection::DOWN);
			}
			EXPECT_TRUE(is_arrow_drawn(open, picture, ScrollDirection::UP));
			EXPECT_FALSE(is_arrow_drawn(open, picture, ScrollDirection::DOWN));

			// The arrows stand beside the first row shown and the last.
			const int lastRow =
				static_cast<int>(LAST_SLOT) - SLOTS_HIDDEN_IN_THE_LOW_WINDOW;
			EXPECT_EQ(
				static_cast<int>(open.arrow_place(ScrollDirection::UP).y),
				panel_text_row_y(0, FIRST_ROW));
			EXPECT_EQ(
				static_cast<int>(open.arrow_place(ScrollDirection::DOWN).y),
				panel_text_row_y(0, FIRST_ROW + lastRow));

			open.click(
				HIDDEN_WINDOW_WIDTH / 2,
				panel_text_row_y(0, FIRST_ROW + lastRow) + 1);
			EXPECT_FALSE(open.is_worn(EquipmentSlot::TOOL))
				<< "the click did not land on the last slot";
			EXPECT_TRUE(open.is_worn(EquipmentSlot::HEAD));

			for (int count = 0; count < SLOTS_HIDDEN_IN_THE_LOW_WINDOW; ++count)
			{
				picture = open.click_arrow(ScrollDirection::UP);
			}
			EXPECT_FALSE(is_arrow_drawn(open, picture, ScrollDirection::UP));
			open.click(
				HIDDEN_WINDOW_WIDTH / 2,
				panel_text_row_y(0, FIRST_ROW) + 1);
			EXPECT_FALSE(open.is_worn(EquipmentSlot::HEAD))
				<< "the click did not land on the first slot";
			finish_the_child();
		}

		// Clicks one arrow until it is gone. Every click moves the list.
		std::vector<Color> click_to_the_end(
			OpenPack& open,
			std::vector<Color> picture,
			ScrollDirection direction)
		{
			for (
				size_t count = 0; count < 2 * PACKED_ITEMS.size() &&
				is_arrow_drawn(open, picture, direction);
				++count)
			{
				const std::vector<Color> moved = open.click_arrow(direction);
				exit_unless(
					differing_pixels(picture, moved) > 0,
					"a click on the arrow moved nothing");
				picture = moved;
			}
			EXPECT_FALSE(is_arrow_drawn(open, picture, direction));
			return picture;
		}

		// The same in a list with headings between its items, where the arrows
		// have to get past the headings too. Back at the top it looks as it
		// did, the first heading included.
		[[noreturn]] void the_mouse_alone_gets_past_the_headings()
		{
			OpenPack open{ InventoryScreen::BACKPACK };
			SetWindowSize(HIDDEN_WINDOW_WIDTH, LOWEST_WINDOW);
			const std::vector<Color> top = open.press(GameKey::NONE);
			EXPECT_TRUE(is_arrow_drawn(open, top, ScrollDirection::DOWN));
			const std::vector<Color> end =
				click_to_the_end(open, top, ScrollDirection::DOWN);
			EXPECT_TRUE(is_arrow_drawn(open, end, ScrollDirection::UP));
			const std::vector<Color> again =
				click_to_the_end(open, end, ScrollDirection::UP);
			EXPECT_EQ(differing_pixels(top, again), 0);
			finish_the_child();
		}

		// Clicks each arrow until it is gone, and then its place once more. No
		// row is there, so nothing is used or taken off.
		[[noreturn]] void a_click_where_an_arrow_was_does_nothing()
		{
			for (
				const InventoryScreen screen :
				{ InventoryScreen::EQUIPMENT, InventoryScreen::BACKPACK })
			{
				OpenPack open{ screen };
				SetWindowSize(HIDDEN_WINDOW_WIDTH, LOWEST_WINDOW);
				std::vector<Color> picture = open.press(GameKey::NONE);
				for (
					const ScrollDirection direction :
					{ ScrollDirection::DOWN, ScrollDirection::UP })
				{
					picture = click_to_the_end(open, picture, direction);
					const std::vector<Color> after =
						open.click_arrow(direction);
					EXPECT_EQ(differing_pixels(picture, after), 0)
						<< "one click more changed pane "
						<< static_cast<int>(screen);
					picture = after;
				}
			}
			finish_the_child();
		}

		// A click on the first or the last pixel between the borders is on the
		// row. One pixel further out it is on none.
		[[noreturn]] void a_row_ends_at_the_borders()
		{
			constexpr int ROW_BEGIN{ UI_PANEL_SIDE_BORDER };
			constexpr int ROW_END{ HIDDEN_WINDOW_WIDTH - UI_PANEL_SIDE_BORDER };
			constexpr int LAST_ROW{ FIRST_ROW + static_cast<int>(LAST_SLOT) };
			const int headY = panel_text_row_y(0, FIRST_ROW) + 1;
			const int toolY = panel_text_row_y(0, LAST_ROW) + 1;
			OpenPack open{ InventoryScreen::EQUIPMENT };

			open.click(ROW_BEGIN - 1, headY);
			EXPECT_TRUE(open.is_worn(EquipmentSlot::HEAD))
				<< "a click in the left border was on a row";
			open.click(ROW_END, toolY);
			EXPECT_TRUE(open.is_worn(EquipmentSlot::TOOL))
				<< "a click in the right border was on a row";

			open.click(ROW_BEGIN, headY);
			EXPECT_FALSE(open.is_worn(EquipmentSlot::HEAD))
				<< "the first pixel of a row does not react";
			open.click(ROW_END - 1, toolY);
			EXPECT_FALSE(open.is_worn(EquipmentSlot::TOOL))
				<< "the last pixel of a row does not react";
			finish_the_child();
		}

		// The chosen item is named between the rows and the keys, as far from
		// the one as from the other. An empty slot leaves the line blank. The
		// helm's name has letters that rise and letters that hang, so its box
		// is as high as the line's letters get.
		[[noreturn]] void the_chosen_item_has_a_line_of_its_own()
		{
			OpenPack open{ InventoryScreen::EQUIPMENT };
			SetMousePosition(0, 0);
			for (
				const int height :
				{ LOW_WINDOW, LOWEST_WINDOW, LOWEST_WINDOW + 1 })
			{
				SetWindowSize(HIDDEN_WINDOW_WIDTH, height);
				const std::vector<Color> named = open.press(GameKey::UP);
				const std::vector<Color> blank = open.press(GameKey::DOWN);
				const int rowsEnd =
					static_cast<int>(
						open.arrow_place(ScrollDirection::DOWN).y) +
					UI_TEXT_ROW_PITCH;
				const int keysTop = InventoryActions::hint_caps(
					open.hidden.renderer,
					open.screen)
										.front()
										.topLeft.y;

				std::vector<Color> line = difference_of(named, blank);
				std::ranges::fill(
					line | std::views::take(rowsEnd * HIDDEN_WINDOW_WIDTH),
					BLACK);
				std::ranges::fill(
					line | std::views::drop(keysTop * HIDDEN_WINDOW_WIDTH),
					BLACK);
				const PaintedBox text = painted_box(line);
				exit_unless(text.right > 0, "the chosen item is not named");
				EXPECT_GE(text.left, UI_PANEL_SIDE_BORDER);
				EXPECT_GE(text.top - rowsEnd, CLEAR_GAP) << height;
				EXPECT_GE(keysTop - 1 - text.bottom, CLEAR_GAP) << height;
				// An odd space has one pixel over.
				EXPECT_NEAR(text.top - rowsEnd, keysTop - 1 - text.bottom, 1)
					<< height;
			}
			finish_the_child();
		}

		// A click on the item line under the rows chooses no slot and takes
		// nothing off, whatever slot would stand there in a higher window.
		[[noreturn]] void a_click_under_the_rows_does_nothing()
		{
			OpenPack open{ InventoryScreen::EQUIPMENT };
			SetWindowSize(HIDDEN_WINDOW_WIDTH, LOW_WINDOW);
			const std::vector<Color> before = open.press(GameKey::NONE);
			const int rowsShown =
				static_cast<int>(SLOTS) - SLOTS_HIDDEN_IN_THE_LOW_WINDOW;
			const std::vector<Color> after = open.click(
				HIDDEN_WINDOW_WIDTH / 2,
				panel_text_row_y(0, FIRST_ROW + rowsShown) + 1);
			EXPECT_EQ(differing_pixels(before, after), 0);
			EXPECT_EQ(open.mock.menus.size(), 1u);
			finish_the_child();
		}

		// The pointer rests on the first slot while the arrow keys move the
		// cursor away from it.
		[[noreturn]] void a_resting_mouse_leaves_the_cursor_alone()
		{
			OpenPack open{ InventoryScreen::EQUIPMENT };
			SetMousePosition(
				HIDDEN_WINDOW_WIDTH / 2,
				panel_text_row_y(0, FIRST_ROW) + 1);
			// Placing the mouse counts as moving it until the next poll.
			PollInputEvents();
			open.press(GameKey::DOWN);
			const std::vector<Color> picture = open.press(GameKey::DOWN);
			EXPECT_EQ(
				highlighted_row_top(picture),
				panel_text_row_y(0, FIRST_ROW + 2));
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

	TEST(InventoryScrollTest, TheRowsStayWhileTheChosenOneIsShown)
	{
		EXPECT_EQ(first_shown_row(0, ShownRows{ 15, 0, 0 }, 13), 0u);
		EXPECT_EQ(first_shown_row(0, ShownRows{ 15, 12, 12 }, 13), 0u);
		EXPECT_EQ(first_shown_row(2, ShownRows{ 15, 5, 5 }, 13), 2u);
		EXPECT_EQ(first_shown_row(2, ShownRows{ 15, 2, 2 }, 13), 2u);
	}

	TEST(InventoryScrollTest, TheRowsMoveNoFurtherThanTheyMust)
	{
		EXPECT_EQ(first_shown_row(0, ShownRows{ 15, 13, 13 }, 13), 1u);
		EXPECT_EQ(first_shown_row(0, ShownRows{ 15, 14, 14 }, 13), 2u);
		EXPECT_EQ(first_shown_row(4, ShownRows{ 30, 3, 3 }, 13), 3u);
	}

	TEST(InventoryScrollTest, NoLineStaysEmptyWhileThereAreRows)
	{
		// The window grew, or rows went away.
		EXPECT_EQ(first_shown_row(5, ShownRows{ 15, 10, 10 }, 13), 2u);
		EXPECT_EQ(first_shown_row(3, ShownRows{ 5, 4, 4 }, 13), 0u);
		EXPECT_EQ(first_shown_row(3, ShownRows{ 0, 0, 0 }, 13), 0u);
	}

	TEST(InventoryScrollTest, AHeadingIsShownWithTheRowUnderIt)
	{
		EXPECT_EQ(first_shown_row(4, ShownRows{ 30, 3, 2 }, 13), 2u);
		EXPECT_EQ(first_shown_row(1, ShownRows{ 30, 1, 0 }, 13), 0u);
		// With room for one row, the chosen one has it.
		EXPECT_EQ(first_shown_row(4, ShownRows{ 30, 3, 2 }, 1), 3u);
	}

	TEST(InventoryScrollTest, EveryChosenSlotIsWholeInALowWindow)
	{
		expect_child_passes(&every_chosen_slot_is_whole);
	}

	TEST(InventoryScrollTest, ScrollingBackShowsTheFirstRowsAgain)
	{
		expect_child_passes(&scrolling_back_shows_the_first_rows_again);
	}

	TEST(InventoryScrollTest, TheMouseAloneReachesBothEnds)
	{
		expect_child_passes(&the_mouse_alone_reaches_both_ends);
	}

	TEST(InventoryScrollTest, TheMouseAloneGetsPastTheHeadings)
	{
		expect_child_passes(&the_mouse_alone_gets_past_the_headings);
	}

	TEST(InventoryScrollTest, AClickWhereAnArrowWasDoesNothing)
	{
		expect_child_passes(&a_click_where_an_arrow_was_does_nothing);
	}

	TEST(InventoryScrollTest, ARowEndsAtTheBorders)
	{
		expect_child_passes(&a_row_ends_at_the_borders);
	}

	TEST(InventoryScrollTest, TheChosenItemHasALineOfItsOwn)
	{
		expect_child_passes(&the_chosen_item_has_a_line_of_its_own);
	}

	TEST(InventoryScrollTest, AClickUnderTheRowsDoesNothing)
	{
		expect_child_passes(&a_click_under_the_rows_does_nothing);
	}

	TEST(InventoryScrollTest, ARestingMouseLeavesTheCursorAlone)
	{
		expect_child_passes(&a_resting_mouse_leaves_the_cursor_alone);
	}

} // namespace CppRL
