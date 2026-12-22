// file: InventoryUI.cpp
//
// The inventory screen: what the player is wearing, what they are carrying, and what
// of it can be used right now.
//
// Three tabs sharing one window. Equipment draws the body's slots and what sits in
// each; Backpack lists everything carried that is not worn, grouped under category
// headers; Usables is the same list with anything unusable dropped. Tab and Shift-Tab
// move between them, the cursor keys move inside one, Enter acts on the row, and a
// detail bar along the bottom describes whatever the cursor is on.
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
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "Actor.h"
#include "CloseButtonArea.h"
#include "Colors.h"
#include "ContextMenu.h"
#include "Creature.h"
#include "DamageInfo.h"
#include "DataManager.h"
#include "Encumbrance.h"
#include "EquipmentSlot.h"
#include "GameContext.h"
#include "InputSystem.h"
#include "InventoryOperations.h"
#include "InventoryUI.h"
#include "ItemClassification.h"
#include "ItemRegistry.h"
#include "MessageSystem.h"
#include "Pickable.h"
#include "Player.h"
#include "PlayerTurn.h"
#include "Renderer.h"
#include "StrengthAttributes.h"
#include "TileConfig.h"
#include "TurnSchedule.h"
#include "WeaponDamageRegistry.h"

namespace CppRL
{

	namespace
	{
		// The row a screen y falls in, for a panel filling the screen. Negative
		// above the first row, which the callers test for rather than clamping.
		// Slack either side of a tab's text, so a click just past the last
		// glyph still counts.
		constexpr int TAB_HIT_PADDING = 4;

		// Where one text row sits, and where a glyph sits inside it. Drawing
		// and mouse hit-testing both go through these, so a click always lands
		// on the row the player can see.
		int row_top_y(int tileSize, int row)
		{
			return panel_text_row_y(0, tileSize, row);
		}

		int row_text_y(int tileSize, int fontSize, int row)
		{
			return row_top_y(tileSize, row) +
				(UI_TEXT_ROW_PITCH - fontSize) / 2;
		}
	} // namespace

	namespace InventoryActions
	{

		std::string value_and_weight(const Item& item)
		{
			if (item.get_value() > 0)
			{
				return std::format(
					" ({} gp, {} lb)",
					item.get_value(),
					item.enhancement.weight);
			}
			return std::format(" ({} lb)", item.enhancement.weight);
		}

		std::array<TabBox, 3> tab_boxes(const Renderer& renderer)
		{
			const int tileSize = renderer.get_tile_size();

			std::array<TabBox, 3> boxes{ {
				{ InventoryScreen::EQUIPMENT, "Equipment", 0, 0 },
				{ InventoryScreen::BACKPACK, "Backpack", 0, 0 },
				{ InventoryScreen::USABLES, "Usables", 0, 0 },
			} };

			// Two tiles in, then one tile of gap between tabs; widths are
			// measured, never counted in characters.
			int pixelX = 2 * tileSize;
			for (TabBox& box : boxes)
			{
				box.width = renderer.measure_text(box.text);
				box.pixelX = pixelX;
				pixelX += box.width + tileSize;
			}
			return boxes;
		}

