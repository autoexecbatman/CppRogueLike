// file: InventoryUI.cpp
//
// The inventory screen: what the player is wearing, what they are carrying,
// and what of it can be used right now.
//
// Three tabs sharing one window. Equipment draws the body's slots and what sits
// in each; Backpack lists everything carried that is not worn, grouped under
// category headers; Usables is the same list with anything unusable dropped.
// Tab, Left and Right move between them, the cursor keys move inside one, Enter
// acts on the row, and a line over the keys names the chosen item in full.
//
// Each tab is one list of rows. A window too low for all of them shows those
// around the chosen row, and an arrow in the right border for the rest; a click
// on it brings the next row. All of that goes through row_count, chosen_row and
// choose_row, so the three tabs scroll and answer the mouse by one rule.
//
// The list is rebuilt from the player every frame rather than kept in step with them,
// so nothing here can fall out of date with the pack it is drawing. That is what makes
// dropping and equipping from inside the menu safe: the next frame's list is built
// from what the action left behind.
//
// Usage:
//
//   // opens on the Equipment tab
//   ctx.menus->push_back(std::make_unique<InventoryUI>(player, InventoryScreen::EQUIPMENT, ctx));
//
//   // opening to fill one slot - the list is filtered to what fits it
//   ctx.menus->push_back(std::make_unique<InventoryUI>(player, InventoryScreen::BACKPACK, ctx));
//
// Like every menu here it is frame-based: menu() does one frame of work and returns,
// because a blocking loop hangs the browser under Emscripten. It reads input through
// ctx.inputSystem->poll(), so a raw IsMouseButtonPressed in this file would see the
// transition already consumed.

#include <algorithm>
#include <array>
#include <cassert>
#include <cctype>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <raylib.h>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "Actor.h"
#include "Colors.h"
#include "ContextMenu.h"
#include "Creature.h"
#include "DataManager.h"
#include "Encumbrance.h"
#include "EquipmentSlot.h"
#include "GameContext.h"
#include "InputSystem.h"
#include "InventoryOperations.h"
#include "InventoryUI.h"
#include "ItemClassification.h"
#include "ItemRegistry.h"
#include "ItemRow.h"
#include "KeyHints.h"
#include "MessageSystem.h"
#include "PanelDrawing.h"
#include "Pickable.h"
#include "Player.h"
#include "PlayerTurn.h"
#include "Renderer.h"
#include "StrengthAttributes.h"
#include "TileConfig.h"
#include "TileRef.h"
#include "TurnSchedule.h"

namespace CppRL
{

	namespace
	{
		// Slack either side of a tab's text, so a click just past the last
		// glyph still counts.
		constexpr int TAB_HIT_PADDING = 4;

		// How many tabs there are to step through.
		constexpr int TAB_COUNT = 3;

		// How many rows the line about the chosen item takes.
		constexpr int DETAIL_BAR_ROWS = 1;

		// Stands under the weight while the player is overloaded.
		constexpr std::string_view OVERLOADED_WARNING{
			"OVERLOADED! You can pick nothing up."
		};

		constexpr std::array<ItemCategory, 3> USABLE_CATEGORIES{ {
			ItemCategory::CONSUMABLE,
			ItemCategory::SCROLL,
			ItemCategory::UNKNOWN,
		} };

		struct SlotDisplayInfo
		{
			EquipmentSlot slot{};
			std::string_view label{};
		};

		constexpr size_t SLOT_COUNT = 15;

		constexpr std::array<SlotDisplayInfo, SLOT_COUNT> SLOT_TABLE{ {
			{ EquipmentSlot::HEAD, "Head" },
			{ EquipmentSlot::NECK, "Neck" },
			{ EquipmentSlot::BODY, "Body" },
			{ EquipmentSlot::GIRDLE, "Girdle" },
			{ EquipmentSlot::CLOAK, "Cloak" },
			{ EquipmentSlot::RIGHT_HAND, "Right Hand" },
			{ EquipmentSlot::LEFT_HAND, "Left Hand" },
			{ EquipmentSlot::RIGHT_RING, "Right Ring" },
			{ EquipmentSlot::LEFT_RING, "Left Ring" },
			{ EquipmentSlot::BRACERS, "Bracers" },
			{ EquipmentSlot::GAUNTLETS, "Gauntlets" },
			{ EquipmentSlot::BOOTS, "Boots" },
			{ EquipmentSlot::MISSILE_WEAPON, "Missile" },
			{ EquipmentSlot::MISSILES, "Ammo" },
			{ EquipmentSlot::TOOL, "Tool" },
		} };

		// Between two tabs, and at least that much before the weight.
		constexpr int TAB_GAP = 64;

		// How big a row's icon is, in pixels. It is under the 32 pixel row
		// pitch so two rows never touch.
		constexpr int ROW_ICON_SIZE = 28;
		constexpr int ROW_ICON_GAP = 6;
		constexpr int ROW_ICON_INSET = 2;

		// From a row's label, its slot or its letter, to the item's name.
		constexpr int ROW_LABEL_GAP = 24;

		// How bright an empty slot's symbol is drawn. It is the same art a
		// filled row uses, dimmed to about half its brightness.
		constexpr Color EMPTY_SLOT_TINT{ 120, 120, 145, 255 };

		constexpr std::array SCROLL_DIRECTIONS{
			InventoryActions::ScrollDirection::UP,
			InventoryActions::ScrollDirection::DOWN,
		};

		// How far in the right-click menu opens, over the names of the rows it
		// is about.
		constexpr int CONTEXT_MENU_LEFT = 384;

		constexpr std::array WORN_HINTS{
			KeyHint{ KeyName::ENTER, "unequip / browse" },
			KeyHint{ "d", "drop" },
			KeyHint{ KeyName::LEFT_OR_RIGHT, "switch" },
			KeyHint{ KeyName::ESCAPE, "close" },
		};
		constexpr std::array LIST_HINTS{
			KeyHint{ KeyName::ENTER, "use / equip" },
			KeyHint{ "d", "drop" },
			KeyHint{ "a - z", "quick use" },
			KeyHint{ KeyName::LEFT_OR_RIGHT, "switch" },
			KeyHint{ KeyName::ESCAPE, "close" },
		};

		std::span<const KeyHint> hints_of(InventoryScreen screen)
		{
			if (screen == InventoryScreen::EQUIPMENT)
			{
				return WORN_HINTS;
			}
			return LIST_HINTS;
		}

