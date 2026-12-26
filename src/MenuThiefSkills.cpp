// file: MenuThiefSkills.cpp
#include <algorithm>
#include <array>
#include <cassert>
#include <format>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "Colors.h"
#include "CreatureClass.h"
#include "GameContext.h"
#include "InputSystem.h"
#include "KeyHints.h"
#include "MenuThiefSkills.h"
#include "Player.h"
#include "Renderer.h"
#include "ThiefSkills.h"

namespace CppRL
{

	namespace
	{
		// The box is at most MENU_MAX_WIDTH wide and always leaves this margin
		// on each side, so all of it is on the screen.
		constexpr int MENU_MARGIN = 2 * UI_PANEL_BORDER;
		constexpr int MENU_MAX_WIDTH = 22 * UI_PANEL_BORDER;
		constexpr std::array HINTS{
			KeyHint{ KeyName::UP_OR_DOWN, "skill" },
			KeyHint{ KeyName::LEFT_OR_RIGHT, "one point" },
			KeyHint{ KeyName::SPACE, "fill it" },
			KeyHint{ KeyName::ENTER, "done" },
		};

		// Pixels between the tops of two rows of text.
		constexpr int TEXT_ROW_PITCH = 32;
		constexpr int TEXT_TOP_INSET = 6;

		// Rows, top to bottom: eight skills, the pool, the status.
		constexpr int FIRST_SKILL_ROW = 0;
		constexpr int POOL_ROW = 8;
		constexpr int STATUS_ROW = 9;
		constexpr int ROW_COUNT = STATUS_ROW + 1;
	} // namespace

	ThiefSkillAllocation thief_skill_allocation_for(
		const Player& character,
		int level)
	{
		return ThiefSkillAllocation{
			character.thiefSkillPoints,
			thief_skill_grant_at_level(level),
			thief_skill_racial_adjustments(character.get_race()),
			character.get_dexterity(),
			// Armour with no column is judged as no armour, so the points are
			// not stranded.
			character.thief_armor().value_or(ThiefArmor::NONE),
		};
	}

	void push_thief_skill_allocation(
		Player& character,
		int level,
		GameContext& ctx)
	{
		// Only a rogue has thief skills, so only a rogue has anything to spend.
		if (character.get_creature_class() != CreatureClass::ROGUE)
		{
			return;
		}

		// Read now, so the screen shows what the character is wearing at this
		// moment.
		ThiefSkillAllocation allocation =
			thief_skill_allocation_for(character, level);

		// Reached through the context's own handle rather than captured, so a
		// screen still open when the player is replaced writes to whoever the
		// player is then.
		const auto keep_the_points =
			[](std::array<int, THIEF_SKILL_COUNT> points, GameContext& context)
		{
			context.player_concrete().thiefSkillPoints = points;
		};

		ctx.menus->push_back(
			std::make_unique<MenuThiefSkills>(
				ctx,
				std::move(allocation),
				keep_the_points));
	}

	ThiefSkillScreenState after_thief_skill_key(
		GameKey key,
		ThiefSkillScreenState screen)
	{
		switch (key)
		{

		case GameKey::UP:
		{
			screen.cursor = previous_thief_skill(screen.cursor);
			break;
		}

		case GameKey::DOWN:
		{
			screen.cursor = next_thief_skill(screen.cursor);
			break;
		}

		case GameKey::RIGHT:
		{
			if (screen.allocation.can_assign(screen.cursor))
			{
				screen.allocation.assign(screen.cursor);
			}
			break;
		}

		case GameKey::LEFT:
		{
			if (screen.allocation.can_take_back(screen.cursor))
			{
				screen.allocation.take_back(screen.cursor);
			}
			break;
		}

		case GameKey::SPACE:
		{
			// Sixty points one keypress at a time is sixty keypresses, so one
			// key puts on as many as the grant, the per-skill limit and the 95
			// ceiling allow.
			while (screen.allocation.can_assign(screen.cursor))
			{
				screen.allocation.assign(screen.cursor);
			}
			break;
		}

		default:
		{
			break;
		}
		}

		return screen;
	}