		std::optional<InventoryScreen> tab_at(
			int pixelX,
			int pixelY,
			const Renderer& renderer)
		{
			const int tileSize = renderer.get_tile_size();
			if (panel_text_row_at_y(0, tileSize, pixelY) != TAB_ROW)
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

	// Tile column the right-click menu opens at. Far enough in that it sits
	// over the rows it is about rather than off the left edge of the panel.
	// Where a row's icon and text begin, in pixels from the left of the screen,
	// and how big the icon is. The icon is under the 32 pixel row pitch so two
	// rows never touch.
	constexpr int ROW_TEXT_X = 192;
	constexpr int ROW_ICON_SIZE = 28;
	constexpr int ROW_ICON_GAP = 6;
	constexpr int ROW_ICON_INSET = 2;

	// How bright an empty slot's symbol is drawn. It is the same art a filled
	// row uses, so the dimming is this number rather than a second set of faded
	// sprites: a full-colour sword at a fifth of its brightness is a
	// sword-shaped socket.
	constexpr Color EMPTY_SLOT_TINT{ 120, 120, 145, 255 };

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

		// Tile column the item menu opens at; a fixed number, not from the
		// layout.
		constexpr int CONTEXT_MENU_ANCHOR_COL = 6;

		int row_at_y(int tileSize, int screenY)
		{
			return panel_text_row_at_y(0, tileSize, screenY);
		}

		// First row of the detail bar, measured back from the bottom of the
		// screen. The content above it gets whatever is left, which is what the
		// list scrolls within.
		int detail_bar_top_row(const Renderer& renderer)
		{
			const int rowsThatFit = panel_text_rows_that_fit(
				renderer.get_screen_height(),
				renderer.get_tile_size(),
				renderer.get_font_size());
			return rowsThatFit - DETAIL_BAR_ROWS;
		}

		int list_content_rows(const Renderer& renderer)
		{
			return detail_bar_top_row(renderer) - FIRST_CONTENT_ROW;
		}

	} // namespace

	int InventoryUI::screen_cols(GameContext& ctx) const
	{
		return ctx.renderer ? ctx.renderer->get_viewport_cols() : 60;
	}

	int InventoryUI::screen_rows(GameContext& ctx) const
	{
		return ctx.renderer ? ctx.renderer->get_viewport_rows() : 34;
	}

	void InventoryUI::draw_frame(GameContext& ctx)
	{
		assert(
			ctx.dataManager &&
			"InventoryUI::draw_frame: called without a dataManager");
		assert(
			ctx.tileConfig &&
			"InventoryUI::draw_frame: called without a tileConfig");
		assert(
			ctx.renderer &&
			"InventoryUI::draw_frame called without a renderer");

		int tileSize = ctx.renderer->get_tile_size();
		int vcols = screen_cols(ctx);
		int screenW = ctx.renderer->get_screen_width();
		int screenH = ctx.renderer->get_screen_height();
		int fontOff = (tileSize - ctx.renderer->get_font_size()) / 2;

		ctx.renderer->draw_frame_pixels(
			Vector2D{ 0, 0 },
			screenW,
			screenH,
			*ctx.tileConfig);

		std::string_view title = "INVENTORY";
		int titleW = ctx.renderer->measure_text(title);
		int titleX = (screenW - titleW) / 2;
		ctx.renderer->draw_text(
			Vector2D{ titleX, fontOff },
			title,
			ColorPairId::YELLOW_BLACK);

		CloseButtonArea closeBtn = CloseButtonArea(*ctx.renderer, vcols);
		ctx.renderer->draw_text(
			Vector2D{ closeBtn.get_x(), closeBtn.get_y() },
			"[X]",
			ColorPairId::RED_BLACK);

		// What the character carries, and the band Table 47 puts that load in.
		const int currentWeight =
			InventoryOperations::get_total_weight(playerRef);
		const int maxWeight =
			InventoryOperations::get_max_weight(playerRef, *ctx.dataManager);
		const StrengthAttributes strengthRow = ctx.dataManager->strength_for(
			playerRef.get_strength(),
			playerRef.get_exceptional_strength());
		const std::optional<EncumbranceBand> band =
			encumbrance_band(currentWeight, strengthRow);

		// Where Table 47 prints no bands the line shows the load alone.
		// Overloaded still shows, from the maximum column every row has, as
		// render_tab_bar's banner does.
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
		ctx.renderer->draw_text(
			Vector2D{ tileSize, fontOff },
			weightInfo,
			band.has_value() ? colour_for(*band) : ColorPairId::WHITE_BLACK);
	}