		// Where one text row sits, and where a glyph sits inside it. Drawing
		// and mouse hit-testing both go through these, so a click always lands
		// on the row the player can see.
		int row_top_y(int row)
		{
			return panel_text_row_y(0, row);
		}

		int row_text_y(int fontSize, int row)
		{
			return text_y_in_row(row_top_y(row), fontSize);
		}
	} // namespace

	namespace InventoryActions
	{

		std::array<TabBox, 3> tab_boxes(const Renderer& renderer)
		{
			std::array<TabBox, 3> boxes{ {
				{ InventoryScreen::EQUIPMENT, "Equipment", 0, 0 },
				{ InventoryScreen::BACKPACK, "Backpack", 0, 0 },
				{ InventoryScreen::USABLES, "Usables", 0, 0 },
			} };

			// The first begins where the rows do, and each is as wide as its
			// word measures.
			int pixelX = window_text_column(renderer).left;
			for (TabBox& box : boxes)
			{
				box.width = renderer.measure_title(box.text);
				box.pixelX = pixelX;
				pixelX += box.width + TAB_GAP;
			}
			return boxes;
		}

		std::optional<InventoryScreen> tab_at(
			int pixelX,
			int pixelY,
			const Renderer& renderer)
		{
			if (panel_text_row_at_y(0, pixelY) != TAB_ROW)
			{
				return std::nullopt;
			}

			for (const TabBox& box : tab_boxes(renderer))
			{
				if (pixelX >= box.pixelX - TAB_HIT_PADDING &&
					pixelX < box.pixelX + box.width + TAB_HIT_PADDING)
				{
					return box.screen;
				}
			}
			return std::nullopt;
		}

		std::vector<KeyCap> hint_caps(
			const Renderer& renderer,
			InventoryScreen screen)
		{
			return panel_key_caps(
				renderer,
				hints_of(screen),
				Vector2D{ 0, 0 },
				renderer.get_screen_width(),
				renderer.get_screen_height());
		}

		size_t first_shown_row(
			size_t firstRow,
			const ShownRows& rows,
			size_t rowsThatFit)
		{
			assert(rowsThatFit > 0 && "first_shown_row: no row fits");

			const size_t lastFirstRow =
				rows.rowCount > rowsThatFit ? rows.rowCount - rowsThatFit : 0;
			const size_t highest = std::min(
				{
					firstRow,
					lastFirstRow,
					rows.topRow,
				});
			// The chosen row counts most, so its limit comes last.
			const size_t lowest = rows.chosenRow >= rowsThatFit ?
				rows.chosenRow - rowsThatFit + 1 :
				0;
			return std::max(highest, lowest);
		}

		InventoryScreen next_screen(InventoryScreen screen)
		{
			switch (screen)
			{
			case InventoryScreen::EQUIPMENT:
			{
				return InventoryScreen::BACKPACK;
			}
			case InventoryScreen::BACKPACK:
			{
				return InventoryScreen::USABLES;
			}
			case InventoryScreen::USABLES:
			{
				return InventoryScreen::EQUIPMENT;
			}
			}
			return InventoryScreen::EQUIPMENT;
		}

		std::vector<std::string> labels_for_row(
			InventoryScreen screen,
			bool rowHoldsItem)
		{
			if (screen == InventoryScreen::EQUIPMENT)
			{
				// An empty slot has one thing worth offering: what would fit
				// it. That is already what Enter does there, which opens the
				// backpack filtered to the slot.
				if (!rowHoldsItem)
				{
					return { "Browse", "Cancel" };
				}
				return { "Unequip", "Drop", "Cancel" };
			}

			// A backpack or usables row that is a category heading rather than
			// an item. Nothing applies, and the caller opens no menu at all.
			if (!rowHoldsItem)
			{
				return {};
			}
			return { "Use", "Drop", "Cancel" };
		}

	} // namespace InventoryActions

	namespace
	{

		// The tile_config key naming the symbol for a slot.
		// encode_equipment_slot spells the slot in lower case and the keys are
		// upper, so this is the one place that converts between them; getting
		// it wrong throws on an unknown key rather than drawing nothing.
		std::string slot_symbol_key(EquipmentSlot slot)
		{
			std::string name{ encode_equipment_slot(slot) };
			for (char& letter : name)
			{
				letter = static_cast<char>(
					std::toupper(static_cast<unsigned char>(letter)));
			}
			return "TILE_SLOT_" + name;
		}

		// What a row's or a tab's text is drawn in: its own colour, or the
		// highlight's.
		ColorPairId row_color(bool isChosen, ColorPairId ownColor)
		{
			return isChosen ? ColorPairId::HIGHLIGHT_COLOR : ownColor;
		}

		// The letter beside an item, as its row shows it.
		std::string row_letter(char letter)
		{
			return std::format("{})", letter);
		}

		// First row of the detail bar, measured back from the pane's key hints.
		// The content above it gets whatever is left, which is what the list
		// scrolls within.
		int detail_bar_top_row(const Renderer& renderer, InventoryScreen screen)
		{
			const int rowsThatFit = panel_rows_above_hints(
				renderer,
				hints_of(screen),
				renderer.get_screen_width(),
				renderer.get_screen_height());
			return rowsThatFit - DETAIL_BAR_ROWS;
		}

		// Where the chosen item's line is drawn: halfway between the list and
		// the keys, so that it reads as neither.
		int item_line_text_y(const Renderer& renderer, InventoryScreen screen)
		{
			const int listEnd = row_top_y(detail_bar_top_row(renderer, screen));
			const int keysTop =
				InventoryActions::hint_caps(renderer, screen).front().topLeft.y;
			return text_y_in_row(
				(listEnd + keysTop - UI_TEXT_ROW_PITCH) / 2,
				renderer.get_font_size());
		}

		// How many rows a pane shows. The lowest window still shows one.
		size_t rows_that_fit(const Renderer& renderer, InventoryScreen screen)
		{
			return static_cast<size_t>(std::max(
				1,
				detail_bar_top_row(renderer, screen) - FIRST_CONTENT_ROW));
		}

		// The text row a pane's row is drawn on, for the first row it shows.
		int line_of(size_t row, size_t firstRow)
		{
			return FIRST_CONTENT_ROW + static_cast<int>(row - firstRow);
		}

		// Where a row's text begins behind the widest of its labels.
		int text_left_after(int labelLeft, int widestLabel)
		{
			return labelLeft + widestLabel + ROW_LABEL_GAP;
		}

