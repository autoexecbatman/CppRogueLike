// file: ItemRowTest.cpp
//
// What a list says about an item, and where it says it. The name, the stats,
// the worth and the weight stand in columns; the numbers end at one line, no
// column runs into the next, and a name too long for its own ends in three
// dots.
//
// The tests of where a column stands measure text and draw, so they run in a
// child with a hidden window (tests/mocks/HiddenRenderer.h) and skip where no
// OpenGL driver exists, as on the CI runner.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=ItemRowTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <vector>

#include <raylib.h>

#include "src/Actor.h"
#include "src/Colors.h"
#include "src/GameContext.h"
#include "src/Item.h"
#include "src/ItemCreator.h"
#include "src/ItemEnhancements.h"
#include "src/ItemRow.h"
#include "src/Renderer.h"
#include "src/TileRef.h"
#include "src/Vector2D.h"
#include "tests/mocks/HiddenRenderer.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		// Where the list under test stands. The numbers differ, so a swap of
		// them shows.
		constexpr int LIST_LEFT{ 90 };
		constexpr int LIST_RIGHT{ 1010 };
		constexpr int TEXT_Y{ 100 };

		// The least that keeps two columns apart.
		constexpr int CLEAR_GAP{ 12 };

		// The widest texts are in the first two rows, so a column as wide as
		// the last row's shows.
		const std::array ROWS{
			ItemRow{ "club", "[1d6 dmg]", "1 gp", "120 lb" },
			ItemRow{ "two-handed sword", "[2d6+2 dmg]", "50000 gp", "15 lb" },
			ItemRow{ "a ring", "", "", "0 lb" },
		};

		std::unique_ptr<Item> a_thing(int value, int weight)
		{
			auto item = std::make_unique<Item>(
				Vector2D{ 0, 0 },
				ActorData{ TileRef{}, "thing", ColorPairId::WHITE_BLACK });
			item->set_value(value);
			item->enhancement.weight = weight;
			return item;
		}

		std::unique_ptr<Item> an_item(const char* itemKey, GameContext& ctx)
		{
			auto item = ItemCreator::create(itemKey, Vector2D{ 0, 0 }, ctx);
			item->identify_all();
			return item;
		}

		int widest(
			const Renderer& renderer,
			const std::array<std::string, 3>& texts)
		{
			int width{ 0 };
			for (const std::string& text : texts)
			{
				width = std::max(width, renderer.measure_text(text));
			}
			return width;
		}

		[[noreturn]] void columns_are_as_wide_as_their_texts()
		{
			HiddenRenderer hidden{};
			const Renderer& renderer = hidden.renderer;
			const ItemColumns columns =
				item_columns(renderer, ROWS, LIST_LEFT, LIST_RIGHT);
			const int stats =
				widest(renderer, { "[1d6 dmg]", "[2d6+2 dmg]", "" });
			const int worth = widest(renderer, { "1 gp", "50000 gp", "" });
			const int weight = widest(renderer, { "120 lb", "15 lb", "0 lb" });

			EXPECT_EQ(columns.nameLeft, LIST_LEFT);
			EXPECT_EQ(columns.weightRight, LIST_RIGHT);
			const int gap = columns.weightRight - weight - columns.worthRight;
			EXPECT_GE(gap, CLEAR_GAP) << "worth and weight run together";
			EXPECT_EQ(
				columns.worthRight - worth - gap - stats,
				columns.statsLeft);
			EXPECT_EQ(
				columns.nameLeft + columns.nameWidth + gap,
				columns.statsLeft)
				<< "the name has not all that is left";
			finish_the_child();
		}

		// The box one row's text fills, drawn on black.
		PaintedBox box_of_row(
			const Renderer& renderer,
			const ItemRow& row,
			const ItemColumns& columns)
		{
			const auto draw_row = [&]()
			{
				draw_item_row(
					renderer,
					row,
					columns,
					TEXT_Y,
					ColorPairId::WHITE_BLACK);
			};
			return painted_box(picture_of(draw_row));
		}

		// Draws one text of a row at a time, so each box is that text's.
		[[noreturn]] void each_text_stands_in_its_column()
		{
			HiddenRenderer hidden{};
			const Renderer& renderer = hidden.renderer;
			const ItemColumns columns =
				item_columns(renderer, ROWS, LIST_LEFT, LIST_RIGHT);
			for (const ItemRow& row : ROWS)
			{
				const PaintedBox name =
					box_of_row(renderer, ItemRow{ .name = row.name }, columns);
				EXPECT_GE(name.left, columns.nameLeft) << row.name;
				EXPECT_LT(name.left, columns.nameLeft + CLEAR_GAP) << row.name;
				EXPECT_GE(name.top, TEXT_Y) << row.name;
				EXPECT_LT(name.bottom, TEXT_Y + UI_FONT_SIZE) << row.name;

				const PaintedBox weight = box_of_row(
					renderer,
					ItemRow{ .weight = row.weight },
					columns);
				EXPECT_LT(weight.right, columns.weightRight) << row.weight;
				EXPECT_GE(weight.right, columns.weightRight - CLEAR_GAP)
					<< row.weight << " does not end at the line";
			}
			const PaintedBox stats =
				box_of_row(renderer, ItemRow{ .stats = "[1d6 dmg]" }, columns);
			EXPECT_GE(stats.left, columns.statsLeft);
			EXPECT_LT(stats.left, columns.statsLeft + CLEAR_GAP);
			for (const char* worth : { "1 gp", "50000 gp" })
			{
				const PaintedBox box =
					box_of_row(renderer, ItemRow{ .worth = worth }, columns);
				EXPECT_LT(box.right, columns.worthRight) << worth;
				EXPECT_GE(box.right, columns.worthRight - CLEAR_GAP) << worth;
			}
			finish_the_child();
		}

		// A name exactly as wide as its column is drawn whole. In a column
		// one pixel narrower it is cut, and three dots end it.
		[[noreturn]] void a_name_too_long_ends_in_dots()
		{
			HiddenRenderer hidden{};
			const Renderer& renderer = hidden.renderer;
			const std::string longName{
				"Masterwork two-handed sword of Lightning Resistance"
			};
			const std::array rows{
				ItemRow{ longName, "[2d6 dmg]", "50 gp", "15 lb" },
			};
			const ItemRow nameAlone{ .name = longName };
			ItemColumns columns =
				item_columns(renderer, rows, LIST_LEFT, LIST_RIGHT);
			const auto draw_whole = [&]()
			{
				renderer.draw_text(
					Vector2D{ LIST_LEFT, TEXT_Y },
					longName,
					ColorPairId::WHITE_BLACK);
			};
			const PaintedBox whole = painted_box(picture_of(draw_whole));

			const int wholeWidth = renderer.measure_text(longName);
			columns.nameWidth = wholeWidth;
			EXPECT_EQ(
				box_of_row(renderer, nameAlone, columns).right,
				whole.right);

			// The last column holds some of the words, the space after them and
			// no dots.
			const std::array columnWidths{
				wholeWidth - 1,
				wholeWidth - 40,
				wholeWidth - 200,
				renderer.measure_text("Masterwork two-handed sword of "),
			};
			for (int columnWidth : columnWidths)
			{
				columns.nameWidth = columnWidth;
				const auto draw_cut = [&]()
				{
					draw_item_row(
						renderer,
						nameAlone,
						columns,
						TEXT_Y,
						ColorPairId::WHITE_BLACK);
				};
				const std::vector<Color> picture = picture_of(draw_cut);
				const PaintedBox box = painted_box(picture);
				EXPECT_LT(box.right, columns.nameLeft + columns.nameWidth)
					<< "the name runs into the stats";
				EXPECT_GT(box.right, columns.nameLeft + columns.nameWidth / 2)
					<< "more of the name was cut than had to be";

				// Three dots: nothing but the letters' lowest pixels are
				// painted over the last ones.
				const int dots = renderer.measure_text("...");
				int highest{ HIDDEN_WINDOW_HEIGHT };
				for (int col = box.right - dots / 2; col <= box.right; ++col)
				{
					for (int row = box.bottom; row >= box.top; --row)
					{
						if (pixel_at(picture, col, row).r != 0)
						{
							highest = std::min(highest, row);
						}
					}
				}
				EXPECT_GT(highest, TEXT_Y + UI_FONT_SIZE / 2)
					<< "the cut name does not end in dots";
			}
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

	TEST(ItemRowTest, ARowHasTheFourTexts)
	{
		MockGameContext mock{};
		GameContext ctx = mock.to_game_context();

		const ItemRow armor = item_row(*an_item("plate_mail", ctx));
		EXPECT_EQ(armor.name, "plate mail");
		EXPECT_EQ(armor.stats, "[AC -7]");
		EXPECT_EQ(armor.worth, "400 gp");
		EXPECT_EQ(armor.weight, "50 lb");

		const ItemRow weapon = item_row(*an_item("dagger", ctx));
		EXPECT_EQ(weapon.name, "dagger");
		EXPECT_EQ(weapon.stats, "[1d4 dmg]");

		const ItemRow bow = item_row(*an_item("long_bow", ctx));
		EXPECT_EQ(bow.stats, "[1d6 rng]");

		const ItemRow shield = item_row(*an_item("medium_shield", ctx));
		EXPECT_EQ(shield.stats, "[AC -1]");
	}

	TEST(ItemRowTest, AWeightIsAlwaysGivenAndAWorthWhenThereIsOne)
	{
		// The load at the top of the screen is a total, so a row without a
		// weight could not be checked against it.
		const ItemRow corpse = item_row(*a_thing(0, 8));
		EXPECT_EQ(corpse.worth, "");
		EXPECT_EQ(corpse.weight, "8 lb");

		const ItemRow gem = item_row(*a_thing(2, 0));
		EXPECT_EQ(gem.worth, "2 gp");
		EXPECT_EQ(gem.weight, "0 lb");
		EXPECT_EQ(gem.stats, "");
	}

	TEST(ItemRowTest, TheSummaryNamesEveryBonus)
	{
		MockGameContext mock{};
		GameContext ctx = mock.to_game_context();

		EXPECT_EQ(item_summary(*an_item("club", ctx)), "club");
		EXPECT_EQ(
			item_summary(*an_item("gauntlets_of_dexterity", ctx)),
			"gauntlets of dexterity  DEX +2");

		auto keen = an_item("dagger", ctx);
		keen->enhancement.prefix = PrefixType::KEEN;
		keen->enhancement.toHitBonus = 1;
		keen->enhancement.damageBonus = 2;
		EXPECT_EQ(item_summary(*keen), "Keen dagger  Hit +1 Dmg +2");
	}

	TEST(ItemRowTest, ColumnsAreAsWideAsTheirTexts)
	{
		expect_child_passes(&columns_are_as_wide_as_their_texts);
	}

	TEST(ItemRowTest, EachTextStandsInItsColumn)
	{
		expect_child_passes(&each_text_stands_in_its_column);
	}

	TEST(ItemRowTest, ANameTooLongEndsInDots)
	{
		expect_child_passes(&a_name_too_long_ends_in_dots);
	}

} // namespace CppRL
