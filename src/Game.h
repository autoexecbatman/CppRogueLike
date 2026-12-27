#pragma once
// file: Game.h
// Header-only game container - owns all systems, provides GameContext
// C++ Core Guidelines: C.9 minimize exposure, Rule of Zero

#include <deque>
#include <memory>
#include <vector>

#include "AnimationSystem.h"
#include "BaseMenu.h"
#include "BodyPlanRegistry.h"
#include "BuffSystem.h"
#include "ContentRegistry.h"
#include "CostOverlay.h"
#include "CreatureManager.h"
#include "DataManager.h"
#include "Decoration.h"
#include "DisplayManager.h"
#include "DungeonRoom.h"
#include "FloatingTextSystem.h"
#include "GameContext.h"
#include "GameLoopCoordinator.h"
#include "GameStateManager.h"
#include "Gui.h"
#include "HungerSystem.h"
#include "InputHandler.h"
#include "InputSystem.h"
#include "InventoryData.h"
#include "ItemRegistry.h"
#include "LevelManager.h"
#include "Map.h"
#include "MenuManager.h"
#include "MessageSystem.h"
#include "Minimap.h"
#include "MonsterRegistry.h"
#include "Palette.h"
#include "Pathfinding.h"
#include "Player.h"
#include "RandomDice.h"
#include "Renderer.h"
#include "RenderingManager.h"
#include "SpellRegistry.h"
#include "SpellTile.h"
#include "Stairs.h"
#include "TargetingSystem.h"
#include "TileConfig.h"
#include "Trap.h"
#include "Vector2D.h"

#include "DecorEditor.h"
#include "PrefabLibrary.h"
#ifndef __EMSCRIPTEN__
#include "ContentEditor.h"
#include "ItemEditor.h"
#include "MonsterEditor.h"
#include "RoomEditor.h"
#include "SpellEditor.h"
#endif

namespace CppRL
{

	// Whether the program may end when the player closes the window.
	enum class CloseAnswer
	{
		CLOSE,
		STAY_OPEN
	};

	struct Game
	{
		// The dice draw from diceSeed: main passes std::random_device, a test
		// TEST_DICE_SEED.
		//
		// Example:
		//   Game game{ std::random_device{}() };
		//   // a different game every run
		//   Game game{ TEST_DICE_SEED };            // the same rolls every run
		explicit Game(unsigned int diceSeed) :
			dice(diceSeed)
		{
		}

		// Game state
		GameState gameState{};

		// Tile configuration (must be loaded before init_world)
		TileConfig tileConfig{};
		BodyPlanRegistry bodyPlanRegistry{};

		// Every spell, monster and item the game knows, loaded before
		// init_world
		SpellRegistry spellRegistry{};
		MonsterRegistry monsterRegistry{};
		ItemRegistry itemRegistry{};

		// Minimap overlay
		Minimap minimap{};

		// Debug view of the monsters' cost map
		DebugUtils::CostOverlay costOverlay{};

		// Rendering (raylib)
		Renderer renderer{};
		InputSystem inputSystem{};

		// Core systems
		RandomDice dice;
		MessageSystem messageSystem{};
		RenderingManager renderingManager{};
		InputHandler inputHandler{};
		GameStateManager stateManager{};
		LevelManager levelManager{};
		CreatureManager creatureManager{};
		MenuManager menuManager{};
		DisplayManager displayManager{};
		GameLoopCoordinator gameLoopCoordinator{};
		DataManager dataManager{};
		TargetingSystem targeting{};
		HungerSystem hungerSystem{};
		BuffSystem buffSystem{};
		FloatingTextSystem floatingText{};
		AnimationSystem animSystem{};
		ContentRegistry contentRegistry{};
		Pathfinding::Pathfinder pathfinder{};
		// Declared before both editors, which hold references to it.
		Palette palette{};
		DecorEditor decorEditor{ palette };
		PrefabLibrary prefabLibrary{};
#ifndef __EMSCRIPTEN__
		ContentEditor contentEditor{};
		RoomEditor roomEditor{ prefabLibrary, palette };
		ItemEditor itemEditor{};
		MonsterEditor monsterEditor{};
		SpellEditor spellEditor{};
#endif

		// Game world
		Map map{ get_map_width(), get_map_height() };
		Gui gui{};
		std::unique_ptr<Stairs> stairs{ std::make_unique<Stairs>(
			Vector2D{ 0, 0 }) };
		std::unique_ptr<Player> player{ nullptr };

		std::vector<DungeonRoom> rooms{};
		std::vector<std::unique_ptr<Creature>> creatures{};
		std::vector<std::unique_ptr<Trap>> traps{};
		std::vector<std::unique_ptr<SpellTile>> spellTiles{};
		std::vector<std::unique_ptr<Decoration>> decorations{};
		FloorInventory floorInventory{};

		// Character creation blueprint - persists across ticks
		PlayerBlueprint playerBlueprint{};

		// Menu system
		std::deque<std::unique_ptr<BaseMenu>> menus{};
		// The unsaved-game notice while it is open, owned by menus. Only
		// compared, never followed; each tick forgets it once it is gone.
		const BaseMenu* unsavedNotice{ nullptr };

		// Mouse path overlay - persistent across frames, owned here
		std::vector<Vector2D> mousePathOverlay{};

		[[nodiscard]] GameContext context() noexcept;
		bool tick(int& loopNum);
		void init_world();
		// Loads the shipped item tiles into contentRegistry. Startup calls it
		// with the other registries, before the main menu, so an editor opened
		// from the menu sees every tile and its save writes them back.
		//
		// Example:
		//     Game game{ TEST_DICE_SEED };
		//     game.load_item_tiles();
		//     game.contentRegistry.all_tiles().size();
		//     // 97, all of tiles.json
		//
		// Throws std::runtime_error when tiles.json cannot be opened.
		void load_item_tiles();
		// Whether there is a run to save: a hero whose run is not over, and
		// that the player did not quit without saving.
		//
		// Example:
		//   game.has_run_to_save();   // in the dungeon -> true
		//   game.has_run_to_save();   // on the death screen -> false
		[[nodiscard]] bool has_run_to_save() const noexcept;
		// Saves the run if there is one to save. Called once the loop ends.
		void shutdown();
		// Answers the player closing the window: saves the run, and says
		// whether the program may close. A refused save puts its reason on
		// screen and keeps the game running. With no run to save it may always
		// close.
		//
		// Example:
		//   game.answer_close_request();   // -> CloseAnswer::CLOSE, saved
		//   game.answer_close_request();
		//   // disk full -> CloseAnswer::STAY_OPEN, the old save is untouched
		[[nodiscard]] CloseAnswer answer_close_request();
		// Whether the unsaved-game notice is the menu on top.
		[[nodiscard]] bool is_unsaved_notice_up() const noexcept;
	};

} // namespace CppRL
