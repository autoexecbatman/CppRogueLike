// file: Menu.cpp
#include <algorithm>
#include <array>
#include <cassert>
#include <functional>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "GameContext.h"
#include "GameStateManager.h"
#include "Gui.h"
#include "InputSystem.h"
#include "KeyHints.h"
#include "ListMenu.h"
#include "Menu.h"
#include "MenuGender.h"
#include "MenuManager.h"
#include "MessageSystem.h"
#include "NotificationMenu.h"
#include "Renderer.h"
#include "RenderingManager.h"

#ifndef __EMSCRIPTEN__
#include "ItemEditor.h"
#include "MenuEntry.h"
#include "MonsterEditor.h"
#include "RoomEditor.h"
#include "SpellEditor.h"
#endif

namespace CppRL
{

	namespace
	{
		// For a notice that leads back to the game and that a held key must not
		// close unread.
		constexpr NoticeKey ENTER_CONTINUES{
			GameKey::ENTER,
			KeyHint{ KeyName::ENTER, "continue" },
		};

		// What an error's notice says about the save.
		constexpr std::string_view SAVE_IS_KEPT{
			"The last save was not touched. What happened since is lost.",
		};
		constexpr std::string_view NO_SAVE{
			"There was no save to go back to.",
		};

		// What a refused save's notice says around the reason.
		constexpr std::string_view RUN_GOES_ON{
			"The game is still running and nothing is lost.",
		};
		constexpr std::string_view HOW_TO_LEAVE{
			"Try again, or choose Quit in the menu to leave without saving.",
		};

		// Splits text into rows no wider than maxWidth pixels, each cut at a
		// space where one fits. A word wider than maxWidth is kept whole on its
		// own row rather than lost.
		//
		// Example, at the width of "The save file was refused and has been
		// deleted." (513 pixels in a test's hidden window):
		//   wrap_to_width(
		//       "[json.exception.out_of_range.403] key 'map_width' not found",
		//       513,
		//       renderer);
		//   // -> { "[json.exception.out_of_range.403] key",
		//   //      "'map_width' not found" }
		std::vector<std::string> wrap_to_width(
			std::string_view text,
			int maxWidth,
			const Renderer& renderer)
		{
			std::vector<std::string> rows;
			while (!text.empty())
			{
				std::string row = renderer.fit_text_to_width(text, maxWidth);
				// Nothing fits when the first word is wider than the row, so
				// that word takes a row alone.
				if (row.empty())
				{
					const size_t wordEnd = text.find(' ');
					row = std::string{ text.substr(
						0,
						wordEnd == std::string_view::npos ? text.size() :
															wordEnd + 1) };
				}
				text.remove_prefix(row.size());
				// The space a row was cut at belongs to neither row.
				while (!text.empty() && text.front() == ' ')
				{
					text.remove_prefix(1);
				}
				rows.push_back(std::move(row));
			}
			return rows;
		}

		// The rows of a notice: its paragraphs in order, an empty row between
		// two of them. They are as wide as the widest sentence given, or as the
		// window has room for.
		//
		// Example, in a window with room for them:
		//   const std::array<std::string_view, 2> paragraphs{
		//       "the bridge is out",
		//       NO_SAVE,
		//   };
		//   notice_rows(paragraphs, SAVE_IS_KEPT, renderer);
		//   // -> { "the bridge is out", "",
		//   //      "There was no save to go back to." }
		std::vector<std::string> notice_rows(
			std::span<const std::string_view> paragraphs,
			std::string_view widest,
			const Renderer& renderer)
		{
			const int textWidth = std::min(
				renderer.measure_text(widest),
				renderer.get_screen_width() - 2 * UI_PANEL_BORDER);
			std::vector<std::string> rows;
			for (const std::string_view paragraph : paragraphs)
			{
				if (!rows.empty())
				{
					rows.push_back("");
				}
				std::ranges::move(
					wrap_to_width(paragraph, textWidth, renderer),
					std::back_inserter(rows));
			}
			return rows;
		}

