// file: ContentEditor.h
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "ListCursor.h"
#include "TileRef.h"

namespace CppRL
{

	class ContentRegistry;
	class MonsterRegistry;
	class ItemRegistry;
	class Renderer;

	// ContentEditor -- developer tool for assigning sprite tiles to items and
	// monsters.
	//
	// F3           toggle editor
	// Tab          switch Items / Monsters tab
	// Up/Down      navigate entity list
	// Left/Right   cycle sprite sheets
	// Click list   select entity
	// Click tile   assign tile to selected entity
	// Ctrl+S       save to data/content/tiles.json

	class ContentEditor
	{
	private:
		struct Entry
		{
			std::string name;
			std::string itemKey; // for item tab (string key into ItemCreator)
			int entityKey{ 0 }; // for monster tab (MonsterId int cast)
		};

		[[nodiscard]] TileRef current_tile(
			const MonsterRegistry& monsters) const;
		void assign_tile(TileRef tile, MonsterRegistry& monsters);

		void draw_header(const Renderer& renderer);
		void draw_list(
			const Renderer& renderer,
			const MonsterRegistry& monsters,
			int listX,
			int listY,
			int listWidth,
			int listHeight);
		void draw_browser(
			const Renderer& renderer,
			MonsterRegistry& monsters,
			int panelX,
			int panelY,
			int browserWidth,
			int browserHeight);
		void draw_hint_bar(const Renderer& renderer) const;
		// Tab, Up, Down and Ctrl+S. Up and Down move within a screen of
		// `visibleRows`, the rows draw_list draws.
		void handle_keyboard(size_t visibleRows);

		ContentRegistry* contentRegistry{ nullptr };
		bool active{ false };
		int tab{ 0 };
		ListCursor listCursor{};
		int browserSheet{ 0 };
		int browserScroll{ 0 };
		int bufferedChar{ 0 };
		mutable double lastSaveTime{ -10.0 };
		// Why the last save was refused, until one succeeds or the editor
		// closes.
		std::optional<std::string> saveError{};

		std::vector<Entry> itemEntries;
		std::vector<Entry> monsterEntries;

		[[nodiscard]] std::vector<Entry>& active_entries()
		{
			return tab == 0 ? itemEntries : monsterEntries;
		}

		[[nodiscard]] const std::vector<Entry>& active_entries() const
		{
			return tab == 0 ? itemEntries : monsterEntries;
		}

	public:
		// Opens the editor, or saves tiles.json and monsters.json and closes
		// it.
		// A refused save leaves it open once with the reason on the hint bar;
		// closing again leaves, with the edits kept in play but not on disk.
		void toggle(
			ContentRegistry& registry,
			MonsterRegistry& monsters,
			const ItemRegistry& items);

		void set_char_input(int character) noexcept
		{
			bufferedChar = character;
		}

		void update_and_render(
			const Renderer& renderer,
			ContentRegistry& registry,
			MonsterRegistry& monsters);

		[[nodiscard]] bool is_active() const { return active; }

		// Why the last save was refused, or nothing once one succeeds.
		[[nodiscard]] const std::optional<std::string>& save_error()
			const noexcept
		{
			return saveError;
		}
	};

} // namespace CppRL
