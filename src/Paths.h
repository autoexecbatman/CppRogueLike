#pragma once
// file: Paths.h
//
// Single source of truth for all file paths used at runtime.
// Change a path here and it propagates everywhere.

#include <filesystem>
#include <string_view>

namespace CppRL
{

	namespace Paths
	{
		inline constexpr std::string_view LOG = "clog.txt";
		inline constexpr std::string_view SAVE_FILE = "saves/game.sav";

		inline constexpr std::string_view ASSETS_DIR = "assets";
		// The advance comes from the load size in main.cpp rather than from
		// anything in the file. This face is condensed, which is what makes a
		// written-out HUD label fit the stat panel.
		inline constexpr std::string_view FONT = "assets/GUI/Jersey10.ttf";

		inline constexpr std::string_view PREFABS = "data/prefabs.json";
		inline constexpr std::string_view CONTENT_TILES =
			"data/content/tiles.json";
		inline constexpr std::string_view MONSTERS =
			"data/content/monsters.json";
		inline constexpr std::string_view SPELLS = "data/content/spells.json";
		inline constexpr std::string_view BODY_PLANS =
			"data/content/body_plans.json";
		inline constexpr std::string_view ITEMS = "data/content/items.json";
		inline constexpr std::string_view ENHANCED_RULES =
			"data/content/enhanced_rules.json";
		inline constexpr std::string_view ENCOUNTERS =
			"data/content/encounters.json";
		inline constexpr std::string_view TILE_CONFIG =
			"data/tiles/tile_config.json";

		// The printed AD&D 2e ability tables, kept beside the source they were
		// transcribed for.
		inline constexpr std::string_view STRENGTH_TABLE =
			"src/json/strength.json";
		inline constexpr std::string_view DEXTERITY_TABLE =
			"src/json/dexterity.json";
		inline constexpr std::string_view CONSTITUTION_TABLE =
			"src/json/constitution.json";
		inline constexpr std::string_view CHARISMA_TABLE =
			"src/json/charisma.json";
		inline constexpr std::string_view INTELLIGENCE_TABLE =
			"src/json/intelligence.json";
		inline constexpr std::string_view WISDOM_TABLE = "src/json/wisdom.json";

		// Walks upward from cwd until a directory containing "data/" is found,
		// then resolves 'relative' against that root.
		// Handles VS2022 / Ninja CWD mismatch transparently.
		inline std::filesystem::path resolve(std::string_view relative)
		{
			namespace fs = std::filesystem;
			auto dir = fs::current_path();
			for (int levelsUp = 0; levelsUp < 8; ++levelsUp)
			{
				if (fs::is_directory(dir / "data"))
				{
					return dir / relative;
				}
				auto parent = dir.parent_path();
				if (parent == dir)
				{
					break;
				}
				dir = parent;
			}
			return fs::current_path() / relative;
		}
	} // namespace Paths

} // namespace CppRL
