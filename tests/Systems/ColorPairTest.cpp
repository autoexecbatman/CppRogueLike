// file: ColorPairTest.cpp
// The colour pairs as a closed set: each has its own row in the renderer's
// table, its text can be read on the panel and on a title's plate, and every
// colour the shipped data names is one of them. Ivory is held to the same
// measure on the bars' fills.
//
// The round trip and the editor's cycle are covered by CodecRoundTripTest and
// EnumCycleTest, which every enum with a string form goes through.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=ColorPairTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>
#include <raylib.h>

#include "src/Colors.h"
#include "src/PanelDrawing.h"
#include "src/Paths.h"
#include "src/Renderer.h"
#include "src/TileConfig.h"
#include "src/TileRef.h"

namespace CppRL
{

	namespace
	{
		// The least contrast WCAG 2.1 asks of body text, success criterion
		// 1.4.3.
		constexpr double READABLE_CONTRAST{ 4.5 };

		// One channel of a colour as light rather than as a stored byte.
		double linear_light(std::uint8_t channel)
		{
			const double share = channel / 255.0;
			if (share <= 0.04045)
			{
				return share / 12.92;
			}
			return std::pow((share + 0.055) / 1.055, 2.4);
		}

		// How bright a colour looks, from 0 for black to 1 for white.
		double relative_luminance(Color color)
		{
			return 0.2126 * linear_light(color.r) +
				0.7152 * linear_light(color.g) + 0.0722 * linear_light(color.b);
		}

		// WCAG's contrast ratio between two colours, 1 for the same colour
		// and 21 for black on white.
		//
		// Example:
		//   contrast(Color{ 255, 255, 255, 255 }, Color{ 0, 0, 0, 255 });
		//   // -> 21
		double contrast(Color one, Color other)
		{
			const double oneLight = relative_luminance(one);
			const double otherLight = relative_luminance(other);
			return (std::max(oneLight, otherLight) + 0.05) /
				(std::min(oneLight, otherLight) + 0.05);
		}

		Color text_colour(ColorPairId pair)
		{
			return Renderer::get_color_pair(pair).foreground;
		}
	} // namespace

	// The measure itself, on the two colours whose contrast is given.
	TEST(ColorPairTest, BlackOnWhiteIsTheGreatestContrast)
	{
		EXPECT_NEAR(
			contrast(Color{ 0, 0, 0, 255 }, Color{ 255, 255, 255, 255 }),
			21.0,
			0.001);
	}

	TEST(ColorPairTest, EveryTextColourCanBeReadOnThePanel)
	{
		for (const ColorPairId pair : ALL_COLOR_PAIR)
		{
			EXPECT_GE(
				contrast(text_colour(pair), UI_PANEL_FILL),
				READABLE_CONTRAST)
				<< color_pair_name(pair);
		}
	}

	// A title may be in any of the colours, and its plate is lighter than the
	// panel.
	TEST(ColorPairTest, EveryTextColourCanBeReadOnATitlesPlate)
	{
		for (const ColorPairId pair : ALL_COLOR_PAIR)
		{
			EXPECT_GE(
				contrast(text_colour(pair), TITLE_PLATE_FACE),
				READABLE_CONTRAST)
				<< color_pair_name(pair);
		}
	}

	// Highlighted text is read on its own bar, and the bar has to show on the
	// panel it lies on.
	TEST(ColorPairTest, TheHighlightCanBeReadAndIsSeen)
	{
		const ColorPair highlight =
			Renderer::get_color_pair(ColorPairId::HIGHLIGHT_COLOR);
		EXPECT_GE(
			contrast(highlight.foreground, highlight.background),
			READABLE_CONTRAST);
		EXPECT_GE(contrast(highlight.background, UI_PANEL_FILL), 2.0)
			<< "the bar cannot be told from the panel";
	}

	// The hit points, and the hunger words drawn in ivory. A bar's art darkens
	// its fill row by row, so the brightest row is the hardest to read on.
	TEST(ColorPairTest, IvoryCanBeReadOnEveryBarFill)
	{
		TileConfig tileConfig{};
		tileConfig.load(Paths::TILE_CONFIG);
		const TileRef fill = tileConfig.get("GUI_BAR_FILL");
		Image art =
			LoadImage(Paths::resolve("assets/GUI/Bars.png").string().c_str());
		ASSERT_NE(art.data, nullptr);

		const Color reading = text_colour(ColorPairId::WHITE_BLACK);
		for (
			const Color barFill : { GUI_BAR_GREEN, GUI_BAR_AMBER, GUI_BAR_RED })
		{
			double worst{ 21.0 };
			for (int row = 0; row < GUI_BARS_CELL_SIZE; ++row)
			{
				const Color shade = GetImageColor(
					art,
					fill.col * GUI_BARS_CELL_SIZE,
					fill.row * GUI_BARS_CELL_SIZE + row);
				if (shade.a == 0)
				{
					continue;
				}
				worst = std::min(
					worst,
					contrast(reading, ColorTint(shade, barFill)));
			}
			EXPECT_GE(worst, READABLE_CONTRAST)
				<< "on " << static_cast<int>(barFill.r) << ", "
				<< static_cast<int>(barFill.g) << ", "
				<< static_cast<int>(barFill.b);
		}
		UnloadImage(art);
	}

	// A pair reads its own row of the table: each hue is strongest in the
	// channel its name says.
	TEST(ColorPairTest, ARedTextIsRedAndAGreenOneGreen)
	{
		const Color red = text_colour(ColorPairId::RED_BLACK);
		EXPECT_GT(red.r, std::max(red.g, red.b));

		const Color green = text_colour(ColorPairId::GREEN_BLACK);
		EXPECT_GT(green.g, std::max(green.r, green.b));

		const Color blue = text_colour(ColorPairId::BLUE_BLACK);
		EXPECT_GT(blue.b, std::max(blue.r, blue.g));

		const Color dimGreen = text_colour(ColorPairId::DIM_GREEN_BLACK);
		EXPECT_GT(dimGreen.g, std::max(dimGreen.r, dimGreen.b));
		EXPECT_LT(dimGreen.g, green.g);
	}

	// Every record the game ships names a pair that exists. The loaders throw
	// on one that does not, so this is what says the shipped data is loadable
	// at all - the integers these fields used to hold could name anything.
	TEST(ColorPairTest, EveryColourTheDataShipsNamesAPair)
	{
		for (const std::string_view file : { Paths::ITEMS, Paths::MONSTERS })
		{
			std::ifstream stream(Paths::resolve(file));
			ASSERT_TRUE(stream.is_open()) << file << " did not open";

			nlohmann::json records;
			stream >> records;

			int checked = 0;
			for (const auto& [key, record] : records.items())
			{
				if (!record.contains("color"))
				{
					continue;
				}
				const std::string named = record.at("color").get<std::string>();
				EXPECT_NO_THROW((void)parse_color_pair(named))
					<< key << " carries '" << named << "'";
				++checked;
			}

			EXPECT_GT(checked, 0)
				<< file
				<< " carried no colours at all, so this checked nothing";
		}
	}

	// end of file: ColorPairTest.cpp

} // namespace CppRL