		// Draws a row's texts where one line of a pane is.
		void draw_row_on_line(
			const Renderer& renderer,
			const ItemRow& row,
			const ItemColumns& columns,
			int line,
			ColorPairId colorPair)
		{
			draw_item_row(
				renderer,
				row,
				columns,
				row_text_y(renderer.get_font_size(), line),
				colorPair);
		}

	} // namespace

	namespace InventoryActions
	{

		Rectangle scroll_arrow(
			const Renderer& renderer,
			InventoryScreen screen,
			ScrollDirection direction)
		{
			const int lastLine =
				static_cast<int>(rows_that_fit(renderer, screen)) - 1;
			const int line = direction == ScrollDirection::UP ? 0 : lastLine;
			const int textEnd = window_text_column(renderer).right();
			const int beam = renderer.get_screen_width() - GUI_FRAME_RULE_WIDTH;
			return Rectangle{
				static_cast<float>(textEnd),
				static_cast<float>(row_top_y(FIRST_CONTENT_ROW + line)),
				static_cast<float>(beam - textEnd),
				static_cast<float>(UI_TEXT_ROW_PITCH),
			};
		}

	} // namespace InventoryActions

	void InventoryUI::draw_frame(GameContext& ctx)
	{
		assert(
			ctx.tileConfig &&
			"InventoryUI::draw_frame: called without a tileConfig");
		assert(
			ctx.renderer &&
			"InventoryUI::draw_frame called without a renderer");

		int screenW = ctx.renderer->get_screen_width();
		int screenH = ctx.renderer->get_screen_height();

		ctx.renderer
			->draw_frame(Vector2D{ 0, 0 }, screenW, screenH, *ctx.tileConfig);

		draw_panel_title(
			*ctx.renderer,
			Vector2D{ 0, 0 },
			screenW,
			"INVENTORY",
			ColorPairId::YELLOW_BLACK);
	}

	// Draws what the character carries, on the tabs' row at the right, and
	// under it a warning when that is too much to pick up more.
	void InventoryUI::render_load(GameContext& ctx)
	{
		assert(
			ctx.dataManager &&
			"InventoryUI::render_load: called without a dataManager");
		assert(
			ctx.renderer &&
			"InventoryUI::render_load called without a renderer");

		// What the character carries, and the band that load falls in.
		const int currentWeight =
			InventoryOperations::get_total_weight(playerRef);
		const int maxWeight =
			InventoryOperations::get_max_weight(playerRef, *ctx.dataManager);
		const StrengthAttributes strengthRow = ctx.dataManager->strength_for(
			playerRef.get_strength(),
			playerRef.get_exceptional_strength());
		const std::optional<EncumbranceBand> band =
			encumbrance_band(currentWeight, strengthRow);

		// A Strength with no bands shows the load alone.
		const auto colour_for = [](EncumbranceBand named)
		{
			switch (named)
			{
			case EncumbranceBand::UNENCUMBERED:
			case EncumbranceBand::LIGHT:
			{
				return ColorPairId::WHITE_BLACK;
			}
			case EncumbranceBand::MODERATE:
			{
				return ColorPairId::YELLOW_BLACK;
			}
			case EncumbranceBand::HEAVY:
			case EncumbranceBand::SEVERE:
			{
				return ColorPairId::MAGENTA_BLACK;
			}
			case EncumbranceBand::OVERLOADED:
			{
				return ColorPairId::RED_BLACK;
			}
			}
			return ColorPairId::WHITE_BLACK;
		};

		const std::string weightInfo = band.has_value() ?
			std::format(
				"Weight: {}/{} [{}]",
				currentWeight,
				maxWeight,
				encumbrance_band_name(*band)) :
			std::format("Weight: {}/{}", currentWeight, maxWeight);

		// Both lines end where the panel's text does. A window too narrow for
		// the weight beside the tabs loses the band's name first.
		const int fontSize = ctx.renderer->get_font_size();
		const int textEnd = window_text_column(*ctx.renderer).right();
		const InventoryActions::TabBox lastTab =
			InventoryActions::tab_boxes(*ctx.renderer).back();
		const int tabsEnd = lastTab.pixelX + lastTab.width + TAB_GAP;
		const std::string shownWeight =
			ctx.renderer->fit_text_to_width(weightInfo, textEnd - tabsEnd);
		ctx.renderer->draw_text(
			Vector2D{
				textEnd - ctx.renderer->measure_text(shownWeight),
				row_text_y(fontSize, TAB_ROW),
			},
			shownWeight,
			band.has_value() ? colour_for(*band) : ColorPairId::WHITE_BLACK);

		// Being over the maximum stops the character picking things up, and
		// that is what the warning says.
		if (InventoryOperations::is_overloaded(playerRef, *ctx.dataManager))
		{
			ctx.renderer->draw_text(
				Vector2D{
					textEnd - ctx.renderer->measure_text(OVERLOADED_WARNING),
					row_text_y(fontSize, TAB_ROW + 1),
				},
				OVERLOADED_WARNING,
				ColorPairId::RED_BLACK);
		}
	}

	// Draws the highlight across the panel, under a row's text.
	void InventoryUI::draw_highlight_row(int row, GameContext& ctx)
	{
		assert(
			ctx.renderer &&
			"InventoryUI::draw_highlight_row called without a renderer");

		const TextColumn column = window_text_column(*ctx.renderer);
		draw_highlight(Vector2D{ column.left, row_top_y(row) }, column.width);
	}

	InventoryUI::InventoryUI(
		Player& player,
		InventoryScreen startScreen,
		GameContext& ctx) :
		activeScreen(startScreen),
		equipmentCursor(0),
		listCursor(0),
		scrollOffset(0),
		filterMode(false),
		filterSlot(EquipmentSlot::NONE),
		playerRef(player)
	{
		rebuild_item_list(player, ctx);
	}

	void InventoryUI::menu(GameContext& ctx)
	{
		assert(
			ctx.inputSystem &&
			"InventoryUI::menu: called without an inputSystem");
		assert(ctx.renderer && "InventoryUI::menu: called without a renderer");

		ctx.inputSystem->poll();
		if (!handle_input(playerRef, ctx))
		{
			menu_set_run_false();
			return;
		}

		rebuild_item_list(playerRef, ctx);

		draw_frame(ctx);
		render_tab_bar(ctx);
		render_load(ctx);

		if (activeScreen == InventoryScreen::EQUIPMENT)
		{
			render_equipment_screen(playerRef, ctx);
		}
		else
		{
			render_item_list_screen(ctx);
		}

		render_scroll_arrows(*ctx.renderer);
		render_detail_bar(playerRef, ctx);
		draw_key_caps(
			*ctx.renderer,
			InventoryActions::hint_caps(*ctx.renderer, activeScreen));
	}

