#include "Game.h"
#include "ContentRegistryIO.h"
#include "GameContext.h"
#include "Menu.h"
#include "Paths.h"
#include "SafeFile.h"
#include "Stairs.h"

#include <exception>
#include <format>
#include <iostream>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace CppRL
{

	// Single source of truth: build context from owned systems
	[[nodiscard]] GameContext Game::context() noexcept
	{
		return GameContext{ // Core game world
			.map = &map,
			.gui = &gui,
			.playerOwner = &player,
			.playerBlueprint = &playerBlueprint,

			// Core systems
			.messageSystem = &messageSystem,
			.dice = &dice,

			// Managers
			.creatureManager = &creatureManager,
			.levelManager = &levelManager,
			.renderingManager = &renderingManager,
			.inputHandler = &inputHandler,
			.stateManager = &stateManager,
			.menuManager = &menuManager,
			.displayManager = &displayManager,
			.gameLoopCoordinator = &gameLoopCoordinator,
			.dataManager = &dataManager,

			// Rendering
			.renderer = &renderer,
			.inputSystem = &inputSystem,

			// Specialized systems
			.targeting = &targeting,
			.hungerSystem = &hungerSystem,
			.buffSystem = &buffSystem,
			.floatingText = &floatingText,
			.animSystem = &animSystem,
			.contentRegistry = &contentRegistry,
			.minimap = &minimap,
			.costOverlay = &costOverlay,
			.pathfinder = &pathfinder,

			.palette = &palette,
			.decorEditor = &decorEditor,
			.prefabLibrary = &prefabLibrary,
#ifndef __EMSCRIPTEN__
			.contentEditor = &contentEditor,
			.roomEditor = &roomEditor,
			.itemEditor = &itemEditor,
			.monsterEditor = &monsterEditor,
			.spellEditor = &spellEditor,
#endif
			.tileConfig = &tileConfig,
			.bodyPlanRegistry = &bodyPlanRegistry,
			.spellRegistry = &spellRegistry,
			.monsterRegistry = &monsterRegistry,
			.itemRegistry = &itemRegistry,

			// Game world data
			.stairs = stairs.get(),
			.traps = &traps,
			.spellTiles = &spellTiles,
			.decorations = &decorations,
			.floorInventory = &floorInventory,
			.creatures = &creatures,
			.rooms = &rooms,

			// UI
			.menus = &menus,

			// Mouse path overlay
			.mousePathOverlay = &mousePathOverlay,

			// Game state
			.gameState = &gameState
		};
	}

	// Game loop - returns false when game should exit
	bool Game::tick(int& loopNum)
	{
		if (!gameState.get_run())
		{
			return false;
		}

		if (!is_front_notice_up())
		{
			frontNotice = nullptr;
		}

#ifndef __EMSCRIPTEN__
		// The notice comes before the editor it interrupted.
		if (frontNotice)
		{
			gameState.set_window_state(WindowState::MENU);
		}
		else if (roomEditor.is_active())
		{
			gameState.set_window_state(WindowState::ROOM_EDITOR);
		}
		else if (itemEditor.is_active())
		{
			gameState.set_window_state(WindowState::ITEM_EDITOR);
		}
		else if (monsterEditor.is_active())
		{
			gameState.set_window_state(WindowState::MONSTER_EDITOR);
		}
		else if (spellEditor.is_active())
		{
			gameState.set_window_state(WindowState::SPELL_EDITOR);
		}
		else
#endif
		{
			gameState.set_window_state(
				menus.empty() ? WindowState::GAME : WindowState::MENU);
		}

		// The tick owns its one frame, so what runs inside only draws, and a
		// key read here is spent when the frame ends even if the menu that read
		// it closes without drawing.
		renderer.begin_frame();
		try
		{
			run_frame(loopNum);
		}
		catch (const std::exception& error)
		{
			stop_play(error.what());
		}
		renderer.end_frame();

		++loopNum;
		return gameState.get_run();
	}

	void Game::run_frame(int& loopNum)
	{
		auto ctx = context();
		const RunOutcome outcomeBefore = gameState.get_run_outcome();
		switch (gameState.get_window_state())
		{

		case WindowState::MENU:
		{
			menuManager.handle_menus(menus, ctx);
			break;
		}

		case WindowState::GAME:
		{
			gameLoopCoordinator.handle_gameloop(ctx, gui, loopNum);
			break;
		}

#ifndef __EMSCRIPTEN__

		case WindowState::ROOM_EDITOR:
		{
			roomEditor.tick(ctx);
			break;
		}

		case WindowState::ITEM_EDITOR:
		{
			itemEditor.tick(ctx);
			break;
		}

		case WindowState::MONSTER_EDITOR:
		{
			monsterEditor.tick(ctx);
			break;
		}

		case WindowState::SPELL_EDITOR:
		{
			spellEditor.tick(ctx);
			break;
		}
#endif
		default:
		{
			throw std::logic_error("windowState is unknown.");
		}
		}

		// A run that ended during this tick, in a menu or in play, takes the
		// screen now: whatever was open goes, and the end screen draws from the
		// next tick.
		if (outcomeBefore == RunOutcome::UNDECIDED &&
			gameState.get_run_outcome() != RunOutcome::UNDECIDED)
		{
			menus.clear();
			gameLoopCoordinator.open_end_of_run_screen(ctx);
		}
	}

	void Game::stop_play(std::string_view reason)
	{
		std::clog << std::format("Play stopped by an error: {}\n", reason);
		std::clog.flush();
		gameState.set_should_save(false);
		renderer.reset_drawing_modes();
		if (is_front_notice_up())
		{
			gameState.set_run(false);
			return;
		}

		GameContext ctx = context();
		menus.clear();
		menus.push_back(make_play_error_notice(reason, ctx));
		frontNotice = menus.back().get();
	}

	void Game::load_item_tiles()
	{
		ContentRegistryIO::load(contentRegistry, Paths::CONTENT_TILES);
	}

	// Set tile refs for tile features constructed before tile_config was
	// loaded. Call after tile_config.load().
	void Game::init_world()
	{
		stairs->actorData.tile = tileConfig.get("TILE_STAIRS");
		animSystem.init(tileConfig, renderer.get_tile_size());
	}

	bool Game::has_run_to_save() const noexcept
	{
		return player && gameState.get_should_save() &&
			gameState.get_run_outcome() == RunOutcome::UNDECIDED;
	}

	CloseAnswer Game::answer_close_request()
	{
		if (!has_run_to_save())
		{
			return CloseAnswer::CLOSE;
		}

		GameContext ctx = context();
		const auto save_run = [this, &ctx]()
		{
			stateManager.save_game(ctx);
		};
		const std::optional<std::string> refusal = save_refusal(save_run);
		if (refusal)
		{
			// A second refusal replaces the first one's notice.
			if (is_front_notice_up())
			{
				menus.pop_back();
			}
			menus.push_back(make_unsaved_game_notice(*refusal, ctx));
			frontNotice = menus.back().get();
			return CloseAnswer::STAY_OPEN;
		}
		// Saved, so shutdown has nothing left to save.
		gameState.set_should_save(false);
		return CloseAnswer::CLOSE;
	}

	bool Game::is_front_notice_up() const noexcept
	{
		return frontNotice && !menus.empty() &&
			menus.back().get() == frontNotice;
	}

	// Save on exit if needed
	void Game::shutdown()
	{
		if (has_run_to_save())
		{
			try
			{
				auto ctx = context();
				stateManager.save_game(ctx);
			}
			catch (const std::exception& error)
			{
				messageSystem.log("Error saving: " + std::string(error.what()));
			}
		}
	}

} // namespace CppRL
