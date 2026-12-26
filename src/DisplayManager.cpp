// file: DisplayManager.cpp

#include <cassert>
#include <memory>

#include "BalanceViewer.h"
#include "CharacterSheetUI.h"
#include "ControlsMenu.h"
#include "DisplayManager.h"
#include "GameContext.h"
#include "LevelManager.h"
#include "LevelUpSystem.h"
#include "LevelUpUI.h"
#include "MenuThiefSkills.h"
#include "Player.h"

namespace CppRL
{

	void DisplayManager::display_help(GameContext& ctx) const
	{
		assert(ctx.menus && "display_help: called without a menu stack");
		ctx.menus->push_back(std::make_unique<ControlsMenu>(ctx));
	}

	void DisplayManager::display_levelup(
		Player& player,
		int xpLevel,
		GameContext& ctx) const
	{
		// Apply all level up benefits through the new LevelUpSystem
		LevelUpSystem::apply_level_up_benefits(player, xpLevel, ctx);

		// A thief's thirty points for the level get their own screen, pushed
		// under the summary, which is read first.
		push_thief_skill_allocation(player, xpLevel, ctx);

		// Display the level up screen using the dedicated UI class
		ctx.menus->push_back(std::make_unique<LevelUpUI>(player, xpLevel));
	}

	void DisplayManager::display_character_sheet(
		const Player& player,
		GameContext& ctx) const noexcept
	{
		ctx.menus->push_back(std::make_unique<CharacterSheetUI>(player));
	}

	void DisplayManager::display_balance_viewer(GameContext& ctx) const
	{
		assert(
			ctx.levelManager &&
			"DisplayManager::display_balance_viewer: called without a levelManager");

		const int level = ctx.levelManager->get_dungeon_level();
		ctx.menus->push_back(std::make_unique<BalanceViewer>(level, ctx));
	}

	// end of file: Systems/DisplayManager.cpp

} // namespace CppRL
