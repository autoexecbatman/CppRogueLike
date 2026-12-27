#pragma once

// Menu.h - factory for the main game menu (startup and in-game pause).
// startup=true:  ESC quits the game without saving.
// startup=false: ESC just closes the menu.

#include <memory>
#include <string_view>

#include "BaseMenu.h"

namespace CppRL
{

	struct GameContext;

	std::unique_ptr<BaseMenu> make_main_menu(bool startup, GameContext& ctx);

	// The notice shown when the player asked to leave and the game could not
	// be saved. Only Enter closes it and goes back to the game, because the
	// quit key held down would close it unread. Requires a renderer.
	//
	// Example:
	//   ctx.menus->push_back(make_unsaved_game_notice(reason, ctx));
	//   // "GAME NOT SAVED", the reason, and how to leave without saving
	std::unique_ptr<BaseMenu> make_unsaved_game_notice(
		std::string_view reason,
		GameContext& ctx);

	// The notice shown when an error stopped the game during play: the error's
	// words, and whether there is a save to go back to. Only Enter closes it,
	// because a key held down when the error came would close it unread.
	// Requires a renderer.
	//
	// Example:
	//   ctx.menus->push_back(make_play_error_notice(error.what(), ctx));
	//   // "THE GAME HAS STOPPED", the error's words, and
	//   // "The last save was not touched. What happened since is lost."
	std::unique_ptr<BaseMenu> make_play_error_notice(
		std::string_view reason,
		GameContext& ctx);

} // namespace CppRL