	// Draw a full-width white highlight bar at the given tile row.
	void InventoryUI::draw_highlight_row(int row, GameContext& ctx)
	{
		assert(
			ctx.renderer &&
			"InventoryUI::draw_highlight_row called without a renderer");

		int tileSize = ctx.renderer->get_tile_size();
		int barX = tileSize;
		int barW = ctx.renderer->get_screen_width() - 2 * tileSize;

		ColorPair pair = ctx.renderer->get_color_pair(ColorPairId::BLACK_WHITE);
		DrawRectangle(
			barX,
			row_top_y(tileSize, row),
			barW,
			UI_TEXT_ROW_PITCH,
			pair.background);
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

		// Closed by a use chosen from the row menu while it was on top: no key
		// is read and nothing drawn, and MenuManager removes the screen after
		// this frame.
		if (!run)
		{
			return;
		}

		ctx.inputSystem->poll();
		if (!handle_input(playerRef, ctx))
		{
			menu_set_run_false();
			return;
		}

		rebuild_item_list(playerRef, ctx);

		draw_frame(ctx);
		render_tab_bar(ctx);

		if (activeScreen == InventoryScreen::EQUIPMENT)
		{
			render_equipment_screen(playerRef, ctx);
		}
		else
		{
			render_item_list_screen(ctx);
		}

		render_detail_bar(playerRef, ctx);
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

		if (listEntries.empty())
		{
			listCursor = 0;
		}
		else
		{
			if (listCursor >= static_cast<int>(listEntries.size()))
			{
				listCursor = static_cast<int>(listEntries.size()) - 1;
			}
			if (listCursor < 0)
			{
				listCursor = 0;
			}
			if (listEntries[listCursor].kind ==
				BackpackEntry::Kind::CATEGORY_HEADER)
			{
				auto next = get_next_item_index(listCursor, 1);
				if (next)
				{
					listCursor = *next;
				}
			}
		}

		int contentHeight = list_content_rows(*ctx.renderer);
		if (scrollOffset > listCursor)
		{
			scrollOffset = listCursor;
		}
		if (listCursor >= scrollOffset + contentHeight)
		{
			scrollOffset = listCursor - contentHeight + 1;
		}
		if (scrollOffset < 0)
		{
			scrollOffset = 0;
		}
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
			ctx.dataManager &&
			"InventoryUI::render_tab_bar: called without a dataManager");

		int tileSize = ctx.renderer->get_tile_size();
		int fontSize = ctx.renderer->get_font_size();
		int fontOff = (tileSize - fontSize) / 2;

		// Draw overloaded warning if inventory exceeds max weight
		if (InventoryOperations::is_overloaded(playerRef, *ctx.dataManager))
		{
			// Table 48 turns a band into a reduced movement rate and this game
			// has no movement rate, so the warning says what being over the
			// maximum does here.
			std::string_view warning = "OVERLOADED! You can pick nothing up.";
			int warningW = ctx.renderer->measure_text(warning);
			int warningX = (screen_cols(ctx) * tileSize - warningW) / 2;
			ctx.renderer->draw_text(
				Vector2D{ warningX, fontOff },
				warning,
				ColorPairId::RED_BLACK);
		}

		int tabY = row_top_y(tileSize, TAB_ROW);
		for (
			const InventoryActions::TabBox& tab :
			InventoryActions::tab_boxes(*ctx.renderer))
		{
			const ColorPairId colorPair = (tab.screen == activeScreen) ?
				ColorPairId::BLACK_WHITE :
				ColorPairId::WHITE_BLACK;

			if (tab.screen == activeScreen)
			{
				ColorPair pair =
					ctx.renderer->get_color_pair(ColorPairId::BLACK_WHITE);
				DrawRectangle(
					tab.pixelX - TAB_HIT_PADDING,
					tabY,
					tab.width + TAB_HIT_PADDING * 2,
					UI_TEXT_ROW_PITCH,
					pair.background);
			}

			ctx.renderer->draw_text(
				Vector2D{ tab.pixelX, row_text_y(tileSize, fontSize, TAB_ROW) },
				tab.text,
				colorPair);
		}
	}

