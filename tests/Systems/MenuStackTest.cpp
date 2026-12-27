// file: MenuStackTest.cpp
// Which screens are open after one of them closes. The menus are a stack and
// only the top one is shown. A menu that has finished leaves together with the
// one above it, and going back shows the screen before. A finished menu left on
// the stack reads another key, so it can cast a spell a second time, or close
// the last screen of a game that has no hero yet. An editor is shown ahead of
// the stack, and leaving it shows the menu it was opened from.
//
// The first two tests drive MenuManager alone and need no window. The others
// play Game::tick in a child process with tests/mocks/HiddenRenderer.h, and
// skip with the reason where there is no OpenGL driver.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     cd build/bin/Debug
//     ./test_exe.exe --gtest_filter=MenuStackTest.*

#include <gtest/gtest.h>

#include <array>
#include <format>
#include <memory>
#include <string_view>

#include <raylib.h>

#include "src/BaseMenu.h"
#include "src/CreatureClass.h"
#include "src/Game.h"
#include "src/GameContext.h"
#include "src/InputSystem.h"
#include "src/Menu.h"
#include "src/MenuManager.h"
#include "src/MenuSpellCast.h"
#include "src/Paths.h"
#include "src/Player.h"
#include "src/PlayerRaceState.h"
#include "src/Renderer.h"
#include "tests/mocks/HiddenRenderer.h"
#include "tests/mocks/MockGameContext.h"
#include "tests/mocks/TestDice.h"

namespace CppRL
{

	namespace
	{
		// What a CountedMenu does with a frame.
		enum class FrameAction
		{
			STAY_OPEN,
			FINISH,
			GO_BACK,
		};

		// A menu that does the same thing in every frame it is given and counts
		// those frames in a number the test owns, so the count outlives it.
		//
		// Example:
		//   int frames{ 0 };
		//   CountedMenu menu{ FrameAction::FINISH, frames };
		//   menu.menu(ctx);   // frames -> 1, menu.run -> false
		class CountedMenu : public BaseMenu
		{
		private:
			FrameAction action;
			int& frames;

		public:
			CountedMenu(FrameAction frameAction, int& frameCount) :
				action{ frameAction },
				frames{ frameCount }
			{
			}

			void menu([[maybe_unused]] GameContext& ctx) override
			{
				++frames;
				if (action == FrameAction::FINISH)
				{
					menu_set_run_false();
				}
				if (action == FrameAction::GO_BACK)
				{
					back = true;
				}
			}
		};

		// A menu that finished when it opened the one above it, as each screen
		// of character creation does.
		//
		// Example:
		//   int frames{ 0 };
		//   menus.push_back(make_finished_menu(frames));
		//   // menus.back()->run -> false, frames -> 0
		std::unique_ptr<BaseMenu> make_finished_menu(int& frameCount)
		{
			auto finished = std::make_unique<CountedMenu>(
				FrameAction::STAY_OPEN,
				frameCount);
			finished->menu_set_run_false();
			return finished;
		}
	} // namespace

	// Two finished menus lie between an open one and the one that closes. The
	// open one is on top after that frame, and only it is given the next.
	TEST(MenuStackTest, FinishedMenusLeaveWithTheOneAboveThem)
	{
		MockGameContext mock{};
		GameContext ctx = mock.to_game_context();
		int openFrames{ 0 };
		int finishedFrames{ 0 };
		int closingFrames{ 0 };
		mock.menus.push_back(
			std::make_unique<CountedMenu>(FrameAction::STAY_OPEN, openFrames));
		mock.menus.push_back(make_finished_menu(finishedFrames));
		mock.menus.push_back(make_finished_menu(finishedFrames));
		mock.menus.push_back(
			std::make_unique<CountedMenu>(FrameAction::FINISH, closingFrames));

		mock.menuManager.handle_menus(mock.menus, ctx);
		EXPECT_EQ(mock.menus.size(), 1u) << "a finished menu is still open";
		mock.menuManager.handle_menus(mock.menus, ctx);

		EXPECT_EQ(finishedFrames, 0) << "a finished menu was given a frame";
		EXPECT_EQ(openFrames, 1) << "the open menu was not given the next";
	}