	// ============================================================
	// Data Building
	// ============================================================

	// Rebuilds the flat list the Backpack and Usables screens scroll through,
	// in category order, from whatever the player is carrying right now.
	//
	// What it leaves out: anything worn, because the Equipment screen shows
	// those; and, on the Usables screen, anything that cannot be used. While a
	// slot filter is on - set when the player picks a slot to fill - it also
	// drops whatever does not fit that slot. Call it after anything that
	// changes the pack or the screen; it clears the list first, so calling it
	// twice is the same as calling it once.
	//
	// Example:
	//   rebuild_item_list(player, ctx);
	//   // the player holds a potion, a sword, worn mail
	//   // listEntries now holds the potion and the sword, each under its
	//   // category header; the mail is worn, so it is not in the list at all
	void InventoryUI::rebuild_item_list(const Player& player, GameContext& ctx)
	{
		assert(
			ctx.renderer &&
			"InventoryUI::rebuild_item_list: called without a renderer");

		listEntries.clear();

		std::vector<Item*> items;
		for (const auto& item : player.inventoryData.items)
		{
			assert(
				item &&
				"rebuild_item_list: the pack holds a null where an item should be");

			// A worn item is on the Equipment screen, so the backpack skips it.
			// Matched by unique id, since the pack and the slots can hold two
			// of the same kind.
			const auto is_equipped = [&item](const EquippedItem& equipped)
			{
				return equipped.item->uniqueId == item->uniqueId;
			};
			if (std::ranges::any_of(player.equippedItems, is_equipped))
			{
				continue;
			}

			if (filterMode && !item_fits_slot(*item, filterSlot, ctx))
			{
				continue;
			}

			ItemCategory effectiveCat = get_effective_category(*item);

			if (activeScreen == InventoryScreen::USABLES &&
				!is_usable_category(effectiveCat))
			{
				continue;
			}

			items.push_back(item.get());
		}

		const auto& categories = (activeScreen == InventoryScreen::USABLES) ?
			std::vector<ItemCategory>(
				USABLE_CATEGORIES.begin(),
				USABLE_CATEGORIES.end()) :
			std::vector<ItemCategory>(
				CATEGORY_ORDER.begin(),
				CATEGORY_ORDER.end());

		for (ItemCategory cat : categories)
		{
			auto matches_category = [this, cat](Item* categoryItem)
			{
				return get_effective_category(*categoryItem) == cat;
			};

			std::vector<Item*> catItems;
			for (Item* categoryItem : items)
			{
				if (matches_category(categoryItem))
				{
					catItems.push_back(categoryItem);
				}
			}

			if (catItems.empty())
			{
				continue;
			}

			BackpackEntry header;
			header.kind = BackpackEntry::Kind::CATEGORY_HEADER;
			header.category = cat;
			header.headerText =
				std::format("-- {} --", InventoryActions::category_name(cat));
			header.item = nullptr;
			listEntries.push_back(std::move(header));

			for (Item* categoryItem : catItems)
			{
				BackpackEntry entry;
				entry.kind = BackpackEntry::Kind::ITEM;
				entry.category = cat;
				entry.headerText.clear();
				entry.item = categoryItem;
				listEntries.push_back(std::move(entry));
			}
		}

		// The list always ends with an item, so its last entry can be chosen.
		listCursor = std::min(
			listCursor,
			listEntries.empty() ? 0 : listEntries.size() - 1);
		if (!listEntries.empty() &&
			listEntries[listCursor].kind ==
				BackpackEntry::Kind::CATEGORY_HEADER)
		{
			++listCursor;
		}

		keep_chosen_row_shown(*ctx.renderer);
	}

	size_t InventoryUI::row_count() const
	{
		return activeScreen == InventoryScreen::EQUIPMENT ? SLOT_COUNT :
															listEntries.size();
	}

	size_t InventoryUI::chosen_row() const
	{
		return activeScreen == InventoryScreen::EQUIPMENT ? equipmentCursor :
															listCursor;
	}

	void InventoryUI::choose_row(size_t row)
	{
		size_t& cursor = activeScreen == InventoryScreen::EQUIPMENT ?
			equipmentCursor :
			listCursor;
		cursor = row;
	}

	bool InventoryUI::is_heading(size_t row) const
	{
		return activeScreen != InventoryScreen::EQUIPMENT &&
			listEntries[row].kind == BackpackEntry::Kind::CATEGORY_HEADER;
	}

	void InventoryUI::keep_chosen_row_shown(const Renderer& gameRenderer)
	{
		const size_t chosen = chosen_row();
		const bool isUnderAHeading = chosen > 0 && is_heading(chosen - 1);
		scrollOffset = InventoryActions::first_shown_row(
			scrollOffset,
			InventoryActions::ShownRows{
				.rowCount = row_count(),
				.chosenRow = chosen,
				.topRow = isUnderAHeading ? chosen - 1 : chosen,
			},
			rows_that_fit(gameRenderer, activeScreen));
	}

	std::optional<size_t> InventoryUI::row_at_pointer(
		const Renderer& gameRenderer) const
	{
		const ::Vector2 pointer = GetMousePosition();
		const int pixelX = static_cast<int>(pointer.x);
		const TextColumn column = window_text_column(gameRenderer);
		const bool isInABorder =
			pixelX < column.left || pixelX >= column.right();
		const int line = panel_text_row_at_y(0, static_cast<int>(pointer.y)) -
			FIRST_CONTENT_ROW;
		if (isInABorder || line < 0)
		{
			return std::nullopt;
		}
		const size_t shownLine = static_cast<size_t>(line);
		const size_t row = scrollOffset + shownLine;
		if (shownLine >= rows_that_fit(gameRenderer, activeScreen) ||
			row >= row_count())
		{
			return std::nullopt;
		}
		return row;
	}

	bool InventoryUI::has_rows_past(
		InventoryActions::ScrollDirection direction,
		const Renderer& gameRenderer) const
	{
		if (direction == InventoryActions::ScrollDirection::UP)
		{
			return scrollOffset > 0;
		}
		return scrollOffset + rows_that_fit(gameRenderer, activeScreen) <
			row_count();
	}

	std::optional<InventoryActions::ScrollDirection> InventoryUI::
		arrow_at_pointer(const Renderer& gameRenderer) const
	{
		for (
			const InventoryActions::ScrollDirection direction :
			SCROLL_DIRECTIONS)
		{
			if (has_rows_past(direction, gameRenderer) &&
				CheckCollisionPointRec(
					GetMousePosition(),
					InventoryActions::scroll_arrow(
						gameRenderer,
						activeScreen,
						direction)))
			{
				return direction;
			}
		}
		return std::nullopt;
	}

