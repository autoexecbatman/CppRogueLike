// file: RunEndTest.cpp
// How a run ends. A death or a win takes the screen in the tick it happens,
// whatever was open. Closing the window saves a run that is going on, and
// leaves no save of one that is over or was never loaded. An error stops the
// run with a message and leaves the last save as it was.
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

#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>
#include <raylib.h>
#include <rlgl.h>

#include "src/Actor.h"
#include "src/Ai.h"
#include "src/ArmorClass.h"
#include "src/BaseMenu.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/CreatureClass.h"
#include "src/DamageSource.h"
#include "src/DeathMenu.h"
#include "src/ExperienceReward.h"
#include "src/Game.h"
#include "src/GameContext.h"
#include "src/GameStateManager.h"
#include "src/HealthPool.h"
#include "src/InputSystem.h"
#include "src/ItemRegistry.h"
#include "src/Menu.h"
#include "src/NotificationMenu.h"
#include "src/Paths.h"
#include "src/Player.h"
#include "src/PlayerRaceState.h"
#include "src/Renderer.h"
#include "src/SafeFile.h"
#include "src/TileConfig.h"
#include "src/TileRef.h"
#include "src/Vector2D.h"
#include "tests/mocks/HiddenRenderer.h"
#include "tests/mocks/TestDice.h"

namespace CppRL
{

	namespace
	{
		// What every error thrown here says.
		const std::string ERROR_WORDS{ "the bridge is out" };

		// The widest row a message has when there is a save, and an error's
		// words that are wider still.
		constexpr std::string_view SAVE_ROW{
			"The last save was not touched. What happened since is lost.",
		};
		// The widest row of the notice a refused save opens.
		constexpr std::string_view LEAVE_ROW{
			"Try again, or choose Quit in the menu to leave without saving.",
		};
		constexpr std::string_view LONG_ERROR{
			"ItemRegistry::load -- item 'health_potion' has the pickableType "
			"'corpse_food', which no item record may name",
		};

		// A small window, narrower than either row in its panel.
		constexpr int SMALL_WINDOW_WIDTH{ 704 };
		constexpr int SMALL_WINDOW_HEIGHT{ 576 };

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
				ctx.player()->die(DealtByNobody::DROWNING, ctx);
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

		// A menu whose one tick throws, as using an item whose record cannot
		// be built does.
		class ThrowingMenu : public BaseMenu
		{
		public:
			void menu([[maybe_unused]] GameContext& ctx) override
			{
				throw std::runtime_error(ERROR_WORDS);
			}
		};

		// A menu whose one tick kills the player and throws after it.
		class FatalThrowingMenu : public FatalMenu
		{
		public:
			void menu(GameContext& ctx) override
			{
				FatalMenu::menu(ctx);
				throw std::runtime_error(ERROR_WORDS);
			}
		};

		// A menu that throws halfway through a drawing: into a picture, cut to
		// one pixel, and mixed with what is under it.
		class HalfDrawnMenu : public BaseMenu
		{
		public:
			void menu([[maybe_unused]] GameContext& ctx) override
			{
				BeginTextureMode(LoadRenderTexture(64, 64));
				BeginScissorMode(0, 0, 1, 1);
				BeginBlendMode(BLEND_MULTIPLIED);
				throw std::runtime_error(ERROR_WORDS);
			}
		};

		// A monster whose turn is the function it was given.
		class ScriptedAi : public Ai
		{
			std::function<void(GameContext&)> turn{};

		public:
			explicit ScriptedAi(std::function<void(GameContext&)> itsTurn) :
				turn{ std::move(itsTurn) }
			{
			}

