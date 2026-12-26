#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include <raylib.h>

#include "BaseMenu.h"
#include "EquipmentSlot.h"
#include "ItemClassification.h"
#include "KeyHints.h"

namespace CppRL
{

	class Creature;
	class Item;
	class Player;
	struct GameContext;
	class Renderer;

	// Vertical layout, counted in text rows below the frame's top edge.
	inline constexpr int TAB_ROW = 0;
	inline constexpr int FIRST_CONTENT_ROW = 2;

	inline constexpr std::array<ItemCategory, 15> CATEGORY_ORDER{ {
		ItemCategory::CONSUMABLE,
		ItemCategory::SCROLL,
		ItemCategory::WEAPON,
		ItemCategory::ARMOR,
		ItemCategory::HELMET,
		ItemCategory::SHIELD,
		ItemCategory::GAUNTLETS,
		ItemCategory::BOOTS,
		ItemCategory::CLOAK,
		ItemCategory::GIRDLE,
		ItemCategory::JEWELRY,
		ItemCategory::TOOL,
		ItemCategory::TREASURE,
		ItemCategory::QUEST_ITEM,
		ItemCategory::UNKNOWN,
	} };

	enum class InventoryScreen
	{
		EQUIPMENT,
		BACKPACK,
		USABLES
	};

	// What a right-click offers on an inventory row.
	//
	// The labels only. Every one of them is something the keyboard already
	// does, so the menu moves the cursor to the clicked row and calls the same
	// handler rather than carrying a second copy of what the action means.
	namespace InventoryActions
	{

		// The labels for a row, in the order shown. Empty when the row has
		// nothing to act on, and no menu is opened at all - the rule the map's
		// context menu already follows.
		//
		// Example:
		//   labels_for_row(InventoryScreen::BACKPACK, true);
		//   // -> Use, Drop, Cancel
		//   labels_for_row(InventoryScreen::EQUIPMENT, true);
		//   // -> Unequip, Drop, Cancel
		//   labels_for_row(InventoryScreen::EQUIPMENT, false);
		//   // -> Browse, Cancel
		//   labels_for_row(InventoryScreen::BACKPACK, false);
		//   // -> {}, a category heading
		[[nodiscard]] std::vector<std::string> labels_for_row(
			InventoryScreen screen,
			bool rowHoldsItem);

		// Where one pane tab sits on the tab row.
		struct TabBox
		{
			InventoryScreen screen{ InventoryScreen::EQUIPMENT };
			const char* text{ "" };
			int pixelX{ 0 };
			int width{ 0 };
		};

		// The three tabs, left to right. Drawing paints these and the click
		// test reads these, so the two cannot disagree about where a tab is -
		// which they did: the hit test looked on row 1 while TAB_ROW is 0, and
		// no tab could be clicked at all.
		[[nodiscard]] std::array<TabBox, 3> tab_boxes(const Renderer& renderer);

		// Which pane the pointer is over, or nothing when it is not on a tab.
		//
		// Example:
		//   tab_at(middleOfTheBackpackTab, tabRowY, renderer);   // -> BACKPACK
		//   tab_at(middleOfTheBackpackTab, aContentRowY, r);
		//   // -> nothing, wrong row
		[[nodiscard]] std::optional<InventoryScreen> tab_at(
			int pixelX,
			int pixelY,
			const Renderer& renderer);

		// Where the hints of one pane stand, at the bottom of the window.
		// Drawing paints these and a click asks these.
		//
		// Example:
		//   hint_caps(renderer, InventoryScreen::BACKPACK).back().hint.key;
		//   // -> "Esc"
		[[nodiscard]] std::vector<KeyCap> hint_caps(
			const Renderer& renderer,
			InventoryScreen screen);

		// The pane after this one, wrapping. Tab steps through the panes with
		// the keyboard the way clicking steps through them with the mouse.
		//
		// Example:
		//   next_screen(InventoryScreen::EQUIPMENT);   // -> BACKPACK
		//   next_screen(InventoryScreen::USABLES);     // -> EQUIPMENT
		[[nodiscard]] InventoryScreen next_screen(InventoryScreen screen);

		// Which way a pane's rows go on past the edge of the window.
		enum class ScrollDirection
		{
			UP,
			DOWN,
		};

		// Where a pane's arrow stands that shows there are more rows that way:
		// in the right border, beside the first or the last row shown. Drawing
		// paints it and a click asks for it.
		//
		// Example, for the backpack in a window of 1280 by 704:
		//   scroll_arrow(renderer, InventoryScreen::BACKPACK,
		//       ScrollDirection::UP);
		//   // -> 34 by 32 pixels, from 1216, 128
		[[nodiscard]] Rectangle scroll_arrow(
			const Renderer& renderer,
			InventoryScreen screen,
			ScrollDirection direction);

		// What a pane has to show: how many rows there are and which of them
		// is chosen. topRow is the row that has to be seen with it: the
		// heading right above it, or the chosen row itself.
		struct ShownRows
		{
			size_t rowCount{ 0 };
			size_t chosenRow{ 0 };
			size_t topRow{ 0 };
		};