	void InventoryUI::choose_past_edge(
		InventoryActions::ScrollDirection direction,
		const Renderer& gameRenderer)
	{
		// A heading chosen here hands on to the item under it when the list is
		// next built, and comes into view with it.
		choose_row(
			direction == InventoryActions::ScrollDirection::DOWN ?
				scrollOffset + rows_that_fit(gameRenderer, activeScreen) :
				scrollOffset - 1);
	}

	bool InventoryUI::item_fits_slot(
		const Item& item,
		EquipmentSlot slot,
		const GameContext& ctx) const
	{
		assert(
			ctx.itemRegistry &&
			"item_fits_slot: no item registry to ask where an item is worn");

		// A worn item names its slot in the data, and that is the whole answer.
		const ItemParams* params = ctx.itemRegistry->find_params(item.itemKey);
		if (params != nullptr && params->equipmentSlot != EquipmentSlot::NONE)
		{
			return params->equipmentSlot == slot;
		}

		// What is left names no slot of its own, so it is sorted by what kind
		// of thing it is. These also answer for an item built outside the
		// registry.
		switch (slot)
		{
		case EquipmentSlot::HEAD:
		{
			return item.is_helmet();
		}
		case EquipmentSlot::NECK:
		{
			return item.is_amulet();
		}
		case EquipmentSlot::BODY:
		{
			return item.is_armor();
		}
		case EquipmentSlot::GIRDLE:
		{
			return item.is_girdle();
		}
		case EquipmentSlot::RIGHT_HAND:
		{
			return item.is_weapon() && !item.is_ranged_weapon();
		}
		case EquipmentSlot::LEFT_HAND:
		{
			return item.is_shield() ||
				(item.is_weapon() && !item.is_ranged_weapon());
		}
		case EquipmentSlot::RIGHT_RING:
		case EquipmentSlot::LEFT_RING:
		{
			return item.is_ring();
		}
		case EquipmentSlot::MISSILE_WEAPON:
		{
			return item.is_ranged_weapon();
		}
		case EquipmentSlot::MISSILES:
		{
			return false;
		}
		case EquipmentSlot::TOOL:
		{
			return item.is_tool();
		}
		// CLOAK, BRACERS, BOOTS and GAUNTLETS are reached only through the data
		// above. An item that names no slot is not worn in any of them.
		default:
		{
			return false;
		}
		}
	}

	bool InventoryUI::is_usable_category(ItemCategory cat) const
	{
		return std::ranges::contains(USABLE_CATEGORIES, cat);
	}

	ItemCategory InventoryUI::get_effective_category(const Item& item) const
	{
		if (item.behavior && std::holds_alternative<CorpseFood>(*item.behavior))
		{
			return ItemCategory::CONSUMABLE;
		}
		return item.get_category();
	}

	// ============================================================
	// Rendering
	// ============================================================

	void InventoryUI::render_tab_bar(GameContext& ctx)
	{
		assert(
			ctx.renderer &&
			"InventoryUI::render_tab_bar: called without a renderer");

		int tabY = row_top_y(TAB_ROW);
		for (
			const InventoryActions::TabBox& tab :
			InventoryActions::tab_boxes(*ctx.renderer))
		{
			const bool isOpen = tab.screen == activeScreen;
			if (isOpen)
			{
				draw_highlight(Vector2D{ tab.pixelX, tabY }, tab.width);
			}

			ctx.renderer->draw_title(
				Vector2D{ tab.pixelX, tabY },
				tab.text,
				row_color(isOpen, ColorPairId::WHITE_BLACK));
		}
	}

	void InventoryUI::render_equipment_screen(
		const Player& player,
		GameContext& ctx)
	{
		assert(
			ctx.tileConfig &&
			"render_equipment_screen: no tileConfig to read slot symbols from");
		assert(
			ctx.renderer &&
			"InventoryUI::render_equipment_screen: called without a renderer");

		const Renderer& gameRenderer = *ctx.renderer;

		// Every slot has a say in the columns, so they stay put while the list
		// scrolls. An empty one has nothing to put in them.
		std::vector<ItemRow> rows{};
		int widestLabel{ 0 };
		for (const SlotDisplayInfo& slotInfo : SLOT_TABLE)
		{
			const Item* equipped = player.get_equipped_item(slotInfo.slot);
			rows.push_back(equipped ? item_row(*equipped) : ItemRow{});
			widestLabel = std::max(
				widestLabel,
				gameRenderer.measure_text(slotInfo.label));
		}
		const TextColumn textColumn = window_text_column(gameRenderer);
		const int labelLeft = textColumn.left + ROW_ICON_SIZE + ROW_ICON_GAP;
		const ItemColumns columns = item_columns(
			gameRenderer,
			rows,
			text_left_after(labelLeft, widestLabel),
			textColumn.right());

		const size_t end = std::min(
			row_count(),
			scrollOffset + rows_that_fit(gameRenderer, activeScreen));
		for (size_t slotIndex = scrollOffset; slotIndex < end; ++slotIndex)
		{
			const SlotDisplayInfo& slotInfo = SLOT_TABLE[slotIndex];
			const int line = line_of(slotIndex, scrollOffset);
			const bool isCursorRow = slotIndex == equipmentCursor;
			if (isCursorRow)
			{
				draw_highlight_row(line, ctx);
			}

			// The item's own map sprite, or for an empty slot the slot's symbol
			// dimmed, so the filled rows stay brightest.
			const Item* equipped = player.get_equipped_item(slotInfo.slot);
			TileRef icon = ctx.tileConfig->get(slot_symbol_key(slotInfo.slot));
			if (equipped)
			{
				icon = equipped->get_display_tile();
			}
			gameRenderer.draw_tile_screen_color_sized(
				Vector2D{ textColumn.left, row_top_y(line) + ROW_ICON_INSET },
				ROW_ICON_SIZE,
				icon,
				equipped ? WHITE : EMPTY_SLOT_TINT);

			// An empty slot's name is dimmer than a filled one's.
			const ColorPairId textColor = row_color(
				isCursorRow,
				equipped ? ColorPairId::WHITE_BLACK : ColorPairId::BROWN_BLACK);
			gameRenderer.draw_text(
				Vector2D{
					labelLeft,
					row_text_y(gameRenderer.get_font_size(), line),
				},
				slotInfo.label,
				textColor);
			draw_row_on_line(
				gameRenderer,
				rows[slotIndex],
				columns,
				line,
				textColor);
		}
	}