			void update(
				[[maybe_unused]] Creature& owner,
				GameContext& ctx) override
			{
				turn(ctx);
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

		// Puts a monster beside the player whose turn is the given function.
		void place_a_monster(
			Game& game,
			const std::function<void(GameContext&)>& turn)
		{
			auto monster = std::make_unique<Creature>(
				game.player->position + Vector2D{ 1, 0 },
				ActorData{ TileRef{}, "monster", ColorPairId::WHITE_BLACK });
			monster->healthPool = std::make_unique<HealthPool>(10);
			monster->armorClass = std::make_unique<ArmorClass>(10);
			monster->ai = std::make_unique<ScriptedAi>(turn);
			game.creatures.push_back(std::move(monster));
		}

		// One tick, and whether the program goes on after it. An error that
		// leaves the tick fails the child with the error's words.
		[[nodiscard]] bool tick_that_holds_its_error(Game& game, int& loopNum)
		{
			try
			{
				return game.tick(loopNum);
			}
			catch (const std::exception& error)
			{
				exit_unless(
					false,
					std::format("the error left the tick: {}", error.what()));
				return false;
			}
		}

		// The save file's bytes, empty when there is no save.
		[[nodiscard]] std::string saved_bytes()
		{
			std::ifstream in(
				Paths::resolve(Paths::SAVE_FILE),
				std::ios::binary);
			return std::string{ std::istreambuf_iterator<char>{ in }, {} };
		}

		// Whether a notice is all that is on the stack.
		[[nodiscard]] bool is_a_notice_alone(const Game& game)
		{
			return game.menus.size() == 1 &&
				typeid(*game.menus.back()) == typeid(NotificationMenu);
		}

		// Leaves a file where the game keeps its save.
		void leave_a_save()
		{
			std::ofstream out(Paths::resolve(Paths::SAVE_FILE));
			out << "a save";
		}

		[[nodiscard]] bool is_same_picture(
			const std::vector<Color>& one,
			const std::vector<Color>& other)
		{
			return painted_box(difference_of(one, other)).right < 0;
		}

		// Closing the window writes the save, and the window may close.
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
			exit_unless(
				answer == CloseAnswer::CLOSE,
				"a saved game was not allowed to close");
			exit_unless(isSaved, "closing the window saved nothing");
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
			exit_unless(
				answer == CloseAnswer::CLOSE,
				"the window may not close with no run to save");
			exit_unless(
				!std::filesystem::exists(Paths::resolve(Paths::SAVE_FILE)),
				"a save was written with no run");
			finish_the_child();
		}

		// Closes the window and says whether a save is there afterwards.
		[[nodiscard]] bool is_save_there_after_closing(Game& game)
		{
			const CloseAnswer answer = game.answer_close_request();
			exit_unless(
				answer == CloseAnswer::CLOSE,
				"the window may not close");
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

		// Enter on the victory screen ends the program.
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

			exit_unless(
				!isStillRunning,
				"Enter on the victory screen did not end the program");
			exit_unless(
				!is_save_there_after_closing(game),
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

			const auto kill_the_player = [](GameContext& turnCtx)
			{
				turnCtx.player()->set_hp(0);
				turnCtx.player()->die(DealtByNobody::DROWNING, turnCtx);
			};
			place_a_monster(game, kill_the_player);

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

		// A monster's turn throws in the middle of a round. The program goes
		// on with the message alone, a movement key leaves it open, Enter ends
		// the program, and the last save has the bytes it had.
		[[noreturn]] void an_error_in_play_is_shown_and_saves_nothing()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			load_the_games_renderer(game);
			start_a_game(game, ctx, loopNum);
			game.stateManager.save_game(ctx);
			const std::string saveBefore = saved_bytes();
			exit_unless(
				!saveBefore.empty(),
				"there was no earlier save to keep");
			const auto throw_an_error = [](GameContext&)
			{
				throw std::runtime_error(ERROR_WORDS);
			};
			place_a_monster(game, throw_an_error);

			ctx.inputSystem->queue_key(GameKey::WAIT, 0);
			exit_unless(
				tick_that_holds_its_error(game, loopNum),
				"the program ended before the message could be read");
			exit_unless(
				is_a_notice_alone(game),
				"the message is not what is left on the stack");

			ctx.inputSystem->queue_key(GameKey::RIGHT, 0);
			exit_unless(
				tick_that_holds_its_error(game, loopNum) &&
					is_a_notice_alone(game),
				"a movement key closed the message");

			ctx.inputSystem->queue_key(GameKey::ENTER, 0);
			exit_unless(
				!tick_that_holds_its_error(game, loopNum),
				"Enter did not end the program");
			exit_unless(
				is_save_there_after_closing(game),
				"the last save is gone");
			exit_unless(
				saved_bytes() == saveBefore,
				"the stopped run was written over the last save");
			finish_the_child();
		}

		// The message holds the error's own words, and tells a game with a
		// save from one without.
		[[noreturn]] void the_message_says_the_reason_and_the_save()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			load_the_games_renderer(game);
			const auto picture_of_top = [&game, &ctx]()
			{
				const auto draw_top = [&game, &ctx]()
				{
					game.menus.back()->menu(ctx);
				};
				return picture_of(draw_top);
			};
			const auto picture_for = [&](std::string_view reason)
			{
				game.menus.clear();
				game.menus.push_back(make_play_error_notice(reason, ctx));
				return picture_of_top();
			};

			const std::vector<Color> withoutASave = picture_for(ERROR_WORDS);
			exit_unless(
				is_same_picture(withoutASave, picture_for(ERROR_WORDS)),
				"one message was drawn in two ways, so nothing is compared");
			exit_unless(
				!is_same_picture(withoutASave, picture_for("the bridge is up")),
				"the message does not hold the error's words");

			game.menus.push_back(std::make_unique<ThrowingMenu>());
			(void)tick_that_holds_its_error(game, loopNum);
			exit_unless(
				is_same_picture(withoutASave, picture_of_top()),
				"the tick's message is not about the error it caught");

			leave_a_save();
			exit_unless(
				!is_same_picture(withoutASave, picture_for(ERROR_WORDS)),
				"the message does not say that there is a save");
			finish_the_child();
		}