	// Going back opens the screen beneath again and leaves the finished ones
	// under it, so the player can go back from there too.
	TEST(MenuStackTest, GoingBackOpensTheScreenBeneathAgain)
	{
		MockGameContext mock{};
		GameContext ctx = mock.to_game_context();
		int titleFrames{ 0 };
		int beforeFrames{ 0 };
		int leavingFrames{ 0 };
		mock.menus.push_back(make_finished_menu(titleFrames));
		mock.menus.push_back(make_finished_menu(beforeFrames));
		const BaseMenu* screenBefore = mock.menus.back().get();
		mock.menus.push_back(
			std::make_unique<CountedMenu>(FrameAction::GO_BACK, leavingFrames));

		mock.menuManager.handle_menus(mock.menus, ctx);

		ASSERT_EQ(mock.menus.size(), 2u);
		EXPECT_EQ(mock.menus.back().get(), screenBefore);
		EXPECT_TRUE(screenBefore->run) << "the screen before is still finished";
	}

	namespace
	{
		// The screens of character creation after the title, in order. Enter on
		// each list takes its first entry and opens the next.
		constexpr std::array<std::string_view, 4> HERO_SCREENS{
			"gender",
			"race",
			"class",
			"ability scores",
		};

		// How many keys the player types after confirming the target: one that
		// would choose from the spell list and one that would confirm again.
		constexpr int KEYS_TYPED_AHEAD = 2;

		// An editor's key in the main menu, and what the window shows while
		// that editor is open.
		struct EditorChoice
		{
			std::string_view name{};
			char key{};
			WindowState screen{};
		};

		constexpr std::array<EditorChoice, 4> EDITOR_CHOICES{
			EditorChoice{ "room", 'e', WindowState::ROOM_EDITOR },
			EditorChoice{ "monster", 'm', WindowState::MONSTER_EDITOR },
			EditorChoice{ "spell", 'p', WindowState::SPELL_EDITOR },
			EditorChoice{ "item", 'i', WindowState::ITEM_EDITOR },
		};

		// Raylib's numbers for a key let go and a key pressed, private to its
		// rcore.c in raylib 5.5.
		constexpr unsigned int AUTOMATION_KEY_UP = 1;
		constexpr unsigned int AUTOMATION_KEY_DOWN = 2;

		// The game with its data loaded, as the program loads it before the
		// title screen, played one key at a time in a hidden window.
		//
		// Example, in a child:
		//   PlayedGame played{};
		//   played.open_the_title_screen();
		//   played.press(GameKey::ENTER, 0);   // -> the gender screen on top
		class PlayedGame
		{
		private:
			HiddenRenderer hidden{};
			int loopNum{ 0 };

		public:
			Game game{ TEST_DICE_SEED };
			GameContext ctx{ game.context() };

			PlayedGame()
			{
				game.tileConfig.load(Paths::TILE_CONFIG);
				game.bodyPlanRegistry.load(Paths::BODY_PLANS);
				game.spellRegistry.load(Paths::SPELLS);
				game.monsterRegistry.load(Paths::MONSTERS);
				game.itemRegistry.load(Paths::ITEMS);
				game.itemRegistry.load_enhanced_rules(Paths::ENHANCED_RULES);
				game.creatureManager.load_newcomer_rules(Paths::ENCOUNTERS);
				game.init_world();
				game.palette.load(Paths::TILE_CONFIG);
				game.prefabLibrary.load(Paths::PREFABS);
				game.renderer.load_fonts(
					Paths::resolve(Paths::TEXT_FONT).string(),
					Paths::resolve(Paths::TITLE_FONT).string(),
					UI_FONT_SIZE);
				load_menu_art(game.renderer);
			}

			// The title screen alone on the stack, as the program starts.
			void open_the_title_screen()
			{
				game.menus.clear();
				game.menus.push_back(make_main_menu(true, ctx));
			}

			// From the title screen to the name screen of a human fighter. Any
			// die on Strength is enough for a fighter to be accepted.
			void open_the_name_screen()
			{
				open_the_title_screen();
				for (size_t opened = 0; opened < HERO_SCREENS.size(); ++opened)
				{
					press(GameKey::ENTER, 0);
				}
				press(GameKey::NONE, '1');
				press(GameKey::ENTER, 0);
			}