	MenuThiefSkills::MenuThiefSkills(
		GameContext& ctx,
		ThiefSkillAllocation startingAllocation,
		std::function<void(std::array<int, THIEF_SKILL_COUNT>, GameContext&)>
			acceptCallback) :
		screen{
			.cursor = ThiefSkill::PICK_POCKETS,
			.allocation = std::move(startingAllocation),
		},
		onAccept{ std::move(acceptCallback) }
	{
		assert(
			ctx.renderer &&
			"MenuThiefSkills requires a renderer to size its box");
		assert(
			onAccept && "MenuThiefSkills requires somewhere to put the result");

		const int width = std::min(
			MENU_MAX_WIDTH,
			ctx.renderer->get_screen_width() - 2 * MENU_MARGIN);
		assert(
			width > 0 &&
			"MenuThiefSkills: viewport is too narrow to hold the box");

		menu_new_centred(
			width,
			panel_height_with_hints(*ctx.renderer, HINTS, width, ROW_COUNT),
			ctx);
	}

	int MenuThiefSkills::interior_width() const
	{
		return menuWidth - 2 * UI_PANEL_BORDER;
	}

	std::string MenuThiefSkills::row_for(ThiefSkill skill) const
	{
		const std::string marker = (screen.cursor == skill) ? ">" : " ";
		const int assigned = screen.allocation.assigned_to(skill);

		// What this grant put here is shown only where it put something, so a
		// screen nobody has touched yet is eight plain numbers.
		if (assigned == 0)
		{
			return std::format(
				"{} {:<15}{:>3}%",
				marker,
				thief_skill_name(skill),
				screen.allocation.score(skill));
		}
		return std::format(
			"{} {:<15}{:>3}% +{}",
			marker,
			thief_skill_name(skill),
			screen.allocation.score(skill),
			assigned);
	}

	std::string MenuThiefSkills::pool_line() const
	{
		return std::format(
			"Points left: {}",
			screen.allocation.remaining_points());
	}

	std::string MenuThiefSkills::status_line() const
	{
		if (screen.allocation.remaining_points() == 0)
		{
			return "All spent.";
		}
		return "Unspent points are lost.";
	}

	void MenuThiefSkills::draw_text_row(
		int row,
		const std::string& text,
		ColorPairId colorPair)
	{
		assert(
			renderer &&
			"MenuThiefSkills::draw_text_row called before menu_new");
		const int textX = menuStartX + UI_PANEL_BORDER;
		// Row 0 sits under the title.
		const int firstRowY = menuStartY + UI_PANEL_BORDER + TEXT_TOP_INSET;
		renderer->draw_text(
			Vector2D{ textX, firstRowY + row * TEXT_ROW_PITCH },
			renderer->fit_text_to_width(text, interior_width()),
			colorPair);
	}

	void MenuThiefSkills::draw_allocation_screen()
	{
		menu_draw_box();
		menu_draw_title("THIEF SKILLS", ColorPairId::YELLOW_BLACK);

		assert(
			renderer &&
			"MenuThiefSkills::draw_allocation_screen called before menu_new");
		int row = FIRST_SKILL_ROW;
		for (const ThiefSkill skill : ALL_THIEF_SKILL)
		{
			const ColorPairId colorPair = (skill == screen.cursor) ?
				ColorPairId::YELLOW_BLACK :
				ColorPairId::WHITE_BLACK;
			draw_text_row(row, row_for(skill), colorPair);
			++row;
		}

		draw_text_row(POOL_ROW, pool_line(), ColorPairId::WHITE_BLACK);

		const bool allSpent = screen.allocation.remaining_points() == 0;
		draw_text_row(
			STATUS_ROW,
			status_line(),
			allSpent ? ColorPairId::GREEN_BLACK : ColorPairId::RED_BLACK);
		menu_draw_key_hints(HINTS);
	}

	void MenuThiefSkills::menu(GameContext& ctx)
	{
		assert(inputSystem && "MenuThiefSkills::menu called before menu_new");
		inputSystem->poll();
		const GameKey key = inputSystem->get_key();

		// Accepting hands the result on, which only the menu can do; every
		// other key is the screen's own.
		if (key == GameKey::ENTER)
		{
			// Points may be left unspent: the status row says how many, and
			// nothing here refuses an acceptance.
			menu_set_run_false();
			onAccept(screen.allocation.total_points(), ctx);
		}
		else
		{
			screen = after_thief_skill_key(key, screen);
		}

		draw_allocation_screen();
	}

	// end of file: MenuThiefSkills.cpp

} // namespace CppRL