		// Draws a notice in the window its longest sentence just fits, in one a
		// pixel narrower and in a small one. It stands whole in each, and the
		// first needs no more rows than a wide window does.
		[[noreturn]] void expect_whole_in_a_narrow_window(
			std::string_view longestSentence,
			const std::function<std::unique_ptr<BaseMenu>(GameContext&)>&
				make_notice)
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			load_the_games_renderer(game);
			leave_a_save();
			const auto box_in_a_window = [&](int width, int height)
			{
				SetWindowSize(width, height);
				const std::unique_ptr<BaseMenu> message = make_notice(ctx);
				const auto draw_message = [&message, &ctx]()
				{
					message->menu(ctx);
				};
				return painted_box(picture_of(draw_message));
			};

			const PaintedBox roomy =
				box_in_a_window(HIDDEN_WINDOW_WIDTH, SMALL_WINDOW_HEIGHT);
			const int panelWidth = panel_width_for_text(
				game.renderer.measure_text(longestSentence));
			const PaintedBox justFits =
				box_in_a_window(panelWidth, SMALL_WINDOW_HEIGHT);
			exit_unless(
				justFits.bottom - justFits.top == roomy.bottom - roomy.top,
				"a window the message fits in gives it more rows");
			for (
				const int width :
				{ panelWidth, panelWidth - 1, SMALL_WINDOW_WIDTH })
			{
				const PaintedBox box =
					box_in_a_window(width, SMALL_WINDOW_HEIGHT);
				exit_unless(
					box.right < width && box.bottom < SMALL_WINDOW_HEIGHT,
					std::format(
						"the message runs out of a window {} wide: it ends at "
						"column {}, row {}",
						width,
						box.right,
						box.bottom));
			}
			finish_the_child();
		}

		[[noreturn]] void the_message_stands_whole_in_a_narrow_window()
		{
			const auto make_message = [](GameContext& ctx)
			{
				return make_play_error_notice(LONG_ERROR, ctx);
			};
			expect_whole_in_a_narrow_window(SAVE_ROW, make_message);
		}

		[[noreturn]] void a_refused_saves_notice_stands_whole()
		{
			const auto make_notice = [](GameContext& ctx)
			{
				return make_unsaved_game_notice(LONG_ERROR, ctx);
			};
			expect_whole_in_a_narrow_window(LEAVE_ROW, make_notice);
		}

		// The item editor lists two items and the second is taken from the
		// registry, so drawing its row throws. The first is the selected one,
		// which the editor draws from a copy of its own. The message comes in
		// front of the editor.
		[[noreturn]] void an_error_in_an_editor_is_shown_in_front_of_it()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			load_the_games_renderer(game);
			const std::string first =
				game.itemRegistry.add_custom("First", "potion", ItemParams{});
			const std::string second =
				game.itemRegistry.add_custom("Second", "potion", ItemParams{});
			game.itemEditor.enter(ctx);
			exit_unless(
				game.itemEditor.current_key() == first,
				"the item taken away is the selected one");
			game.itemRegistry.remove_custom(second);

			(void)tick_that_holds_its_error(game, loopNum);
			exit_unless(
				is_a_notice_alone(game),
				"the editor's error left no message");
			(void)tick_that_holds_its_error(game, loopNum);
			exit_unless(
				game.gameState.get_window_state() == WindowState::MENU,
				"the editor hides the message");

			ctx.inputSystem->queue_key(GameKey::ENTER, 0);
			exit_unless(
				!tick_that_holds_its_error(game, loopNum),
				"Enter did not end the program");
			finish_the_child();
		}