	void InventoryUI::render_item_list_screen(GameContext& ctx)
	{
		assert(
			ctx.renderer &&
			"InventoryUI::render_item_list_screen: called without a renderer");

		const Renderer& gameRenderer = *ctx.renderer;
		const int fontSize = gameRenderer.get_font_size();
		const TextColumn textColumn = window_text_column(gameRenderer);

		if (listEntries.empty())
		{
			const char* msg = "Your backpack is empty.";
			if (activeScreen == InventoryScreen::USABLES)
			{
				msg = "No usable items.";
			}
			else if (filterMode)
			{
				msg = "No items fit this slot.";
			}
			gameRenderer.draw_text(
				Vector2D{
					textColumn.left,
					row_text_y(fontSize, FIRST_CONTENT_ROW + 1),
				},
				msg,
				ColorPairId::WHITE_BLACK);
			return;
		}

		// Every item has a say in the columns, so they stay put while the list
		// scrolls. A heading has nothing to put in them.
		std::vector<ItemRow> rows{};
		for (const BackpackEntry& entry : listEntries)
		{
			if (entry.kind == BackpackEntry::Kind::CATEGORY_HEADER)
			{
				rows.push_back(ItemRow{});
				continue;
			}
			assert(
				entry.item &&
				"render_item_list_screen: an entry of the list has no item");
			rows.push_back(item_row(*entry.item));
		}
		int widestLetter{ 0 };
		for (char letter = 'a'; letter <= 'z'; ++letter)
		{
			widestLetter = std::max(
				widestLetter,
				gameRenderer.measure_text(row_letter(letter)));
		}
		const ItemColumns columns = item_columns(
			gameRenderer,
			rows,
			text_left_after(textColumn.left, widestLetter),
			textColumn.right());

		char nextLetter = 'a';
		const size_t end = std::min(
			row_count(),
			scrollOffset + rows_that_fit(gameRenderer, activeScreen));
		for (size_t entryIndex = scrollOffset; entryIndex < end; ++entryIndex)
		{
			const BackpackEntry& entry = listEntries[entryIndex];
			const int line = line_of(entryIndex, scrollOffset);
			const Vector2D textPlace{
				textColumn.left,
				row_text_y(fontSize, line),
			};
			const bool isCursorRow = entryIndex == listCursor;
			if (isCursorRow)
			{
				draw_highlight_row(line, ctx);
			}

			if (entry.kind == BackpackEntry::Kind::CATEGORY_HEADER)
			{
				gameRenderer.draw_text(
					textPlace,
					entry.headerText,
					row_color(isCursorRow, ColorPairId::YELLOW_BLACK));
				continue;
			}

			assert(
				entry.item &&
				"render_item_list_screen: an entry of the list has no item");
			const ColorPairId textColor =
				row_color(isCursorRow, entry.item->actorData.color);
			if (nextLetter <= 'z')
			{
				gameRenderer.draw_text(
					textPlace,
					row_letter(nextLetter),
					textColor);
				++nextLetter;
			}
			draw_row_on_line(
				gameRenderer,
				rows[entryIndex],
				columns,
				line,
				textColor);
		}
	}

	void InventoryUI::render_scroll_arrows(const Renderer& gameRenderer) const
	{
		for (
			const InventoryActions::ScrollDirection direction :
			SCROLL_DIRECTIONS)
		{
			if (!has_rows_past(direction, gameRenderer))
			{
				continue;
			}
			const Rectangle place = InventoryActions::scroll_arrow(
				gameRenderer,
				activeScreen,
				direction);
			draw_arrow(
				Vector2D{
					static_cast<int>(place.x + place.width / 2),
					static_cast<int>(place.y + place.height / 2),
				},
				direction == InventoryActions::ScrollDirection::UP);
		}
	}

	// Draws the chosen item's whole name and its bonuses, between the list and
	// the keys. An empty slot leaves the line blank.
	void InventoryUI::render_detail_bar(const Player& player, GameContext& ctx)
	{
		assert(
			ctx.renderer &&
			"InventoryUI::render_detail_bar: called without a renderer");

		const Renderer& gameRenderer = *ctx.renderer;
		const Item* chosenItem = activeScreen == InventoryScreen::EQUIPMENT ?
			player.get_equipped_item(SLOT_TABLE[equipmentCursor].slot) :
			get_selected_item();
		if (!chosenItem)
		{
			return;
		}

		const TextColumn column = window_text_column(gameRenderer);
		gameRenderer.draw_text(
			Vector2D{
				column.left,
				item_line_text_y(gameRenderer, activeScreen),
			},
			gameRenderer.fit_text_to_width(
				item_summary(*chosenItem),
				column.width),
			chosenItem->actorData.color);
	}

	std::string InventoryActions::category_name(ItemCategory cat)
	{
		switch (cat)
		{
		case ItemCategory::WEAPON:
		{
			return "Weapons";
		}
		case ItemCategory::ARMOR:
		{
			return "Armor";
		}
		case ItemCategory::HELMET:
		{
			return "Helmets";
		}
		case ItemCategory::SHIELD:
		{
			return "Shields";
		}
		case ItemCategory::GAUNTLETS:
		{
			return "Gauntlets";
		}
		case ItemCategory::BOOTS:
		{
			return "Boots";
		}
		case ItemCategory::CLOAK:
		{
			return "Cloaks";
		}
		case ItemCategory::GIRDLE:
		{
			return "Girdles";
		}
		case ItemCategory::JEWELRY:
		{
			return "Jewelry";
		}
		case ItemCategory::CONSUMABLE:
		{
			return "Consumables";
		}
		case ItemCategory::SCROLL:
		{
			return "Scrolls";
		}
		case ItemCategory::TOOL:
		{
			return "Tools";
		}
		case ItemCategory::TREASURE:
		{
			return "Treasure";
		}
		case ItemCategory::QUEST_ITEM:
		{
			return "Quest Items";
		}
		case ItemCategory::UNKNOWN:
		{
			return "Other";
		}
		default:
		{
			return "Other";
		}
		}
	}

	// ============================================================
	// Input Handling
	// ============================================================