			// One frame of the game, which reads this key.
			void press(GameKey key, int character)
			{
				ctx.inputSystem->queue_key(key, character);
				game.tick(loopNum);
			}

			// The art of the map and the editors, for a test that shows them.
			void load_every_sheet()
			{
				game.load_item_tiles();
				game.renderer.load_art(
					Paths::resolve(Paths::ASSETS_DIR).string());
			}

			// One frame of the game, which reads the keyboard.
			void wait_a_frame() { game.tick(loopNum); }
		};

		// Lets a key of the keyboard go or presses it. An editor reads the
		// keyboard itself and knows nothing of keys queued for the menus.
		void move_key(unsigned int movement, int raylibKey)
		{
			PlayAutomationEvent(
				AutomationEvent{
					.frame = 0,
					.type = movement,
					.params = { raylibKey, 0, 0, 0 },
				});
		}

		// Opens an editor from the menu on top and leaves it with Escape,
		// which is held for one frame more. The menu it leads to is shown and
		// has read that frame.
		void open_and_leave(PlayedGame& played, const EditorChoice& editor)
		{
			played.press(GameKey::NONE, editor.key);
			played.wait_a_frame();
			exit_unless(
				played.game.gameState.get_window_state() == editor.screen,
				std::format("the {} editor did not open", editor.name));

			move_key(AUTOMATION_KEY_DOWN, KEY_ESCAPE);
			played.wait_a_frame();
			played.wait_a_frame();
			move_key(AUTOMATION_KEY_UP, KEY_ESCAPE);
			exit_unless(
				played.game.gameState.get_window_state() == WindowState::MENU &&
					played.game.menus.size() == 1,
				std::format(
					"leaving the {} editor did not show one menu",
					editor.name));
		}

		// An editor opened during a run leads back to the in-game menu, where
		// Escape closes the menu and the run goes on.
		[[noreturn]] void an_editor_left_during_a_run_leads_back_to_it()
		{
			PlayedGame played{};
			played.load_every_sheet();
			played.open_the_name_screen();
			played.press(GameKey::ENTER, 0);
			exit_unless(
				played.game.has_run_to_save(),
				"the keys did not start a run");

			for (const EditorChoice& editor : EDITOR_CHOICES)
			{
				played.game.menus.push_back(make_main_menu(false, played.ctx));
				open_and_leave(played, editor);

				played.press(GameKey::ESCAPE, 0);
				exit_unless(
					played.game.gameState.get_run() &&
						played.game.has_run_to_save(),
					std::format(
						"Escape after the {} editor gave the run up",
						editor.name));
				exit_unless(
					played.game.menus.empty(),
					std::format(
						"Escape after the {} editor did not go back to play",
						editor.name));
			}
			finish_the_child();
		}

		// Before any run an editor leads back to the title screen, where
		// Escape ends the program.
		[[noreturn]] void an_editor_left_before_a_run_leads_to_the_title()
		{
			PlayedGame played{};
			played.load_every_sheet();
			for (const EditorChoice& editor : EDITOR_CHOICES)
			{
				played.game.gameState.set_run(true);
				played.open_the_title_screen();
				open_and_leave(played, editor);

				played.press(GameKey::ESCAPE, 0);
				exit_unless(
					!played.game.gameState.get_run(),
					std::format(
						"Escape after the {} editor did not end the program",
						editor.name));
			}
			finish_the_child();
		}

		// Escape on each screen of character creation shows the screen before
		// it, and that one is still open a frame later.
		[[noreturn]] void escape_shows_the_screen_before()
		{
			PlayedGame played{};
			for (size_t screen = 0; screen < HERO_SCREENS.size(); ++screen)
			{
				played.open_the_title_screen();
				const BaseMenu* screenBefore{ nullptr };
				for (size_t opened = 0; opened <= screen; ++opened)
				{
					screenBefore = played.game.menus.back().get();
					played.press(GameKey::ENTER, 0);
				}
				exit_unless(
					played.game.menus.size() == screen + 2,
					"Enter did not open one screen after another");

				played.press(GameKey::ESCAPE, 0);
				played.press(GameKey::NONE, 0);

				const BaseMenu* shown = played.game.menus.empty() ?
					nullptr :
					played.game.menus.back().get();
				EXPECT_EQ(shown, screenBefore)
					<< "Escape on the " << HERO_SCREENS.at(screen)
					<< " screen did not show the one before it";
			}
			finish_the_child();
		}

