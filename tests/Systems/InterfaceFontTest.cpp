// file: InterfaceFontTest.cpp
// The two faces the interface is written in: how tall their letters stand, that
// their digits keep one line, that a row of text clears the next, and that a
// title comes out in the title face.
//
// The first tests read the font files on the processor, as raylib does before
// it makes a texture, so they need no window. The others draw or lay out in a
// hidden window.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=InterfaceFontTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <span>
#include <string>
#include <string_view>

#include <raylib.h>

#include "src/BaseMenu.h"
#include "src/Colors.h"
#include "src/ContextMenu.h"
#include "src/GameContext.h"
#include "src/ListMenu.h"
#include "src/MenuEntry.h"
#include "src/NotificationMenu.h"
#include "src/Paths.h"
#include "src/Renderer.h"
#include "src/Vector2D.h"
#include "tests/mocks/HiddenRenderer.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		// The printable ASCII characters, space to tilde, which raylib loads
		// when it is given no list of its own.
		constexpr int FIRST_CHARACTER{ ' ' };
		constexpr int CHARACTER_COUNT{ 95 };

		// How far the ink of a round letter may pass the line its flat
		// neighbours stand on.
		constexpr int ROUND_LETTER_OVERSHOOT{ 1 };

		// How far drawn ink may differ from the width the text is laid out in.
		// The first and last letter have empty sides. Each letter's width is
		// cut to whole pixels, so the last one's ink can end a pixel past it.
		constexpr int LETTER_SIDE_BEARING{ 6 };

		// In lower case, where the two faces differ most in width.
		constexpr std::string_view SAMPLE_TITLE{
			"The title is the widest line"
		};

		// The rows a letter stands in, counted down from the top of its line.
		struct InkRows
		{
			int first{ 0 };
			int last{ -1 };

			[[nodiscard]] int height() const { return last - first + 1; }
		};

		// One font file's letters at the size the interface loads them,
		// released with the object.
		//
		// Example:
		//   const LoadedFace face{ Paths::TEXT_FONT };
		//   face.ink_rows('H').height();   // -> 17, a capital's height
		class LoadedFace
		{
		private:
			GlyphInfo* glyphs{ nullptr };

		public:
			explicit LoadedFace(std::string_view path)
			{
				int byteCount{ 0 };
				unsigned char* bytes = LoadFileData(
					Paths::resolve(path).string().c_str(),
					&byteCount);
				glyphs = LoadFontData(
					bytes,
					byteCount,
					UI_FONT_SIZE,
					nullptr,
					CHARACTER_COUNT,
					FONT_DEFAULT);
				UnloadFileData(bytes);
			}

			~LoadedFace() { UnloadFontData(glyphs, CHARACTER_COUNT); }

			LoadedFace(const LoadedFace&) = delete;
			LoadedFace& operator=(const LoadedFace&) = delete;
			LoadedFace(LoadedFace&&) = delete;
			LoadedFace& operator=(LoadedFace&&) = delete;

			[[nodiscard]] bool is_loaded() const { return glyphs != nullptr; }

			[[nodiscard]] const GlyphInfo& letter(char character) const
			{
				return glyphs[character - FIRST_CHARACTER];
			}

			// The rows with a pixel at least half covered. A letter's picture
			// also keeps every row its outline only grazes.
			[[nodiscard]] InkRows ink_rows(char character) const
			{
				const GlyphInfo& glyph = letter(character);
				InkRows ink{ .first = glyph.image.height, .last = -1 };
				for (int row = 0; row < glyph.image.height; ++row)
				{
					for (int col = 0; col < glyph.image.width; ++col)
					{
						if (GetImageColor(glyph.image, col, row).r >= 128)
						{
							ink.first = std::min(ink.first, row);
							ink.last = std::max(ink.last, row);
						}
					}
				}
				return InkRows{
					.first = glyph.offsetY + ink.first,
					.last = glyph.offsetY + ink.last,
				};
			}

			// Every letter with ink of its own; the space has none.
			[[nodiscard]] std::span<const GlyphInfo> letters() const
			{
				return { glyphs + 1, glyphs + CHARACTER_COUNT };
			}
		};

		// The columns a picture has ink in, counted from the left.
		struct InkColumns
		{
			int first{ 0 };
			int last{ -1 };

			[[nodiscard]] int width() const { return last - first + 1; }
		};

		// The leftmost and rightmost column holding any colour but black.
		InkColumns ink_columns(const Image& picture)
		{
			InkColumns ink{ .first = picture.width, .last = -1 };
			for (int row = 0; row < picture.height; ++row)
			{
				for (int col = 0; col < picture.width; ++col)
				{
					const Color pixel = GetImageColor(picture, col, row);
					if (pixel.r > 0 || pixel.g > 0 || pixel.b > 0)
					{
						ink.first = std::min(ink.first, col);
						ink.last = std::max(ink.last, col);
					}
				}
			}
			return ink;
		}

		// A menu with a panel and a title and nothing else.
		class TitledMenu : public BaseMenu
		{
		public:
			explicit TitledMenu(GameContext& ctx)
			{
				menu_new(12, 4, 2, 1, ctx);
			}

			void menu([[maybe_unused]] GameContext& ctx) override
			{
				menu_draw_title(SAMPLE_TITLE, ColorPairId::YELLOW_BLACK);
			}
		};

		// A menu that says how wide the room between its borders is.
		template <typename Menu>
		class Measured : public Menu
		{
		public:
			using Menu::Menu;

			[[nodiscard]] int inner_width() const
			{
				return (static_cast<int>(this->menuWidth) - 2) *
					this->renderer->get_tile_size();
			}
		};

		// Draws a title through the renderer and checks the ink is as wide as
		// measure_title says, and that measure_text says something else.
		[[noreturn]] void a_title_is_drawn_in_the_title_face()
		{
			HiddenRenderer hidden{};
			const int titleWidth = hidden.renderer.measure_title(SAMPLE_TITLE);
			const int textWidth = hidden.renderer.measure_text(SAMPLE_TITLE);

			const RenderTexture2D canvas =
				LoadRenderTexture(HIDDEN_WINDOW_WIDTH, HIDDEN_WINDOW_HEIGHT);
			BeginTextureMode(canvas);
			ClearBackground(Color{ 0, 0, 0, 255 });
			hidden.renderer.draw_title(
				Vector2D{ 100, 100 },
				SAMPLE_TITLE,
				ColorPairId::YELLOW_BLACK);
			EndTextureMode();

			const Image picture = LoadImageFromTexture(canvas.texture);
			const InkColumns ink = ink_columns(picture);
			UnloadImage(picture);
			UnloadRenderTexture(canvas);

			EXPECT_GT(titleWidth, textWidth + LETTER_SIDE_BEARING)
				<< "the title face measures like the text face";
			EXPECT_NEAR(ink.width(), titleWidth, LETTER_SIDE_BEARING)
				<< "the title was not drawn as wide as it was measured";
			finish_the_child();
		}

		// Draws a menu's title and checks it is in the title face and stands in
		// the middle of the panel.
		[[noreturn]] void a_menu_titles_itself_in_the_title_face()
		{
			HiddenRenderer hidden{};
			MockGameContext mock{};
			GameContext ctx = mock.to_game_context();
			ctx.renderer = &hidden.renderer;
			TitledMenu menu{ ctx };

			const RenderTexture2D canvas =
				LoadRenderTexture(HIDDEN_WINDOW_WIDTH, HIDDEN_WINDOW_HEIGHT);
			BeginTextureMode(canvas);
			ClearBackground(Color{ 0, 0, 0, 255 });
			menu.menu(ctx);
			EndTextureMode();

			const Image picture = LoadImageFromTexture(canvas.texture);
			const InkColumns ink = ink_columns(picture);
			UnloadImage(picture);
			UnloadRenderTexture(canvas);

			const int titleWidth = hidden.renderer.measure_title(SAMPLE_TITLE);
			EXPECT_GE(ink.width(), titleWidth - LETTER_SIDE_BEARING)
				<< "the menu's title is narrower than the title face draws it";

			// The panel starts two tiles in and is twelve wide.
			const int panelMiddle =
				(2 + 12 / 2) * hidden.renderer.get_tile_size();
			EXPECT_NEAR(
				(ink.first + ink.last) / 2,
				panelMiddle,
				LETTER_SIDE_BEARING)
				<< "the menu's title does not stand in the middle of its panel";
			finish_the_child();
		}

		// Builds a notice and a list at every length of the title, and a
		// right-click menu, and checks the title fits between the borders of
		// each. A box grows by whole tiles, so one that is measured wrongly is
		// too narrow at some lengths only.
		[[noreturn]] void a_box_holds_its_own_title()
		{
			HiddenRenderer hidden{};
			MockGameContext mock{};
			GameContext ctx = mock.to_game_context();
			ctx.renderer = &hidden.renderer;
			for (size_t length = 1; length <= SAMPLE_TITLE.size(); ++length)
			{
				const std::string title{ SAMPLE_TITLE.substr(0, length) };
				const int titleWidth = hidden.renderer.measure_title(title);

				const Measured<NotificationMenu> notice{
					title,
					{ "short" },
					ctx,
				};
				EXPECT_GE(notice.inner_width(), titleWidth) << title;

				const Measured<ListMenu> list{
					title,
					{ MenuEntry{
						.label = "short",
						.hotkey = 0,
						.command = [](GameContext&) {},
					} },
					[](GameContext&) {},
					[](GameContext&) {},
					ctx,
				};
				EXPECT_GE(list.inner_width(), titleWidth) << title;
			}

			const Measured<ContextMenu> rightClick{
				{ "Use", "Drop" },
				1,
				1,
				[](int, GameContext&) {},
				ctx,
			};
			EXPECT_GE(
				rightClick.inner_width(),
				hidden.renderer.measure_title("Action"));
			finish_the_child();
		}
	} // namespace

	// Both faces at one height, so a title and the text under it read as one
	// size.
	TEST(InterfaceFontTest, ACapitalStandsSeventeenPixelsTall)
	{
		for (
			const std::string_view path :
			{ Paths::TEXT_FONT, Paths::TITLE_FONT })
		{
			const LoadedFace face{ path };
			ASSERT_TRUE(face.is_loaded()) << path;
			EXPECT_EQ(face.ink_rows('H').height(), 17) << path;
		}
	}

	// Numbers fill this game, and digits of uneven height read as a mistake.
	TEST(InterfaceFontTest, DigitsStandOnOneLineAtOneHeight)
	{
		for (
			const std::string_view path :
			{ Paths::TEXT_FONT, Paths::TITLE_FONT })
		{
			const LoadedFace face{ path };
			ASSERT_TRUE(face.is_loaded()) << path;

			const InkRows one = face.ink_rows('1');
			for (char digit = '0'; digit <= '9'; ++digit)
			{
				const InkRows ink = face.ink_rows(digit);
				EXPECT_NEAR(ink.first, one.first, ROUND_LETTER_OVERSHOOT)
					<< path << ", the top of " << digit;
				EXPECT_NEAR(ink.last, one.last, ROUND_LETTER_OVERSHOOT)
					<< path << ", the foot of " << digit;
			}
		}
	}

	// The tail of a letter in one row stays off the tallest letter of the next.
	TEST(InterfaceFontTest, ARowOfTextClearsTheRowBelowIt)
	{
		for (
			const std::string_view path :
			{ Paths::TEXT_FONT, Paths::TITLE_FONT })
		{
			const LoadedFace face{ path };
			ASSERT_TRUE(face.is_loaded()) << path;

			int highest{ UI_FONT_SIZE };
			int lowest{ 0 };
			for (const GlyphInfo& glyph : face.letters())
			{
				highest = std::min(highest, glyph.offsetY);
				lowest = std::max(lowest, glyph.offsetY + glyph.image.height);
			}
			EXPECT_LE(lowest - highest, UI_TEXT_ROW_PITCH) << path;
		}
	}

	TEST(InterfaceFontTest, ATitleIsDrawnInTheTitleFace)
	{
		const int childExitCode =
			exit_code_in_child(&a_title_is_drawn_in_the_title_face);
		if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
		{
			GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
		}
		EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED);
	}

	TEST(InterfaceFontTest, AMenuTitlesItselfInTheTitleFace)
	{
		const int childExitCode =
			exit_code_in_child(&a_menu_titles_itself_in_the_title_face);
		if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
		{
			GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
		}
		EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED);
	}

	TEST(InterfaceFontTest, ABoxHoldsItsOwnTitle)
	{
		const int childExitCode =
			exit_code_in_child(&a_box_holds_its_own_title);
		if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
		{
			GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
		}
		EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED);
	}

	// end of file: InterfaceFontTest.cpp

} // namespace CppRL
