// file: RunEndTest.cpp
// How a run ends. A death or a win takes the screen in the tick it happens,
// whatever was open. Closing the window saves a run that is going on, and
// leaves no save of one that is over or was never loaded.
//
// Each test runs a whole Game in a child process with
// tests/mocks/HiddenRenderer.h, because a tick opens a frame, and skips with
// the reason where there is no OpenGL driver.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=RunEndTest.*

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "src/Actor.h"
#include "src/Ai.h"
#include "src/ArmorClass.h"
#include "src/BaseMenu.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/CreatureClass.h"
#include "src/DeathMenu.h"
#include "src/ExperienceReward.h"
#include "src/Game.h"
#include "src/GameContext.h"
#include "src/GameStateManager.h"
#include "src/HealthPool.h"
#include "src/InputSystem.h"
#include "src/Menu.h"
#include "src/NotificationMenu.h"
#include "src/Paths.h"
#include "src/Player.h"
#include "src/PlayerRaceState.h"
#include "src/Renderer.h"
#include "src/SafeFile.h"
#include "src/TileRef.h"
#include "src/Vector2D.h"
#include "tests/mocks/HiddenRenderer.h"
#include "tests/mocks/TestDice.h"

namespace CppRL
{

	namespace
	{
		// A menu that stays open and does nothing, standing for the inventory
		// beneath a scroll.
		class OpenMenu : public BaseMenu
		{
		public:
			void menu([[maybe_unused]] GameContext& ctx) override {}
		};

		// A menu whose one tick kills the player, as a scroll of fireball read
		// at its reader's own tile does from inside the targeting cursor.
		class FatalMenu : public BaseMenu
		{
		public:
			void menu(GameContext& ctx) override
			{
				ctx.player()->set_hp(0);
				ctx.player()->die(ctx);
			}
		};

		// A menu whose one tick wins the run, as the Amulet of Yendor does from
		// the inventory.
		class WinningMenu : public BaseMenu
		{
		public:
			void menu(GameContext& ctx) override
			{
				ctx.gameState->set_run_outcome(RunOutcome::VICTORY);
			}
		};

		// A monster whose turn kills the player outright, standing for any blow
		// that lands.
		class KillingAi : public Ai
		{
		public:
			void update(
				[[maybe_unused]] Creature& owner,
				GameContext& ctx) override
			{
				ctx.player()->set_hp(0);
				ctx.player()->die(ctx);
			}

			[[nodiscard]] AiType get_ai_type() const noexcept override
			{
				return AiType::MONSTER;
			}

			void load([[maybe_unused]] const nlohmann::json& source) override {}

			void save([[maybe_unused]] nlohmann::json& output) const override {}
		};

		// Loads what main does before a game can start, then starts one with a
		// human fighter and plays its first turn, so the next key is an
		// ordinary turn of an ordinary game.
		void start_a_game(Game& game, GameContext& ctx, int& loopNum)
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

			game.playerBlueprint.creatureClass = CreatureClass::FIGHTER;
			game.playerBlueprint.playerRaceState = PlayerRaceState::HUMAN;
			game.stateManager.init_new_game(ctx);
			game.menuManager.set_game_initialized(true);

			ctx.inputSystem->queue_key(GameKey::WAIT, 0);
			game.tick(loopNum);
		}

		// A player with what the end screens read: a health pool, an armour
		// class, experience, and a class the death screen can name.
		void give_the_game_a_player(Game& game)
		{
			game.player = std::make_unique<Player>(Vector2D{ 1, 1 });
			game.player->healthPool = std::make_unique<HealthPool>(10);
			game.player->armorClass = std::make_unique<ArmorClass>(10);
			game.player->experienceReward =
				std::make_unique<ExperienceReward>(0);
			game.player->set_creature_class(CreatureClass::FIGHTER);
		}

		// Gives the game's own renderer the fonts and a menu's art, and loads
		// the tile names a screen draws by, for a test that lets an end screen
		// draw on the next tick.
		void load_the_games_renderer(Game& game)
		{
			game.tileConfig.load(Paths::TILE_CONFIG);
			game.renderer.load_fonts(
				Paths::resolve(Paths::TEXT_FONT).string(),
				Paths::resolve(Paths::TITLE_FONT).string(),
				UI_FONT_SIZE);
			load_menu_art(game.renderer);
		}

		// Closing the window writes the save once, and nothing is left for
		// shutdown to save.
		[[noreturn]] void a_closed_window_saves_the_run()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			start_a_game(game, ctx, loopNum);