		// The notice's first line for a Load Game that left no game; a loaded
		// game has no notice.
		//
		// Example:
		//   unloaded_game_headline(LoadOutcomeKind::REFUSED_AND_KEPT);
		//   // -> "The save file was refused and could not be deleted."
		std::string_view unloaded_game_headline(LoadOutcomeKind kind)
		{
			switch (kind)
			{
			case LoadOutcomeKind::LOADED:
			{
				assert(
					false &&
					"unloaded_game_headline: a loaded game has no notice");
				return "";
			}

			case LoadOutcomeKind::NO_SAVE:
			{
				return "There is no save file to load.";
			}

			case LoadOutcomeKind::REFUSED:
			{
				return "The save file was refused and has been deleted.";
			}

			case LoadOutcomeKind::REFUSED_AND_KEPT:
			{
				return "The save file was refused and could not be deleted.";
			}
			}

			std::unreachable();
		}

		// Tells the player why Load Game left no game, then hands them a fresh
		// main menu.
		void report_unloaded_game(const LoadOutcome& outcome, GameContext& ctx)
		{
			assert(
				ctx.renderer &&
				"report_unloaded_game: called without a renderer");

			const bool refused = outcome.kind == LoadOutcomeKind::REFUSED ||
				outcome.kind == LoadOutcomeKind::REFUSED_AND_KEPT;
			const std::string headline{ unloaded_game_headline(outcome.kind) };
			std::vector<std::string> lines{ headline };
			if (refused)
			{
				lines.push_back("");
				std::ranges::move(
					wrap_to_width(
						outcome.reason,
						ctx.renderer->measure_text(headline),
						*ctx.renderer),
					std::back_inserter(lines));
			}
			auto notice = std::make_unique<NotificationMenu>(
				refused ? "SAVE CANNOT BE READ" : "NO SAVE FOUND",
				std::move(lines),
				ANY_KEY_CONTINUES,
				ctx);
			// The stack is replaced, as the death screen does, so no menu of
			// the abandoned load survives.
			const auto return_to_main_menu = [](GameContext& closeCtx)
			{
				closeCtx.menus->clear();
				closeCtx.menus->push_back(make_main_menu(true, closeCtx));
			};
			notice->set_on_close(return_to_main_menu);
			ctx.menus->push_back(std::move(notice));
		}

#ifndef __EMSCRIPTEN__
		// Keeps the menu whose entry was just chosen open beneath the editor
		// that entry opened. An editor is shown ahead of the menus, so leaving
		// it shows this menu again. Called by an entry's command.
		//
		// Example, in the command of "Item Editor":
		//   ctx.itemEditor->enter(ctx);
		//   keep_menu_open(ctx);
		//   // the editor is shown; Esc in it -> the same menu again
		void keep_menu_open(GameContext& ctx)
		{
			assert(
				!ctx.menus->empty() &&
				"keep_menu_open: called without an open menu");

			ctx.menus->back()->menu_set_run_true();
		}
#endif
	} // namespace

	std::unique_ptr<BaseMenu> make_unsaved_game_notice(
		std::string_view reason,
		GameContext& ctx)
	{
		assert(
			ctx.renderer &&
			"make_unsaved_game_notice: called without a renderer");

		const std::array<std::string_view, 3> paragraphs{
			RUN_GOES_ON,
			reason,
			HOW_TO_LEAVE,
		};
		return std::make_unique<NotificationMenu>(
			"GAME NOT SAVED",
			notice_rows(paragraphs, HOW_TO_LEAVE, *ctx.renderer),
			ENTER_CONTINUES,
			ctx);
	}

	std::unique_ptr<BaseMenu> make_play_error_notice(
		std::string_view reason,
		GameContext& ctx)
	{
		assert(
			ctx.renderer &&
			"make_play_error_notice: called without a renderer");

		const std::array<std::string_view, 2> paragraphs{
			reason,
			GameStateManager::save_file_exists() ? SAVE_IS_KEPT : NO_SAVE,
		};
		auto notice = std::make_unique<NotificationMenu>(
			"THE GAME HAS STOPPED",
			notice_rows(paragraphs, SAVE_IS_KEPT, *ctx.renderer),
			ENTER_QUITS,
			ctx);
		const auto end_the_program = [](GameContext& closeCtx)
		{
			closeCtx.gameState->set_run(false);
		};
		notice->set_on_close(end_the_program);
		return notice;
	}