	bool InventoryUI::handle_input(Player& player, GameContext& ctx)
	{
		assert(
			ctx.inputSystem &&
			"InventoryUI::handle_input: called without an inputSystem");

		GameKey key = ctx.inputSystem->get_key();

		assert(
			ctx.renderer &&
			"InventoryUI::handle_input: called without a renderer");
		const Renderer& gameRenderer = *ctx.renderer;

		// A moving pointer takes the cursor with it. A resting one leaves it to
		// the arrow keys.
		const std::optional<size_t> pointedRow = row_at_pointer(gameRenderer);
		if (menu_pointer_moved() && pointedRow && !is_heading(*pointedRow))
		{
			choose_row(*pointedRow);
		}

		switch (key)
		{
		case GameKey::ESCAPE:
		{
			if (filterMode)
			{
				filterMode = false;
				filterSlot = EquipmentSlot::NONE;
				activeScreen = InventoryScreen::EQUIPMENT;
				return true;
			}
			ctx.messageSystem->message(
				ColorPairId::WHITE_BLACK,
				"Inventory closed.",
				MessageCompletion::FINISHED);
			return false;
		}

		// Tab arrives as MINIMAP_TOGGLE, since InputSystem names a key by its
		// map action. Inside a menu there is no minimap, so it means the next
		// pane.
		case GameKey::MINIMAP_TOGGLE:
		case GameKey::TAB:
		case GameKey::RIGHT:
		{
			handle_tab_switch(1);
			return true;
		}

		case GameKey::LEFT:
		{
			handle_tab_switch(-1);
			return true;
		}

		case GameKey::UP:
		case GameKey::W:
		{
			move_cursor(-1);
			return true;
		}

		case GameKey::DOWN:
		case GameKey::S:
		{
			move_cursor(1);
			return true;
		}

		case GameKey::ENTER:
		{
			if (activeScreen == InventoryScreen::EQUIPMENT)
			{
				handle_enter_equipment(player, ctx);
			}
			else if (handle_enter_item(player, ctx) == AfterUse::CLOSES)
			{
				return false;
			}
			return true;
		}

		case GameKey::DROP:
		{
			handle_drop(player, ctx);
			return true;
		}

		case GameKey::MOUSE_RIGHT:
		{
			// A right-click beside the rows does nothing: closing is what the
			// left button does.
			if (pointedRow)
			{
				open_row_menu(player, *pointedRow, ctx);
			}
			return true;
		}

		case GameKey::MOUSE_LEFT:
		{
			::Vector2 rawMouse = GetMousePosition();
			int mousePixelX = static_cast<int>(rawMouse.x);
			int mousePixelY = static_cast<int>(rawMouse.y);

			// Click outside the panel = close. The panel is the screen.
			if (mousePixelX < 0 ||
				mousePixelX >= ctx.renderer->get_screen_width() ||
				mousePixelY < 0 ||
				mousePixelY >= ctx.renderer->get_screen_height())
			{
				ctx.messageSystem->message(
					ColorPairId::WHITE_BLACK,
					"Inventory closed.",
					MessageCompletion::FINISHED);
				return false;
			}

			// The Esc hint closes, as its key does.
			const auto is_clicked_escape = [&](const KeyCap& cap)
			{
				return cap.hint.key == KeyName::ESCAPE &&
					cap.contains(mousePixelX, mousePixelY);
			};
			if (std::ranges::any_of(
					InventoryActions::hint_caps(*ctx.renderer, activeScreen),
					is_clicked_escape))
			{
				ctx.messageSystem->message(
					ColorPairId::WHITE_BLACK,
					"Inventory closed.",
					MessageCompletion::FINISHED);
				return false;
			}

			// The tab bar. Its geometry is tab_boxes, the same thing the
			// drawing walks, so a tab cannot be painted in one place and
			// clicked in another.
			if (const auto clickedTab = InventoryActions::tab_at(
					mousePixelX,
					mousePixelY,
					*ctx.renderer))
			{
				switch_to_screen(*clickedTab);
				return true;
			}

			if (const auto direction = arrow_at_pointer(gameRenderer))
			{
				choose_past_edge(*direction, gameRenderer);
				return true;
			}

			if (!pointedRow)
			{
				return true;
			}
			choose_row(*pointedRow);
			if (activeScreen == InventoryScreen::EQUIPMENT)
			{
				handle_enter_equipment(player, ctx);
				return true;
			}
			// A heading holds nothing to use, and that keeps the screen open.
			return handle_enter_item(player, ctx) == AfterUse::STAYS_OPEN;
		}

		default:
		{
			// Letter shortcuts for Backpack/Usables screens
			int charInput = ctx.inputSystem->get_char_input();
			if (activeScreen != InventoryScreen::EQUIPMENT &&
				charInput >= 'a' && charInput <= 'z')
			{
				int letterIndex = charInput - 'a';
				int itemCount = 0;
				for (
					size_t entryIndex = 0; entryIndex < listEntries.size();
					++entryIndex)
				{
					if (listEntries[entryIndex].kind ==
						BackpackEntry::Kind::ITEM)
					{
						if (itemCount == letterIndex)
						{
							listCursor = entryIndex;
							return handle_enter_item(player, ctx) ==
								AfterUse::STAYS_OPEN;
						}
						itemCount++;
					}
				}
			}
			return true;
		}
		}
	}

	void InventoryUI::move_cursor(int step)
	{
		// Above the first row the count wraps around to one past every row.
		size_t row = chosen_row() + step;
		while (row < row_count() && is_heading(row))
		{
			row += step;
		}
		if (row < row_count())
		{
			choose_row(row);
		}
	}

	void InventoryUI::handle_tab_switch(int direction)
	{
		const int current = static_cast<int>(activeScreen);
		const int target = (current + direction + TAB_COUNT) % TAB_COUNT;
		switch_to_screen(static_cast<InventoryScreen>(target));
	}

	void InventoryUI::handle_enter_equipment(Player& player, GameContext& ctx)
	{
		EquipmentSlot slot = SLOT_TABLE[equipmentCursor].slot;
		Item* equipped = player.get_equipped_item(slot);

		if (equipped)
		{
			std::string itemName = std::string(equipped->get_name());
			// Refused by a curse, which says so itself.
			if (!player.unequip_item(slot, ctx))
			{
				return;
			}
			spend_player_action(ctx, TIME_UNITS_PER_ROUND);
			ctx.messageSystem->message(
				ColorPairId::WHITE_BLACK,
				std::format("You unequipped the {}.", itemName),
				MessageCompletion::FINISHED);
		}
		else
		{
			filterMode = true;
			filterSlot = slot;
			activeScreen = InventoryScreen::BACKPACK;
			listCursor = 0;
			scrollOffset = 0;
		}
	}