		// Escape on the name screen shows the ability scores again and makes no
		// hero. The dice are still placed, so Enter twice makes the hero after
		// all.
		[[noreturn]] void escape_on_the_name_screen_shows_the_scores_again()
		{
			PlayedGame played{};
			played.open_the_name_screen();
			const size_t nameScreen = played.game.menus.size() - 1;
			const BaseMenu* scores = played.game.menus.at(nameScreen - 1).get();

			played.press(GameKey::ESCAPE, 0);
			played.press(GameKey::NONE, 0);
			exit_unless(
				played.game.player == nullptr,
				"Escape on the name screen made the hero");
			exit_unless(
				!played.game.menus.empty() &&
					played.game.menus.back().get() == scores,
				"Escape on the name screen did not show the scores");

			played.press(GameKey::ENTER, 0);
			played.press(GameKey::ENTER, 0);
			exit_unless(
				played.game.player != nullptr,
				"the dice placed before going back were lost");
			finish_the_child();
		}

		// Naming the hero ends character creation: in that frame there is a
		// hero and no screen is left open.
		[[noreturn]] void naming_the_hero_closes_every_screen()
		{
			PlayedGame played{};
			played.open_the_name_screen();
			played.press(GameKey::ENTER, 0);

			exit_unless(
				played.game.player != nullptr,
				"the keys did not lead to a named hero");
			exit_unless(
				played.game.menus.empty(),
				"a screen that made the hero is still open");
			finish_the_child();
		}

		// A wizard with two copies of web casts one, and the player goes on
		// typing Enter: the other copy is still memorized.
		[[noreturn]] void keys_after_a_cast_cast_nothing()
		{
			PlayedGame played{};
			played.game.playerBlueprint.creatureClass = CreatureClass::WIZARD;
			played.game.playerBlueprint.playerRaceState =
				PlayerRaceState::HUMAN;
			played.game.stateManager.init_new_game(played.ctx);
			Player& wizard = *played.game.player;
			wizard.spellcasting.memorizedSpells = { "web", "web" };
			played.game.menus.push_back(
				std::make_unique<MenuSpellCast>(wizard, played.ctx));

			played.press(GameKey::NONE, 'a');
			played.press(GameKey::ENTER, 0);
			exit_unless(
				wizard.spellcasting.memorizedSpells.size() == 1,
				"confirming the target did not cast one copy");
			// With no menu open a key belongs to play.
			for (
				int typed = 0;
				typed < KEYS_TYPED_AHEAD && !played.game.menus.empty();
				++typed)
			{
				played.press(GameKey::ENTER, 0);
			}

			exit_unless(
				wizard.spellcasting.memorizedSpells.size() == 1,
				"the keys after the cast cast the spell again");
			finish_the_child();
		}

		// Runs a child body and turns its exit code into a skip or a result.
		void expect_child_passes(void (*childBody)())
		{
			const int childExitCode = exit_code_in_child(childBody);
			if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
			{
				GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
			}
			EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED)
				<< "the child's check that failed is in its output above";
		}
	} // namespace

	TEST(MenuStackTest, EscapeShowsTheScreenBefore)
	{
		expect_child_passes(&escape_shows_the_screen_before);
	}

	TEST(MenuStackTest, EscapeOnTheNameScreenShowsTheScoresAgain)
	{
		expect_child_passes(&escape_on_the_name_screen_shows_the_scores_again);
	}

	TEST(MenuStackTest, NamingTheHeroClosesEveryScreen)
	{
		expect_child_passes(&naming_the_hero_closes_every_screen);
	}

	TEST(MenuStackTest, KeysAfterACastCastNothing)
	{
		expect_child_passes(&keys_after_a_cast_cast_nothing);
	}

	TEST(MenuStackTest, AnEditorLeftDuringARunLeadsBackToIt)
	{
		expect_child_passes(&an_editor_left_during_a_run_leads_back_to_it);
	}

	TEST(MenuStackTest, AnEditorLeftBeforeARunLeadsToTheTitle)
	{
		expect_child_passes(&an_editor_left_before_a_run_leads_to_the_title);
	}

	// end of file: MenuStackTest.cpp

} // namespace CppRL