	std::unique_ptr<BaseMenu> make_main_menu(bool startup, GameContext& ctx)
	{
		std::vector<MenuEntry> entries;

		auto newGameCommand = [](GameContext& ctx)
		{
			assert(
				ctx.menuManager &&
				"make_main_menu newGameCommand: called without a menuManager");

			ctx.menuManager->set_game_initialized(false);
			ctx.menus->push_back(make_gender_menu(ctx));
		};
		entries.push_back({ "New Game", 'n', newGameCommand });

		if (GameStateManager::save_file_exists())
		{
			auto loadGameCommand = [](GameContext& ctx)
			{
				assert(
					ctx.stateManager &&
					"make_main_menu loadGameCommand: called without a stateManager");

				const LoadOutcome outcome = ctx.stateManager->load_all(ctx);
				if (outcome.kind != LoadOutcomeKind::LOADED)
				{
					report_unloaded_game(outcome, ctx);
				}
			};
			entries.push_back({ "Load Game", 'l', loadGameCommand });
		}

		auto optionsCommand = [startup](GameContext& ctx)
		{
			ctx.menus->push_back(make_main_menu(startup, ctx));
		};
		entries.push_back({ "Options", 'o', optionsCommand });

#ifndef __EMSCRIPTEN__
		auto roomEditorCommand = [](GameContext& ctx)
		{
			assert(
				ctx.roomEditor &&
				"make_main_menu roomEditorCommand: called without a roomEditor");

			ctx.roomEditor->enter();
			keep_menu_open(ctx);
		};
		entries.push_back({ "Room Editor", 'e', roomEditorCommand });

		auto monsterEditorCommand = [](GameContext& ctx)
		{
			assert(
				ctx.monsterEditor &&
				"make_main_menu monsterEditorCommand: called without a monsterEditor");

			ctx.monsterEditor->enter(ctx);
			keep_menu_open(ctx);
		};
		entries.push_back({ "Monster Editor", 'm', monsterEditorCommand });

		auto spellEditorCommand = [](GameContext& ctx)
		{
			assert(
				ctx.spellEditor &&
				"make_main_menu spellEditorCommand: called without a spellEditor");

			ctx.spellEditor->enter(ctx);
			keep_menu_open(ctx);
		};
		entries.push_back({ "Spell Editor", 'p', spellEditorCommand });

		auto itemEditorCommand = [](GameContext& ctx)
		{
			assert(
				ctx.itemEditor &&
				"make_main_menu itemEditorCommand: called without an itemEditor");

			ctx.itemEditor->enter(ctx);
			keep_menu_open(ctx);
		};
		entries.push_back({ "Item Editor", 'i', itemEditorCommand });
#endif

		auto quitCommand = [](GameContext& ctx)
		{
			ctx.gameState->set_run(false);
			ctx.messageSystem->log("You quit without saving!");
		};
		entries.push_back({ "Quit", 'q', quitCommand });

		// ESC on the startup menu quits the game; in-game it just closes.
		std::function<void(GameContext&)> onEscape{};
		if (startup)
		{
			onEscape = quitCommand;
		}

		// In-game menu renders the world behind it each frame.
		std::function<void(GameContext&)> onFrame{};
		if (!startup)
		{
			onFrame = [](GameContext& ctx)
			{
				assert(
					ctx.menuManager &&
					"make_main_menu onFrame: called without a menuManager");
				assert(
					ctx.renderingManager &&
					"make_main_menu onFrame: called without a renderingManager");
				assert(
					ctx.gui && "make_main_menu onFrame: called without a gui");

				if (ctx.menuManager->is_game_initialized())
				{
					ctx.renderingManager->render(ctx);
					ctx.gui->gui_render(ctx);
				}
			};
		}

		return std::make_unique<ListMenu>(
			"MAIN MENU",
			std::move(entries),
			std::move(onEscape),
			std::move(onFrame),
			ctx);
	}

	// end of file: Menu.cpp

} // namespace CppRL