	InventoryUI::AfterUse InventoryUI::handle_enter_item(
		Player& player,
		GameContext& ctx)
	{
		if (listCursor >= listEntries.size())
		{
			return AfterUse::STAYS_OPEN;
		}

		const auto& entry = listEntries[listCursor];
		if (entry.kind != BackpackEntry::Kind::ITEM || !entry.item)
		{
			return AfterUse::STAYS_OPEN;
		}

		Item* selectedItem = entry.item;
		if (!selectedItem->behavior)
		{
			return AfterUse::STAYS_OPEN;
		}

		// Asked before the use, which destroys a scroll and its behaviour with
		// it.
		const bool playsOutOnTheMap = moves_its_user(*selectedItem->behavior) ||
			targets_creatures(*selectedItem->behavior);
		const bool handsOverToTargeting =
			hands_over_to_targeting(*selectedItem->behavior);

		bool itemUsed =
			use_item(*selectedItem->behavior, *selectedItem, player, ctx);

		// The targeting cursor now on top finishes this use, so the screen
		// beneath it goes when the cursor closes, whether the scroll was aimed
		// or the cursor cancelled.
		if (handsOverToTargeting)
		{
			return AfterUse::CLOSES;
		}

		if (!itemUsed)
		{
			return AfterUse::STAYS_OPEN;
		}

		spend_player_action(ctx, TIME_UNITS_PER_ROUND);

		if (filterMode)
		{
			filterMode = false;
			filterSlot = EquipmentSlot::NONE;
			activeScreen = InventoryScreen::EQUIPMENT;
		}

		return playsOutOnTheMap ? AfterUse::CLOSES : AfterUse::STAYS_OPEN;
	}

	void InventoryUI::switch_to_screen(InventoryScreen screen)
	{
		activeScreen = screen;

		// Leaving the equipment pane ends any slot filter with it: the filtered
		// backpack is a view of one slot, and that slot is no longer what the
		// screen is about.
		if (filterMode && activeScreen == InventoryScreen::EQUIPMENT)
		{
			filterMode = false;
			filterSlot = EquipmentSlot::NONE;
		}

		listCursor = 0;
		scrollOffset = 0;
	}

	// Opens the right-click menu for one row, or opens nothing when the row has
	// no action.
	//
	// Every entry runs what the keyboard runs. The menu seats the cursor on the
	// clicked row and calls the same handler, so there is no second statement
	// of what Use or Drop mean.
	//
	// Capturing this is safe although the menu outlives the call: MenuManager
	// ticks only menus.back(), so while the context menu is on top this screen
	// does not run and cannot close itself out from under it.
	void InventoryUI::open_row_menu(
		Player& player,
		size_t row,
		GameContext& ctx)
	{
		const bool rowHoldsItem = activeScreen == InventoryScreen::EQUIPMENT ?
			player.get_equipped_item(SLOT_TABLE[row].slot) != nullptr :
			!is_heading(row);

		std::vector<std::string> labels =
			InventoryActions::labels_for_row(activeScreen, rowHoldsItem);
		if (labels.empty())
		{
			return;
		}

		// Seat the cursor before the menu opens, so the row the player aimed at
		// is the row the handlers read and the highlight agrees with what the
		// menu is about.
		choose_row(row);

		auto on_select =
			[this, &player, labels](int selected, GameContext& menuCtx)
		{
			if (selected < 0 || selected >= static_cast<int>(labels.size()))
			{
				return;
			}
			const std::string& chosen = labels[static_cast<size_t>(selected)];
			if (chosen == "Drop")
			{
				handle_drop(player, menuCtx);
			}
			else if (chosen == "Unequip" || chosen == "Browse")
			{
				handle_enter_equipment(player, menuCtx);
			}
			else if (
				chosen == "Use" &&
				handle_enter_item(player, menuCtx) == AfterUse::CLOSES)
			{
				// The inventory is beneath this menu and closes with it.
				menu_set_run_false();
			}
		};

		ctx.menus->push_back(
			std::make_unique<ContextMenu>(
				std::move(labels),
				Vector2D{
					CONTEXT_MENU_LEFT,
					row_top_y(line_of(row, scrollOffset)),
				},
				std::move(on_select),
				ctx));
	}

	void InventoryUI::handle_drop(Player& player, GameContext& ctx)
	{
		if (activeScreen == InventoryScreen::EQUIPMENT)
		{
			EquipmentSlot slot = SLOT_TABLE[equipmentCursor].slot;
			Item* equipped = player.get_equipped_item(slot);
			if (!equipped)
			{
				ctx.messageSystem->message(
					ColorPairId::WHITE_BLACK,
					"Nothing to drop.",
					MessageCompletion::FINISHED);
				return;
			}

			std::string itemName = std::string(equipped->get_name());
			uint64_t itemId = equipped->uniqueId;
			if (!player.unequip_item(slot, ctx))
			{
				return;
			}
			// Off the body and onto the floor is one act.
			spend_player_action(ctx, TIME_UNITS_PER_ROUND);

			auto find_by_id = [itemId](const std::unique_ptr<Item>& owned)
			{
				return owned && owned->uniqueId == itemId;
			};
			auto found =
				std::ranges::find_if(player.inventoryData.items, find_by_id);
			if (found != player.inventoryData.items.end())
			{
				player.drop(**found, ctx);
				ctx.messageSystem->message(
					ColorPairId::WHITE_BLACK,
					std::format("You drop the {}.", itemName),
					MessageCompletion::FINISHED);
			}
		}
		else
		{
			if (listCursor >= listEntries.size())
			{
				return;
			}

			const auto& entry = listEntries[listCursor];
			if (entry.kind != BackpackEntry::Kind::ITEM || !entry.item)
			{
				return;
			}

			std::string itemName = std::string(entry.item->get_name());
			player.drop(*entry.item, ctx);
			spend_player_action(ctx, TIME_UNITS_PER_ROUND);
			ctx.messageSystem->message(
				ColorPairId::WHITE_BLACK,
				std::format("You drop the {}.", itemName),
				MessageCompletion::FINISHED);
		}
	}

	// ============================================================
	// Helpers
	// ============================================================

	Item* InventoryUI::get_selected_item() const
	{
		if (activeScreen == InventoryScreen::EQUIPMENT)
		{
			return nullptr;
		}

		if (listCursor < listEntries.size() &&
			listEntries[listCursor].kind == BackpackEntry::Kind::ITEM)
		{
			return listEntries[listCursor].item;
		}

		return nullptr;
	}

} // namespace CppRL