	void InventoryUI::render_equipment_screen(
		const Player& player,
		GameContext& ctx)
	{
		int tileSize = ctx.renderer->get_tile_size();
		int fontSize = ctx.renderer->get_font_size();

		for (int slotIndex = 0; slotIndex < SLOT_COUNT; ++slotIndex)
		{
			const auto& slotInfo = SLOT_TABLE[slotIndex];
			int row = FIRST_CONTENT_ROW + slotIndex;
			bool isCursorRow = (slotIndex == equipmentCursor);

			if (isCursorRow)
			{
				draw_highlight_row(row, ctx);
			}

			const ColorPairId rowColor = isCursorRow ?
				ColorPairId::BLACK_WHITE :
				ColorPairId::WHITE_BLACK;

			const std::string slotLabel = std::format("{:<14}", slotInfo.label);

			Item* equipped = player.get_equipped_item(slotInfo.slot);
			std::string line;
			if (equipped)
			{
				// The item's own map sprite, sized under the row pitch so two
				// rows cannot touch. Drawn before the text, which starts clear
				// of it.
				ctx.renderer->draw_tile_screen_color_sized(
					Vector2D{
						ROW_TEXT_X,
						row_top_y(tileSize, row) + ROW_ICON_INSET,
					},
					ROW_ICON_SIZE,
					equipped->get_display_tile(),
					WHITE);

				line = slotLabel + ": " + std::string(equipped->get_name());

				std::string stats;
				if (equipped->is_weapon())
				{
					stats = format_weapon_info(*equipped);
				}
				else if (equipped->is_armor() || equipped->is_shield())
				{
					stats = format_armor_info(*equipped);
				}
				if (!stats.empty())
				{
					line += " " + stats;
				}
				line += InventoryActions::value_and_weight(*equipped);
			}
			else
			{
				// The slot's symbol, dimmed: an empty row names its slot twice,
				// and the filled rows stay brightest.
				assert(
					ctx.tileConfig &&
					"render_equipment_screen: no tileConfig to read slot symbols from");
				ctx.renderer->draw_tile_screen_color_sized(
					Vector2D{
						ROW_TEXT_X,
						row_top_y(tileSize, row) + ROW_ICON_INSET,
					},
					ROW_ICON_SIZE,
					ctx.tileConfig->get(slot_symbol_key(slotInfo.slot)),
					EMPTY_SLOT_TINT);

				line = slotLabel;
			}

			const ColorPairId textColor =
				(equipped || isCursorRow) ? rowColor : ColorPairId::BLUE_BLACK;
			ctx.renderer->draw_text(
				Vector2D{
					ROW_TEXT_X + ROW_ICON_SIZE + ROW_ICON_GAP,
					row_text_y(tileSize, fontSize, row),
				},
				line,
				textColor);
		}

		if (filterMode)
		{
			int filterY = FIRST_CONTENT_ROW + SLOT_COUNT + 1;
			std::string filterText =
				std::format("FILTER: {}", SLOT_TABLE[equipmentCursor].label);
			ctx.renderer->draw_text(
				Vector2D{
					3 * tileSize,
					row_text_y(tileSize, fontSize, filterY),
				},
				filterText,
				ColorPairId::YELLOW_BLACK);
		}
	}

	void InventoryUI::render_item_list_screen(GameContext& ctx)
	{
		int tileSize = ctx.renderer->get_tile_size();
		int fontSize = ctx.renderer->get_font_size();
		int startY = FIRST_CONTENT_ROW;
		int contentHeight = list_content_rows(*ctx.renderer);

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
			ctx.renderer->draw_text(
				Vector2D{
					3 * tileSize,
					row_text_y(tileSize, fontSize, startY + 1),
				},
				msg,
				ColorPairId::WHITE_BLACK);
			return;
		}

		char nextLetter = 'a';
		int row = startY;

