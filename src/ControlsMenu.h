#pragma once

// file: ControlsMenu.h
//
// The list of the game's keys: every command as a key and what it does, in
// columns. Any key or click closes it.
//
// The commands are those of Controls.h, so a key shown here is the key the game
// reads. The panel has as many columns as it needs to stay inside the window.
//
// Usage:
//
//   ctx.menus->push_back(std::make_unique<ControlsMenu>(ctx));

#include <vector>

#include "BaseMenu.h"
#include "KeyHints.h"

namespace CppRL
{

	struct GameContext;

	// The panel with every command on it.
	class ControlsMenu : public BaseMenu
	{
	private:
		std::vector<KeyCap> commands{};

	public:
		// Refuses, by assertion, a context without a renderer: the panel is
		// sized by what its text measures.
		explicit ControlsMenu(GameContext& ctx);

		// Draws one frame, and closes the list when a key or a click came in.
		void menu(GameContext& ctx) override;
	};

	// end of file: ControlsMenu.h

} // namespace CppRL
