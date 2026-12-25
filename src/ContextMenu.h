#pragma once

#include <functional>
#include <string>
#include <vector>

#include "BaseMenu.h"
#include "Vector2D.h"

namespace CppRL
{

	struct GameContext;

	class ContextMenu : public BaseMenu
	{
	private:
		std::vector<std::string> menuOptions;
		int selectedIndex{ 0 };
		std::function<void(int, GameContext&)> onSelect;
		void draw_content() override;
		void on_key(GameContext& ctx) override;

	public:
		// Opens with its top left corner at the anchor, a pixel of the screen.
		ContextMenu(
			std::vector<std::string> options,
			Vector2D anchor,
			std::function<void(int, GameContext&)> callback,
			GameContext& ctx);

		// Called once per frame by MenuManager -- no blocking loop
		void menu(GameContext& ctx) override;
	};

} // namespace CppRL