		for (
			int entryIndex = scrollOffset;
			entryIndex < static_cast<int>(listEntries.size()) &&
			(row - startY) < contentHeight;
			++entryIndex)
		{
			const auto& entry = listEntries[entryIndex];
			bool isCursorRow = (entryIndex == listCursor);

			if (isCursorRow)
			{
				draw_highlight_row(row, ctx);
			}

			if (entry.kind == BackpackEntry::Kind::CATEGORY_HEADER)
			{
				const ColorPairId headerColor = isCursorRow ?
					ColorPairId::BLACK_WHITE :
					ColorPairId::YELLOW_BLACK;
				ctx.renderer->draw_text(
					Vector2D{
						3 * tileSize,
						row_text_y(tileSize, fontSize, row),
					},
					entry.headerText,
					headerColor);
			}
			else if (entry.item)
			{
				char letter = (nextLetter <= 'z') ? nextLetter++ : ' ';
				std::string line = std::format(
					"{}) {}",
					letter,
					std::string(entry.item->get_name()));

				std::string stats;
				if (entry.item->is_weapon())
				{
					stats = format_weapon_info(*entry.item);
				}
				else if (entry.item->is_armor() || entry.item->is_shield())
				{
					stats = format_armor_info(*entry.item);
				}
				if (!stats.empty())
				{
					line += " " + stats;
				}

				line += InventoryActions::value_and_weight(*entry.item);

				const ColorPairId itemColor = isCursorRow ?
					ColorPairId::BLACK_WHITE :
					entry.item->actorData.color;
				ctx.renderer->draw_text(
					Vector2D{
						3 * tileSize,
						row_text_y(tileSize, fontSize, row),
					},
					line,
					itemColor);
			}

			row++;
		}