		// The first row a pane shows. It stays where it was while the chosen
		// row can be seen, moves no further than it must when it cannot, and
		// leaves no line empty while there are rows for it. Where topRow and
		// the chosen row do not both fit, the chosen row is shown.
		//
		// Example, for 15 rows of which 13 fit:
		//   first_shown_row(0, { 15, 12, 12 }, 13);   // -> 0
		//   first_shown_row(0, { 15, 14, 14 }, 13);   // -> 2
		//   first_shown_row(2, { 15, 5, 5 }, 13);     // -> 2
		[[nodiscard]] size_t first_shown_row(
			size_t firstRow,
			const ShownRows& rows,
			size_t rowsThatFit);

		// The heading the backpack lists a category under.
		//
		// Example:
		//   category_name(ItemCategory::BOOTS);     // -> "Boots"
		//   category_name(ItemCategory::UNKNOWN);   // -> "Other"
		[[nodiscard]] std::string category_name(ItemCategory cat);

	} // namespace InventoryActions

	struct BackpackEntry
	{
		enum class Kind
		{
			CATEGORY_HEADER,
			ITEM
		};

		Kind kind{};
		ItemCategory category{};
		std::string headerText{};
		Item* item{};
	};

	class InventoryUI : public BaseMenu
	{
	private:
		// What a use leaves the screen doing. A use that plays out on the map -
		// moving the player, or acting on creatures - closes it, so the map is
		// what the player sees next.
		enum class AfterUse
		{
			STAYS_OPEN,
			CLOSES,
		};

		// State
		InventoryScreen activeScreen{};
		size_t equipmentCursor{};
		size_t listCursor{};
		size_t scrollOffset{};
		bool filterMode{};
		EquipmentSlot filterSlot{};
		Player& playerRef;

		// Flat item list, shared by Backpack and Usables and rebuilt every
		// frame.
		std::vector<BackpackEntry> listEntries;

		// Data building
		void rebuild_item_list(const Player& player, GameContext& ctx);
		// Whether this item may go in this slot. A worn item names its slot in
		// the data and that answer is the only one; the kinds that name none
		// are sorted by what they are.
		bool item_fits_slot(
			const Item& item,
			EquipmentSlot slot,
			const GameContext& ctx) const;
		bool is_usable_category(ItemCategory cat) const;

		// The active pane as one list: its slots, or its headings and items.
		// row_count, chosen_row, choose_row and is_heading are all the rest
		// asks about which pane that is.
		[[nodiscard]] size_t row_count() const;
		[[nodiscard]] size_t chosen_row() const;
		void choose_row(size_t row);
		[[nodiscard]] bool is_heading(size_t row) const;
		// Chooses the next row that is no heading, a step of 1 down or -1 up.
		// At either end the cursor stays.
		void move_cursor(int step);

		// Which rows are on the screen, and which of them the pointer is on.
		// The borders belong to no row.
		void keep_chosen_row_shown(const Renderer& renderer);
		[[nodiscard]] bool has_rows_past(
			InventoryActions::ScrollDirection direction,
			const Renderer& renderer) const;
		[[nodiscard]] std::optional<size_t> row_at_pointer(
			const Renderer& renderer) const;
		[[nodiscard]] std::optional<InventoryActions::ScrollDirection>
		arrow_at_pointer(const Renderer& renderer) const;
		// Chooses the first row past an edge, which brings it in. Called only
		// while has_rows_past says there is one.
		void choose_past_edge(
			InventoryActions::ScrollDirection direction,
			const Renderer& renderer);

		// Rendering (all use Renderer via GameContext)
		void render_tab_bar(GameContext& ctx);
		void render_load(GameContext& ctx);
		void render_equipment_screen(const Player& player, GameContext& ctx);
		void render_item_list_screen(GameContext& ctx);
		void render_scroll_arrows(const Renderer& renderer) const;
		void render_detail_bar(const Player& player, GameContext& ctx);

		ItemCategory get_effective_category(const Item& item) const;

		// Input handling (uses InputSystem via GameContext)
		bool handle_input(Player& player, GameContext& ctx);
		void handle_tab_switch(int direction);
		void handle_enter_equipment(Player& player, GameContext& ctx);
		// Uses the item under the cursor and spends the turn, and says whether
		// the screen closes after it. Nothing under the cursor, or a use
		// refused, keeps it open; a use handed to a targeting cursor closes it
		// whatever the cursor then does.
		[[nodiscard]] AfterUse handle_enter_item(
			Player& player,
			GameContext& ctx);
		void handle_drop(Player& player, GameContext& ctx);
		// Opens the right-click menu for a row that is on the screen, or
		// nothing when that row has no action. Its entries call the same
		// handlers the keyboard does.
		void open_row_menu(Player& player, size_t row, GameContext& ctx);
		// Shows a pane, the backpack and the usables from their top. The slot
		// chosen on the equipment pane stays. Clicking a tab and pressing a
		// key both come here, so they leave the same state behind them.
		void switch_to_screen(InventoryScreen screen);

		// Cursor helpers
		Item* get_selected_item() const;

		void draw_frame(GameContext& ctx);
		void draw_highlight_row(int row, GameContext& ctx);

	public:
		InventoryUI(
			Player& player,
			InventoryScreen startScreen,
			GameContext& ctx);

		void menu(GameContext& ctx) override;
	};

} // namespace CppRL