			const CloseAnswer answer = game.answer_close_request();

			const std::filesystem::path save = Paths::resolve(Paths::SAVE_FILE);
			const bool isSaved = std::filesystem::exists(save);
			std::filesystem::remove(save);
			game.shutdown();
			const bool isSavedAgain = std::filesystem::exists(save);
			std::filesystem::remove(save);
			exit_unless(
				answer == CloseAnswer::CLOSE,
				"a saved game was not allowed to close");
			exit_unless(isSaved, "closing the window saved nothing");
			exit_unless(!isSavedAgain, "shutdown saved the same run again");
			finish_the_child();
		}

		// A folder where the temporary file goes makes the save impossible. The
		// save on disk stays as it was, the game goes on, a notice is on the
		// stack, and once the way is clear the window closes.
		[[noreturn]] void a_refused_save_keeps_the_game_running()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			load_the_games_renderer(game);
			start_a_game(game, ctx, loopNum);
			const std::filesystem::path save = Paths::resolve(Paths::SAVE_FILE);
			const std::filesystem::path blocked = temporary_beside(save);
			std::filesystem::create_directories(blocked);
			{
				std::ofstream out(save);
				out << "the save before";
			}

			const CloseAnswer refused = game.answer_close_request();
			const bool isNoticeUp = !game.menus.empty() &&
				typeid(*game.menus.back()) == typeid(NotificationMenu);
			std::string kept{};
			{
				std::ifstream in(save);
				std::getline(in, kept);
			}
			std::filesystem::remove(blocked);
			const CloseAnswer retried = game.answer_close_request();
			std::filesystem::remove(save);

			exit_unless(
				refused == CloseAnswer::STAY_OPEN,
				"the window may close although the run was not saved");
			exit_unless(isNoticeUp, "the player was not told");
			exit_unless(
				kept == "the save before",
				"the refused save changed the save on disk");
			exit_unless(
				game.gameState.get_run(),
				"the game stopped running after a refused save");
			exit_unless(
				retried == CloseAnswer::CLOSE,
				"the window may not close after a save that worked");
			finish_the_child();
		}

		// An editor keeps the screen, so the notice has to be put in front of
		// it. Asking twice still leaves one notice, and a key returns to the
		// editor.
		[[noreturn]] void a_refused_save_shows_in_front_of_an_editor()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			load_the_games_renderer(game);
			start_a_game(game, ctx, loopNum);
			const size_t menusBefore = game.menus.size();
			game.itemEditor.enter(ctx);
			const std::filesystem::path blocked =
				temporary_beside(Paths::resolve(Paths::SAVE_FILE));
			std::filesystem::create_directories(blocked);

			const CloseAnswer first = game.answer_close_request();
			const CloseAnswer second = game.answer_close_request();
			std::filesystem::remove(blocked);
			const size_t menusAsked = game.menus.size();
			game.tick(loopNum);
			const WindowState shown = game.gameState.get_window_state();
			ctx.inputSystem->queue_key(GameKey::ENTER, 0);
			game.tick(loopNum);
			game.tick(loopNum);
			const WindowState after = game.gameState.get_window_state();

			exit_unless(
				first == CloseAnswer::STAY_OPEN &&
					second == CloseAnswer::STAY_OPEN,
				"the window may close although the run was not saved");
			exit_unless(
				menusAsked == menusBefore + 1,
				"two refusals did not leave exactly one notice");
			exit_unless(
				shown == WindowState::MENU,
				"the editor hides the notice");
			exit_unless(
				after == WindowState::ITEM_EDITOR,
				"the editor did not come back after the notice");
			finish_the_child();
		}

		// At the main menu before any run there is no player to save.
		[[noreturn]] void a_window_closed_with_no_run_may_close()
		{
			Game game{ TEST_DICE_SEED };
			const CloseAnswer answer = game.answer_close_request();
			game.shutdown();
			exit_unless(
				answer == CloseAnswer::CLOSE,
				"the window may not close with no run to save");
			exit_unless(
				!std::filesystem::exists(Paths::resolve(Paths::SAVE_FILE)),
				"a save was written with no run");
			finish_the_child();
		}

		// Closes the window and ends the program, as main does, and says
		// whether a save is there afterwards.
		[[nodiscard]] bool is_save_there_after_closing(Game& game)
		{
			const CloseAnswer answer = game.answer_close_request();
			exit_unless(
				answer == CloseAnswer::CLOSE,
				"the window may not close");
			game.shutdown();
			return std::filesystem::exists(Paths::resolve(Paths::SAVE_FILE));
		}

		[[noreturn]] void a_window_closed_on_the_death_screen_saves_nothing()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			start_a_game(game, ctx, loopNum);
			game.menus.push_back(std::make_unique<FatalMenu>());
			game.tick(loopNum);

			exit_unless(
				!is_save_there_after_closing(game),
				"the dead hero was saved");
			finish_the_child();
		}

		// A key on the victory screen ends the program.
		[[noreturn]] void a_won_run_is_not_saved()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			load_the_games_renderer(game);
			start_a_game(game, ctx, loopNum);
			game.menus.push_back(std::make_unique<WinningMenu>());
			game.tick(loopNum);

			ctx.inputSystem->queue_key(GameKey::ENTER, 0);
			const bool isStillRunning = game.tick(loopNum);
			game.shutdown();

			exit_unless(
				!isStillRunning,
				"a key on the victory screen did not end the program");
			exit_unless(
				!std::filesystem::exists(Paths::resolve(Paths::SAVE_FILE)),
				"the won run was saved");
			finish_the_child();
		}

		// Saves a game, ends it in the given menu, and looks for that save.
		[[noreturn]] void expect_no_earlier_save_after(
			std::unique_ptr<BaseMenu> ending)
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			start_a_game(game, ctx, loopNum);
			game.stateManager.save_game(ctx);
			exit_unless(
				std::filesystem::exists(Paths::resolve(Paths::SAVE_FILE)),
				"there was no earlier save to look for");

			game.menus.push_back(std::move(ending));
			game.tick(loopNum);

			exit_unless(
				!std::filesystem::exists(Paths::resolve(Paths::SAVE_FILE)),
				"the save from before the end is still there");
			finish_the_child();
		}

		[[noreturn]] void a_death_removes_the_earlier_save()
		{
			expect_no_earlier_save_after(std::make_unique<FatalMenu>());
		}

		[[noreturn]] void a_win_removes_the_earlier_save()
		{
			expect_no_earlier_save_after(std::make_unique<WinningMenu>());
		}

		// The next hero is as much worth saving as the first.
		[[noreturn]] void the_run_after_a_death_is_saved()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			start_a_game(game, ctx, loopNum);
			game.menus.push_back(std::make_unique<FatalMenu>());
			game.tick(loopNum);

			game.playerBlueprint.creatureClass = CreatureClass::FIGHTER;
			game.playerBlueprint.playerRaceState = PlayerRaceState::HUMAN;
			game.stateManager.init_new_game(ctx);

			exit_unless(
				is_save_there_after_closing(game),
				"the run after a death was not saved");
			finish_the_child();
		}

		// Load Game chosen in the middle of a run. The save lacks the key that
		// is read last, so a whole game is in memory when it is refused.
		[[noreturn]] void a_refused_load_leaves_nothing_to_save()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			load_the_games_renderer(game);
			// The menu shows the game behind it, and its panel has bars.
			load_sheet(game.renderer, TileSheet::SHEET_BARS);
			start_a_game(game, ctx, loopNum);
			game.stateManager.save_game(ctx);
			const std::filesystem::path save = Paths::resolve(Paths::SAVE_FILE);
			nlohmann::json saved{};
			{
				std::ifstream in(save);
				in >> saved;
			}
			saved.erase("time");
			{
				std::ofstream out(save);
				out << saved;
			}

			// Load Game is the second entry of the menu.
			game.menus.push_back(make_main_menu(false, ctx));
			ctx.inputSystem->queue_key(GameKey::DOWN, 0);
			game.tick(loopNum);
			ctx.inputSystem->queue_key(GameKey::ENTER, 0);
			game.tick(loopNum);
			exit_unless(
				!std::filesystem::exists(save) && !game.menus.empty() &&
					typeid(*game.menus.back()) == typeid(NotificationMenu),
				"the damaged save was not refused");
			// The notice is drawn, a key closes it, the main menu is drawn.
			game.tick(loopNum);
			ctx.inputSystem->queue_key(GameKey::ENTER, 0);
			game.tick(loopNum);
			game.tick(loopNum);

			exit_unless(
				!is_save_there_after_closing(game),
				"the half-read game was saved");
			finish_the_child();
		}

		[[noreturn]] void a_load_with_no_file_leaves_nothing_to_save()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			start_a_game(game, ctx, loopNum);

			const LoadOutcome outcome = game.stateManager.load_all(ctx);
			exit_unless(
				outcome.kind == LoadOutcomeKind::NO_SAVE,
				"a load with no file did not say so");

			exit_unless(
				!is_save_there_after_closing(game),
				"the empty hero of the failed load was saved");
			finish_the_child();
		}

		// New Game is chosen and left again with Escape, twice: the first
		// closes the hero's first screen, the second the main menu.
		[[noreturn]] void a_run_left_for_new_game_and_resumed_is_saved()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			load_the_games_renderer(game);
			// The menu shows the game behind it, and its panel has bars.
			load_sheet(game.renderer, TileSheet::SHEET_BARS);
			start_a_game(game, ctx, loopNum);
			game.menus.push_back(make_main_menu(false, ctx));
			ctx.inputSystem->queue_key(GameKey::ENTER, 0);
			game.tick(loopNum);
			exit_unless(
				game.menus.size() == 2,
				"New Game did not open the first screen of a hero");
			ctx.inputSystem->queue_key(GameKey::ESCAPE, 0);
			game.tick(loopNum);
			ctx.inputSystem->queue_key(GameKey::ESCAPE, 0);
			game.tick(loopNum);
			exit_unless(game.menus.empty(), "the menus did not close");

			exit_unless(
				is_save_there_after_closing(game),
				"the run gone back to was not saved");
			finish_the_child();
		}

		// The player dies inside a menu with another open beneath it: after the
		// one tick, the death screen is all that is on the stack.
		[[noreturn]] void a_death_under_a_menu_takes_the_screen()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			give_the_game_a_player(game);
			game.menus.push_back(std::make_unique<OpenMenu>());
			game.menus.push_back(std::make_unique<FatalMenu>());

			int loopNum{ 0 };
			game.tick(loopNum);

			exit_unless(
				game.menus.size() == 1,
				"the menus open when the player died are still open");
			exit_unless(
				typeid(*game.menus.back()) == typeid(DeathMenu),
				"the death screen is not what is left on the stack");
			finish_the_child();
		}

		// The run is won inside a menu with another open beneath it: after the
		// one tick, the victory screen is all that is on the stack.
		[[noreturn]] void a_win_under_a_menu_takes_the_screen()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			give_the_game_a_player(game);
			game.menus.push_back(std::make_unique<OpenMenu>());
			game.menus.push_back(std::make_unique<WinningMenu>());

			int loopNum{ 0 };
			game.tick(loopNum);

			exit_unless(
				game.menus.size() == 1,
				"the menus open when the run was won are still open");
			exit_unless(
				typeid(*game.menus.back()) == typeid(NotificationMenu),
				"the victory screen is not what is left on the stack");
			finish_the_child();
		}

		// The death screen itself ticks with the run already lost; the run
		// ended on an earlier tick, so this one leaves the stack alone rather
		// than clearing it again.
		[[noreturn]] void
		the_death_screen_is_not_taken_down_by_its_own_outcome()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			load_the_games_renderer(game);
			give_the_game_a_player(game);
			game.menus.push_back(std::make_unique<OpenMenu>());
			game.menus.push_back(std::make_unique<FatalMenu>());

			int loopNum{ 0 };
			game.tick(loopNum);
			exit_unless(
				game.menus.size() == 1,
				"the first tick did not leave the death screen alone on the stack");
			const BaseMenu* deathScreen = game.menus.back().get();

			game.tick(loopNum);

			exit_unless(
				!game.menus.empty() && game.menus.back().get() == deathScreen,
				"the death screen was replaced by its own outcome");
			finish_the_child();
		}

		// No menu is open; the player waits and a monster's turn in that round
		// kills them. The death screen is on the stack after that one tick,
		// without another key.
		[[noreturn]] void a_death_in_a_monsters_round_takes_the_screen()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			start_a_game(game, ctx, loopNum);
			exit_unless(
				game.menus.empty(),
				"the new game's first turn left a menu open, so this is not a turn with no menu");
			exit_unless(
				!game.player->is_dead(),
				"the player died before the monster was placed");

			auto killer = std::make_unique<Creature>(
				game.player->position + Vector2D{ 1, 0 },
				ActorData{ TileRef{}, "killer", ColorPairId::WHITE_BLACK });
			killer->healthPool = std::make_unique<HealthPool>(10);
			killer->armorClass = std::make_unique<ArmorClass>(10);
			killer->ai = std::make_unique<KillingAi>();
			game.creatures.push_back(std::move(killer));

			ctx.inputSystem->queue_key(GameKey::WAIT, 0);
			game.tick(loopNum);

			exit_unless(
				game.player->is_dead(),
				"the monster's turn did not come in the round the player waited through");
			exit_unless(
				game.menus.size() == 1 &&
					typeid(*game.menus.back()) == typeid(DeathMenu),
				"the death screen is not on the stack after the fatal round");
			finish_the_child();
		}

		// Runs a child body and turns its exit code into a skip or a result.
		void expect_child_passes(void (*childBody)())
		{
			// A lost run deletes the save, as permadeath does, so a test that
			// loses one would delete a real save sitting where the game keeps
			// it. It skips rather than do that.
			if (std::filesystem::exists(Paths::resolve(Paths::SAVE_FILE)))
			{
				GTEST_SKIP()
					<< "a save exists at "
					<< Paths::resolve(Paths::SAVE_FILE).string()
					<< "; a lost run would delete it, so this test refuses to run";
			}

			const int childExitCode = exit_code_in_child(childBody);
			// No save was here before, so what is here now is the child's. One
			// that crashed left it, and every later save test would skip.
			const std::filesystem::path save = Paths::resolve(Paths::SAVE_FILE);
			std::filesystem::remove(save);
			std::filesystem::remove(temporary_beside(save));
			if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
			{
				GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
			}
			EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED)
				<< "the child's check that failed is in its output above";
		}
	} // namespace

	TEST(RunEndTest, AClosedWindowSavesTheRunAndMayClose)
	{
		expect_child_passes(&a_closed_window_saves_the_run);
	}

	TEST(RunEndTest, ARefusedSaveKeepsTheGameRunningAndSaysWhy)
	{
		expect_child_passes(&a_refused_save_keeps_the_game_running);
	}

	TEST(RunEndTest, ARefusedSaveShowsInFrontOfAnEditor)
	{
		expect_child_passes(&a_refused_save_shows_in_front_of_an_editor);
	}

	TEST(RunEndTest, AWindowClosedWithNoRunMayClose)
	{
		expect_child_passes(&a_window_closed_with_no_run_may_close);
	}

	TEST(RunEndTest, AWindowClosedOnTheDeathScreenSavesNothing)
	{
		expect_child_passes(&a_window_closed_on_the_death_screen_saves_nothing);
	}

	TEST(RunEndTest, AWonRunIsNotSaved)
	{
		expect_child_passes(&a_won_run_is_not_saved);
	}

	TEST(RunEndTest, ADeathRemovesTheEarlierSave)
	{
		expect_child_passes(&a_death_removes_the_earlier_save);
	}

	TEST(RunEndTest, AWinRemovesTheEarlierSave)
	{
		expect_child_passes(&a_win_removes_the_earlier_save);
	}

	TEST(RunEndTest, TheRunAfterADeathIsSaved)
	{
		expect_child_passes(&the_run_after_a_death_is_saved);
	}

	TEST(RunEndTest, ARefusedLoadLeavesNothingToSave)
	{
		expect_child_passes(&a_refused_load_leaves_nothing_to_save);
	}

	TEST(RunEndTest, ALoadWithNoFileLeavesNothingToSave)
	{
		expect_child_passes(&a_load_with_no_file_leaves_nothing_to_save);
	}

	TEST(RunEndTest, ARunLeftForNewGameAndResumedIsSaved)
	{
		expect_child_passes(&a_run_left_for_new_game_and_resumed_is_saved);
	}

	TEST(RunEndTest, ADeathUnderAMenuTakesTheScreen)
	{
		expect_child_passes(&a_death_under_a_menu_takes_the_screen);
	}

	TEST(RunEndTest, AWinUnderAMenuTakesTheScreen)
	{
		expect_child_passes(&a_win_under_a_menu_takes_the_screen);
	}

	TEST(RunEndTest, ADeathInAMonstersRoundTakesTheScreen)
	{
		expect_child_passes(&a_death_in_a_monsters_round_takes_the_screen);
	}

	TEST(RunEndTest, TheDeathScreenIsNotTakenDownByItsOwnOutcome)
	{
		expect_child_passes(
			&the_death_screen_is_not_taken_down_by_its_own_outcome);
	}

	// end of file: RunEndTest.cpp

} // namespace CppRL