		int totalEntries = static_cast<int>(listEntries.size());
		int arrowX = screen_cols(ctx) * tileSize - 4 * tileSize;
		if (scrollOffset > 0)
		{
			ctx.renderer->draw_text(
				Vector2D{ arrowX, row_text_y(tileSize, fontSize, startY) },
				"^^^",
				ColorPairId::CYAN_BLACK);
		}
		if (scrollOffset + contentHeight < totalEntries)
		{
			ctx.renderer->draw_text(
				Vector2D{
					arrowX,
					row_text_y(tileSize, fontSize, startY + contentHeight - 1),
				},
				"vvv",
				ColorPairId::CYAN_BLACK);
		}
	}

	void InventoryUI::render_detail_bar(const Player& player, GameContext& ctx)
	{
		int tileSize = ctx.renderer->get_tile_size();
		int fontSize = ctx.renderer->get_font_size();
		int detailY = detail_bar_top_row(*ctx.renderer);

		Item* selectedItem = get_selected_item();

		if (!selectedItem && activeScreen == InventoryScreen::EQUIPMENT)
		{
			selectedItem =
				player.get_equipped_item(SLOT_TABLE[equipmentCursor].slot);
		}

		if (selectedItem)
		{
			std::string nameLine = std::string(selectedItem->get_name());

			std::string primaryStat;
			if (selectedItem->is_weapon())
			{
				primaryStat = format_weapon_info(*selectedItem);
			}
			else if (selectedItem->is_armor() || selectedItem->is_shield())
			{
				primaryStat = format_armor_info(*selectedItem);
			}

			if (!primaryStat.empty())
			{
				nameLine += "  " + primaryStat;
			}

			std::string valueStr = format_value_info(*selectedItem);
			if (!valueStr.empty())
			{
				nameLine += "  " + valueStr;
			}

			ctx.renderer->draw_text(
				Vector2D{ tileSize, row_text_y(tileSize, fontSize, detailY) },
				nameLine,
				selectedItem->actorData.color);

			std::string enhStr = format_enhancement_info(*selectedItem);
			std::string statStr = format_stat_bonus_info(*selectedItem);
			std::string line2;
			if (!enhStr.empty())
			{
				line2 = enhStr;
			}
			if (!statStr.empty())
			{
				if (!line2.empty())
				{
					line2 += "  ";
				}
				line2 += statStr;
			}
			if (!line2.empty())
			{
				ctx.renderer->draw_text(
					Vector2D{
						tileSize,
						row_text_y(tileSize, fontSize, detailY + 1),
					},
					line2,
					ColorPairId::WHITE_BLACK);
			}
		}

		const char* keybinds = (activeScreen == InventoryScreen::EQUIPMENT) ?
			"[Enter] Unequip/Browse  [d] Drop  [Left/Right] Switch  [ESC] Close" :
			"[Enter] Use/Equip  [d] Drop  [a-z] Quick Use  [Left/Right] Switch  [ESC] Close";

		// The keybind line is the widest thing on the screen, so it starts one
		// tile in and is cut to what the panel actually holds rather than
		// running under the frame.
		const int keybindWidth = ctx.renderer->get_screen_width() -
			2 * tileSize - PANEL_EDGE_CLEARANCE;
		ctx.renderer->draw_text(
			Vector2D{
				tileSize,
				row_text_y(tileSize, fontSize, detailY + DETAIL_BAR_ROWS - 1),
			},
			ctx.renderer->fit_text_to_width(keybinds, keybindWidth),
			ColorPairId::CYAN_BLACK);
	}

	// ============================================================
	// Format Helpers
	// ============================================================

	std::string InventoryUI::format_weapon_info(const Item& item) const
	{
		DamageInfo damage = WeaponDamageRegistry::get_enhanced_damage_info(
			item.itemKey,
			&item.get_enhancement());
		const Weapon* weapon =
			item.behavior ? std::get_if<Weapon>(&*item.behavior) : nullptr;
		bool ranged = weapon && weapon->is_ranged();
		return std::format(
			"[{} {}]",
			damage.displayRoll,
			ranged ? "rng" : "dmg");
	}

	std::string InventoryUI::format_armor_info(const Item& item) const
	{
		if (!item.behavior)
		{
			return "";
		}
		int acBonus = get_item_ac_bonus(*item.behavior);
		if (acBonus != 0)
		{
			return std::format("[AC {}]", acBonus);
		}
		return "";
	}

	std::string InventoryUI::format_stat_bonus_info(const Item& item) const
	{
		if (!item.behavior)
		{
			return "";
		}

		// Extract stat bonuses from whichever stat-boost type is active
		int str_b = 0, dex_b = 0, con_b = 0, int_b = 0, wis_b = 0, cha_b = 0;
		bool has_stats = false;

		auto extract_stats = [&](const auto& statBoost) -> bool
		{
			using BoostType = std::decay_t<decltype(statBoost)>;
			if constexpr (
				std::is_same_v<BoostType, JewelryAmulet> ||
				std::is_same_v<BoostType, Gauntlets> ||
				std::is_same_v<BoostType, Girdle>)
			{
				str_b = statBoost.strBonus;
				dex_b = statBoost.dexBonus;
				con_b = statBoost.conBonus;
				int_b = statBoost.intBonus;
				wis_b = statBoost.wisBonus;
				cha_b = statBoost.chaBonus;
				return true;
			}
			return false;
		};

		has_stats = std::visit(extract_stats, *item.behavior);

		if (!has_stats)
		{
			return "";
		}

		std::string result;
		auto append_stat = [&result](const char* name, int val)
		{
			if (val != 0)
			{
				if (!result.empty())
				{
					result += " ";
				}
				result += std::format("{} {:+d}", name, val);
			}
		};

		append_stat("STR", str_b);
		append_stat("DEX", dex_b);
		append_stat("CON", con_b);
		append_stat("INT", int_b);
		append_stat("WIS", wis_b);
		append_stat("CHA", cha_b);

		return result;
	}

	std::string InventoryUI::format_enhancement_info(const Item& item) const
	{
		if (!item.is_enhanced())
		{
			return "";
		}

		const auto& enh = item.get_enhancement();
		std::string result;

		if (enh.toHitBonus != 0)
		{
			result += std::format("Hit {:+d}", enh.toHitBonus);
		}
		if (enh.damageBonus != 0)
		{
			if (!result.empty())
			{
				result += " ";
			}
			result += std::format("Dmg {:+d}", enh.damageBonus);
		}
		if (enh.acBonus != 0)
		{
			if (!result.empty())
			{
				result += " ";
			}
			result += std::format("AC {:+d}", enh.acBonus);
		}

		return result;
	}

	std::string InventoryUI::format_value_info(const Item& item) const
	{
		// Weight beside the price, so the bar shows what an item costs against
		// the load limit.
		const int value = item.get_value();
		if (value > 0)
		{
			return std::format(
				"Value: {} gp   Weight: {} lb",
				value,
				item.enhancement.weight);
		}
		return std::format("Weight: {} lb", item.enhancement.weight);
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

		// Hover -- track mouse position every frame so cursor follows the
		// pointer
		if (ctx.renderer)
		{
			int tileSize = ctx.renderer->get_tile_size();
			::Vector2 rawMouse = GetMousePosition();
			int mouseRow = row_at_y(tileSize, static_cast<int>(rawMouse.y));

			if (activeScreen == InventoryScreen::EQUIPMENT)
			{
				int slotIdx = mouseRow - FIRST_CONTENT_ROW;
				if (slotIdx >= 0 && slotIdx < SLOT_COUNT)
				{
					equipmentCursor = slotIdx;
				}
			}
			else
			{
				int entryIdx = (mouseRow - FIRST_CONTENT_ROW) + scrollOffset;
				if (entryIdx >= 0 &&
					entryIdx < static_cast<int>(listEntries.size()) &&
					listEntries[entryIdx].kind == BackpackEntry::Kind::ITEM)
				{
					listCursor = entryIdx;
				}
			}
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
			handle_cursor_up();
			return true;
		}

		case GameKey::DOWN:
		case GameKey::S:
		{
			handle_cursor_down(ctx);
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
			assert(
				ctx.renderer &&
				"InventoryUI::handle_input MOUSE_RIGHT called without a renderer");

			const int tileSize = ctx.renderer->get_tile_size();
			const ::Vector2 rawMouse = GetMousePosition();
			const int mouseRow =
				row_at_y(tileSize, static_cast<int>(rawMouse.y));
			const int detailY = detail_bar_top_row(*ctx.renderer);

			// Outside the rows is not a miss worth answering: a right-click
			// there does nothing rather than closing, because closing is what
			// the left button does.
			if (mouseRow < FIRST_CONTENT_ROW || mouseRow >= detailY)
			{
				return true;
			}

			open_row_menu(player, mouseRow, ctx);
			return true;
		}

		case GameKey::MOUSE_LEFT:
		{
			assert(
				ctx.renderer &&
				"InventoryUI::handle_input MOUSE_LEFT called without a renderer");

			int tileSize = ctx.renderer->get_tile_size();
			::Vector2 rawMouse = GetMousePosition();
			int mousePixelX = static_cast<int>(rawMouse.x);
			int mousePixelY = static_cast<int>(rawMouse.y);
			int mouseRow = row_at_y(tileSize, mousePixelY);

			// Click outside the panel = close. The panel is the screen, so this
			// is a pixel test rather than a tile one.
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

			// Close button [X]
			if (CloseButtonArea(*ctx.renderer, screen_cols(ctx))
					.contains(mousePixelX, mousePixelY))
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

			const int detailY = detail_bar_top_row(*ctx.renderer);

			if (mouseRow < FIRST_CONTENT_ROW || mouseRow >= detailY)
			{
				return true;
			}

			if (activeScreen == InventoryScreen::EQUIPMENT)
			{
				int slotIdx = mouseRow - FIRST_CONTENT_ROW;
				if (slotIdx >= 0 && slotIdx < SLOT_COUNT)
				{
					equipmentCursor = slotIdx;
					handle_enter_equipment(player, ctx);
				}
			}
			else
			{
				int entryIdx = (mouseRow - FIRST_CONTENT_ROW) + scrollOffset;
				if (entryIdx >= 0 &&
					entryIdx < static_cast<int>(listEntries.size()))
				{
					listCursor = entryIdx;
					if (listEntries[entryIdx].kind ==
							BackpackEntry::Kind::ITEM &&
						handle_enter_item(player, ctx) == AfterUse::CLOSES)
					{
						return false;
					}
				}
			}

			return true;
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
					int entryIndex = 0;
					entryIndex < static_cast<int>(listEntries.size());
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

	void InventoryUI::handle_cursor_up()
	{
		if (activeScreen == InventoryScreen::EQUIPMENT)
		{
			if (equipmentCursor > 0)
			{
				equipmentCursor--;
			}
		}
		else
		{
			auto next = get_next_item_index(listCursor, -1);
			if (next)
			{
				listCursor = *next;
				if (listCursor < scrollOffset)
				{
					scrollOffset = listCursor;
				}
			}
		}
	}

	void InventoryUI::handle_cursor_down(GameContext& ctx)
	{
		if (activeScreen == InventoryScreen::EQUIPMENT)
		{
			if (equipmentCursor < SLOT_COUNT - 1)
			{
				equipmentCursor++;
			}
		}
		else
		{
			auto next = get_next_item_index(listCursor, 1);
			if (next)
			{
				listCursor = *next;
				int contentHeight = list_content_rows(*ctx.renderer);
				if (listCursor >= scrollOffset + contentHeight)
				{
					scrollOffset = listCursor - contentHeight + 1;
				}
			}
		}
	}

	void InventoryUI::handle_tab_switch(int direction)
	{
		constexpr int numTabs = 3;
		const int current = static_cast<int>(activeScreen);
		const int target = (current + direction + numTabs) % numTabs;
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
		if (listCursor < 0 ||
			listCursor >= static_cast<int>(listEntries.size()))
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

	void InventoryUI::open_row_menu(
		Player& player,
		int mouseRow,
		GameContext& ctx)
	{
		const bool isEquipment = activeScreen == InventoryScreen::EQUIPMENT;
		const int rowIndex = mouseRow - FIRST_CONTENT_ROW;

		bool rowHoldsItem = false;
		if (isEquipment)
		{
			if (rowIndex < 0 || rowIndex >= SLOT_COUNT)
			{
				return;
			}
			rowHoldsItem =
				player.get_equipped_item(SLOT_TABLE[rowIndex].slot) != nullptr;
		}
		else
		{
			const int entryIndex = rowIndex + scrollOffset;
			if (entryIndex < 0 ||
				entryIndex >= static_cast<int>(listEntries.size()))
			{
				return;
			}
			rowHoldsItem =
				listEntries[entryIndex].kind == BackpackEntry::Kind::ITEM;
		}

		std::vector<std::string> labels =
			InventoryActions::labels_for_row(activeScreen, rowHoldsItem);
		if (labels.empty())
		{
			return;
		}

		// Seat the cursor before the menu opens, so the row the player aimed at
		// is the row the handlers read and the highlight agrees with what the
		// menu is about.
		if (isEquipment)
		{
			equipmentCursor = rowIndex;
		}
		else
		{
			listCursor = rowIndex + scrollOffset;
		}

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
				// This menu is on top, so the inventory closes on its own next
				// frame.
				menu_set_run_false();
			}
		};

		ctx.menus->push_back(
			std::make_unique<ContextMenu>(
				std::move(labels),
				CONTEXT_MENU_ANCHOR_COL,
				mouseRow,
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
			if (listCursor < 0 ||
				listCursor >= static_cast<int>(listEntries.size()))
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

	std::optional<int> InventoryUI::get_next_item_index(
		int from,
		int direction) const
	{
		int idx = from + direction;
		while (idx >= 0 && idx < static_cast<int>(listEntries.size()))
		{
			if (listEntries[idx].kind == BackpackEntry::Kind::ITEM)
			{
				return idx;
			}
			idx += direction;
		}
		return std::nullopt;
	}

	Item* InventoryUI::get_selected_item() const
	{
		if (activeScreen == InventoryScreen::EQUIPMENT)
		{
			return nullptr;
		}

		if (listCursor >= 0 &&
			listCursor < static_cast<int>(listEntries.size()) &&
			listEntries[listCursor].kind == BackpackEntry::Kind::ITEM)
		{
			return listEntries[listCursor].item;
		}

		return nullptr;
	}

} // namespace CppRL
