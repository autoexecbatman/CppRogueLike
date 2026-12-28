#pragma once

#include <string>

#include "BaseMenu.h"

namespace CppRL
{

	struct GameContext;

	class MenuName : public BaseMenu
	{
	private:
		std::string inputText{};
		bool initialized{ false };

		void draw_name_screen();

	public:
		MenuName(GameContext& ctx);
		MenuName(const MenuName&) = delete;
		MenuName& operator=(const MenuName&) = delete;
		MenuName(MenuName&&) = delete;
		MenuName& operator=(MenuName&&) = delete;

		// One frame of the screen. Enter makes the hero, named what was typed
		// or "Player" when nothing was, and Escape goes back to the ability
		// scores without making one.
		void menu(GameContext& ctx) override;
	};

} // namespace CppRL