		// The error comes from a menu with another open beneath it.
		[[noreturn]] void an_error_under_a_menu_leaves_the_message_alone()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			int loopNum{ 0 };
			load_the_games_renderer(game);
			game.menus.push_back(std::make_unique<OpenMenu>());
			game.menus.push_back(std::make_unique<ThrowingMenu>());

			(void)tick_that_holds_its_error(game, loopNum);

			exit_unless(
				is_a_notice_alone(game),
				"the menus open when the error came are still open");
			finish_the_child();
		}

		// The player dies in the tick that throws. The message stands where
		// the death screen would, and the save from before is kept.
		[[noreturn]] void an_error_in_the_tick_of_a_death_keeps_the_save()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			load_the_games_renderer(game);
			start_a_game(game, ctx, loopNum);
			game.stateManager.save_game(ctx);
			const std::string saveBefore = saved_bytes();
			game.menus.push_back(std::make_unique<FatalThrowingMenu>());

			(void)tick_that_holds_its_error(game, loopNum);
			(void)tick_that_holds_its_error(game, loopNum);

			exit_unless(
				is_a_notice_alone(game),
				"the death screen took the message's place");
			exit_unless(
				saved_bytes() == saveBefore,
				"the save from before the error was changed");
			finish_the_child();
		}

		// The error came while a picture was being drawn into. The screen is
		// drawn on again, and all of it.
		[[noreturn]] void an_error_halfway_through_a_drawing_frees_the_screen()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			int loopNum{ 0 };
			load_the_games_renderer(game);
			game.menus.push_back(std::make_unique<HalfDrawnMenu>());

			(void)tick_that_holds_its_error(game, loopNum);

			exit_unless(
				rlGetActiveFramebuffer() == 0,
				"the next frame would be drawn into the broken picture");
			const auto draw_a_box = []()
			{
				DrawRectangle(10, 20, 5, 5, Color{ 90, 80, 70, 255 });
			};
			exit_unless(
				pixel_at(picture_of(draw_a_box), 12, 22).r == 90,
				"the next frame is cut or mixed as the broken picture was");
			finish_the_child();
		}

		// With no tiles named, the message's own frame cannot be drawn. The
		// program ends, where showing the message again would throw for ever.
		[[noreturn]] void an_error_in_the_message_ends_the_program()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			int loopNum{ 0 };
			load_the_games_renderer(game);
			game.menus.push_back(std::make_unique<ThrowingMenu>());
			exit_unless(
				tick_that_holds_its_error(game, loopNum),
				"the program ended before the message could be read");

			game.tileConfig = TileConfig{};

			exit_unless(
				!tick_that_holds_its_error(game, loopNum),
				"the program goes on with a message it cannot show");
			finish_the_child();
		}

		// The victory screen opens while the key that used the Amulet may still
		// be held. An arrow, a letter and the quit key leave it open, and
		// Enter ends the program.
		[[noreturn]] void the_victory_screen_waits_for_enter()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			load_the_games_renderer(game);
			start_a_game(game, ctx, loopNum);
			game.menus.push_back(std::make_unique<WinningMenu>());
			game.tick(loopNum);
			const auto goes_on_after = [&](GameKey key, int character)
			{
				ctx.inputSystem->queue_key(key, character);
				return game.tick(loopNum);
			};

			exit_unless(
				goes_on_after(GameKey::RIGHT, 0) &&
					goes_on_after(GameKey::A, 'a') &&
					goes_on_after(GameKey::QUIT, '~') &&
					is_a_notice_alone(game),
				"a key other than Enter closed the victory screen");
			exit_unless(
				!goes_on_after(GameKey::ENTER, 0),
				"Enter on the victory screen did not end the program");
			finish_the_child();
		}

		// The quit key saves the run and ends the program in one tick.
		[[noreturn]] void the_quit_key_saves_the_run()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			start_a_game(game, ctx, loopNum);

			ctx.inputSystem->queue_key(GameKey::QUIT, '~');
			const bool isGoingOn = game.tick(loopNum);

			exit_unless(!isGoingOn, "the quit key did not end the program");
			exit_unless(
				std::filesystem::exists(Paths::resolve(Paths::SAVE_FILE)),
				"the program ended without saving the run");
			finish_the_child();
		}

		// A folder where the temporary file goes makes the save impossible. The
		// quit key then opens a notice, which the same key held down and a
		// movement key leave open. Enter goes back to the game, and once the
		// way is clear the quit key ends the program.
		[[noreturn]] void the_quit_key_keeps_a_run_it_cannot_save()
		{
			HiddenRenderer hidden{};
			Game game{ TEST_DICE_SEED };
			GameContext ctx = game.context();
			int loopNum{ 0 };
			load_the_games_renderer(game);
			start_a_game(game, ctx, loopNum);
			const std::filesystem::path blocked =
				temporary_beside(Paths::resolve(Paths::SAVE_FILE));
			std::filesystem::create_directories(blocked);
			const auto goes_on_after = [&](GameKey key, int character)
			{
				ctx.inputSystem->queue_key(key, character);
				return game.tick(loopNum);
			};

			const bool isKept = goes_on_after(GameKey::QUIT, '~');
			const bool isToldWhy = is_a_notice_alone(game);
			const bool isStillTold = goes_on_after(GameKey::QUIT, '~') &&
				goes_on_after(GameKey::RIGHT, 0) && is_a_notice_alone(game);
			const bool isPlayedOn =
				goes_on_after(GameKey::ENTER, 0) && game.menus.empty();
			std::filesystem::remove(blocked);

			exit_unless(isKept, "the program ended and the run was lost");
			exit_unless(isToldWhy, "the player was not told");
			exit_unless(isStillTold, "a held key closed the notice unread");
			exit_unless(isPlayedOn, "Enter did not go back to the game");
			// The first frame after a menu closes reads no key.
			game.tick(loopNum);
			exit_unless(
				!goes_on_after(GameKey::QUIT, '~'),
				"the quit key did not end the program after a save that worked");
			finish_the_child();
		}

		// Quit in the menu gives the run up.
		[[noreturn]] void quit_in_the_menu_saves_nothing()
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

			ctx.inputSystem->queue_key(GameKey::Q, 'q');
			const bool isGoingOn = game.tick(loopNum);

			exit_unless(!isGoingOn, "Quit did not end the program");
			exit_unless(
				!std::filesystem::exists(Paths::resolve(Paths::SAVE_FILE)),
				"a run the player gave up was saved");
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

	TEST(RunEndTest, AnErrorInPlayIsShownAndSavesNothing)
	{
		expect_child_passes(&an_error_in_play_is_shown_and_saves_nothing);
	}

	TEST(RunEndTest, TheMessageSaysTheReasonAndTheSave)
	{
		expect_child_passes(&the_message_says_the_reason_and_the_save);
	}

	TEST(RunEndTest, TheMessageStandsWholeInANarrowWindow)
	{
		expect_child_passes(&the_message_stands_whole_in_a_narrow_window);
	}

	TEST(RunEndTest, ARefusedSavesNoticeStandsWholeInANarrowWindow)
	{
		expect_child_passes(&a_refused_saves_notice_stands_whole);
	}

	TEST(RunEndTest, AnErrorInAnEditorIsShownInFrontOfIt)
	{
		expect_child_passes(&an_error_in_an_editor_is_shown_in_front_of_it);
	}

	TEST(RunEndTest, AnErrorUnderAMenuLeavesTheMessageAlone)
	{
		expect_child_passes(&an_error_under_a_menu_leaves_the_message_alone);
	}

	TEST(RunEndTest, AnErrorInTheTickOfADeathKeepsTheSave)
	{
		expect_child_passes(&an_error_in_the_tick_of_a_death_keeps_the_save);
	}

	TEST(RunEndTest, AnErrorHalfwayThroughADrawingFreesTheScreen)
	{
		expect_child_passes(
			&an_error_halfway_through_a_drawing_frees_the_screen);
	}

	TEST(RunEndTest, AnErrorInTheMessageEndsTheProgram)
	{
		expect_child_passes(&an_error_in_the_message_ends_the_program);
	}

	TEST(RunEndTest, TheVictoryScreenWaitsForEnter)
	{
		expect_child_passes(&the_victory_screen_waits_for_enter);
	}

	TEST(RunEndTest, TheQuitKeySavesTheRun)
	{
		expect_child_passes(&the_quit_key_saves_the_run);
	}

	TEST(RunEndTest, TheQuitKeyKeepsARunItCannotSave)
	{
		expect_child_passes(&the_quit_key_keeps_a_run_it_cannot_save);
	}

	TEST(RunEndTest, QuitInTheMenuSavesNothing)
	{
		expect_child_passes(&quit_in_the_menu_saves_nothing);
	}

	// end of file: RunEndTest.cpp

} // namespace CppRL
