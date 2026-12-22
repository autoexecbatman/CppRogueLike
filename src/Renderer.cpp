// file: Renderer.cpp
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <format>
#include <string>
#include <string_view>

#include <raylib.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <rlgl.h>
#endif

#include "AdventurerLayer.h"
#include "Colors.h"
#include "Creature.h"
#include "DungeonSheet.h"
#include "EquipmentSlot.h"
#include "Facing.h"
#include "FighterSheet.h"
#include "Item.h"
#include "ItemClassification.h"
#include "PlayerMotion.h"
#include "Renderer.h"
#include "TileConfig.h"
#include "TileRef.h"

namespace CppRL
{

	// Rendered tile sizes the player can step through. 64 matches the native
	// cell size of the regenerated sheets, so their art draws unscaled.
	constexpr std::array<int, 6> ZOOM_LEVELS{ 16, 24, 32, 48, 64, 96 };

	// Local color constants (raylib macros are #undef'd in Renderer.h)
	constexpr Color RL_WHITE = { 255, 255, 255, 255 };
	constexpr Color RL_BLACK = { 0, 0, 0, 255 };
	constexpr Color RL_RED = { 230, 41, 55, 255 };
	constexpr Color RL_GREEN = { 0, 228, 48, 255 };
	constexpr Color RL_BLUE = { 0, 121, 241, 255 };
	constexpr Color RL_YELLOW = { 253, 249, 0, 255 };
	constexpr Color RL_MAGENTA = { 255, 0, 255, 255 };

	namespace
	{
		// The adventurer's shadow: an ellipse centred this far down its
		// tile, with these half widths, in tiles.
		constexpr float SHADOW_CENTRE_DOWN_TILES{ 0.89f };
		constexpr float SHADOW_HALF_WIDTH_TILES{ 0.24f };
		constexpr float SHADOW_HALF_HEIGHT_TILES{ 0.074f };
		constexpr Color SHADOW_COLOUR{ 12, 8, 6, 132 };

		// What a frame paints behind its border tiles. This is the colour the
		// GUI_FRAME_* sprites fill their own 56-pixel bodies with, measured off
		// a render: while the two differed, every border tile read as a band
		// across the panel it enclosed. One name, so a frame cannot disagree
		// with its own art.
		constexpr Color FRAME_FILL{ 20, 12, 28, 255 };

		// Each pair's two colours, in ALL_COLOR_PAIR's order, so the name and
		// the colours are one row rather than a constant here and an index
		// there. Adding a pair to the enum without a colour here fails the
		// static_assert below.
		constexpr Color PAIR_CYAN{ 0, 255, 255, 255 };
		constexpr Color PAIR_BROWN{ 128, 77, 0, 255 };
		constexpr Color PAIR_DIM_GREEN{ 0, 102, 0, 255 };

		constexpr std::array<ColorPair, ALL_COLOR_PAIR.size()> PAIR_COLORS = { {
			{ RL_WHITE, RL_BLACK }, // WHITE_BLACK
			{ RL_WHITE, RL_RED }, // WHITE_RED
			{ RL_WHITE, RL_BLUE }, // WHITE_BLUE
			{ RL_WHITE, PAIR_DIM_GREEN }, // WHITE_GREEN
			{ RL_BLACK, RL_WHITE }, // BLACK_WHITE
			{ RL_BLACK, RL_GREEN }, // BLACK_GREEN
			{ RL_BLACK, RL_YELLOW }, // BLACK_YELLOW
			{ RL_BLACK, RL_RED }, // BLACK_RED
			{ RL_RED, RL_BLACK }, // RED_BLACK
			{ RL_GREEN, RL_BLACK }, // GREEN_BLACK
			{ RL_YELLOW, RL_BLACK }, // YELLOW_BLACK
			{ RL_BLUE, RL_BLACK }, // BLUE_BLACK
			{ PAIR_CYAN, RL_BLACK }, // CYAN_BLACK
			{ RL_MAGENTA, RL_BLACK }, // MAGENTA_BLACK
			{ PAIR_CYAN, RL_BLUE }, // CYAN_BLUE
			{ RL_RED, RL_WHITE }, // RED_WHITE
			{ RL_GREEN, RL_YELLOW }, // GREEN_YELLOW
			{ RL_GREEN, RL_MAGENTA }, // GREEN_MAGENTA
			{ RL_RED, RL_YELLOW }, // RED_YELLOW
			{ RL_GREEN, RL_RED }, // GREEN_RED
			{ PAIR_BROWN, RL_BLACK }, // BROWN_BLACK
			{ PAIR_DIM_GREEN, RL_BLACK }, // DIM_GREEN_BLACK
		} };

		static_assert(
			PAIR_COLORS.size() == ALL_COLOR_PAIR.size(),
			"every colour pair needs its two colours and no more");
		// Whether a sheet is one image, or two frames the renderer alternates
		// between.
		enum class SheetFrames
		{
			STATIC,
			ANIMATED,
		};

		// One DawnLike sheet: the id it is drawn by, its name, and where its
		// image lives under the DawnLike folder. An animated sheet reads
		// <path>0.png and <path>1.png; a static one reads <path>.png.
		struct SheetSource
		{
			// The id tiles name this sheet by.
			TileSheet id{ TileSheet::SHEET_FLOOR };
			// The sheet's own name, as the renderer reports it.
			std::string_view name{};
			// The image's path under DawnLike, with no frame digit or
			// extension.
			std::string_view path{};
			// The side of one tile in the image, in pixels.
			int cellSize{ 0 };
			// One image, or two frames drawn in turn.
			SheetFrames frames{ SheetFrames::STATIC };
		};

		// Every sheet load_dawnlike loads, in the order it loads them. A new
		// sheet is a new row. The enumerators are named bare only inside this
		// namespace.
		namespace dawnlike_sheets
		{
			using enum TileSheet;
			using enum SheetFrames;

			constexpr auto ALL = std::to_array<SheetSource>({
				// Objects
				{ SHEET_FLOOR, "Floor", "Objects/Floor", 64, STATIC },
				{ SHEET_WALL, "Wall", "Objects/Wall", 64, STATIC },
				{ SHEET_DUNGEON, "Dungeon", "Objects/Dungeon", 64, STATIC },
				{ SHEET_DOOR0, "Door0", "Objects/Door0", 64, STATIC },
				{ SHEET_DECOR0, "Decor0", "Objects/Decor0", 64, STATIC },
				{ SHEET_EFFECT0, "Effect0", "Objects/Effect0", 64, STATIC },
				{ SHEET_TILE, "Tile", "Objects/Tile", 64, STATIC },
				{ SHEET_PIT0, "Pit0", "Objects/Pit", 64, ANIMATED },
				{ SHEET_GUI0, "GUI0", "GUI/GUI", 16, ANIMATED },

				// Characters
				// The bestiary packs all facings and frames into one sheet.
				{
					SHEET_BESTIARY,
					"Bestiary",
					"Characters/Bestiary",
					64,
					STATIC,
				},
				{ SHEET_PLAYER0, "Player0", "Characters/Player", 64, ANIMATED },
				{
					SHEET_HUMANOID0,
					"Humanoid0",
					"Characters/Humanoid",
					64,
					ANIMATED,
				},
				{
					SHEET_REPTILE0,
					"Reptile0",
					"Characters/Reptile",
					64,
					ANIMATED,
				},
				{ SHEET_PEST0, "Pest0", "Characters/Pest", 64, ANIMATED },
				{ SHEET_DOG0, "Dog0", "Characters/Dog", 64, ANIMATED },
				{ SHEET_AVIAN0, "Avian0", "Characters/Avian", 64, ANIMATED },
				{ SHEET_UNDEAD0, "Undead0", "Characters/Undead", 64, ANIMATED },
				{
					SHEET_QUADRAPED0,
					"Quadraped0",
					"Characters/Quadraped",
					16,
					ANIMATED,
				},
				{ SHEET_DEMON0, "Demon0", "Characters/Demon", 64, ANIMATED },
				{ SHEET_MISC0, "Misc0", "Characters/Misc", 64, ANIMATED },

				// Items (static -- no animation frames)
				{ SHEET_POTION, "Potion", "Items/Potion", 16, STATIC },
				{ SHEET_SCROLL, "Scroll", "Items/Scroll", 16, STATIC },
				{ SHEET_SHORT_WEP, "ShortWep", "Items/ShortWep", 16, STATIC },
				{ SHEET_MED_WEP, "MedWep", "Items/MedWep", 16, STATIC },
				{ SHEET_LONG_WEP, "LongWep", "Items/LongWep", 16, STATIC },
				{ SHEET_ARMOR, "Armor", "Items/Armor", 16, STATIC },
				{ SHEET_SHIELD, "Shield", "Items/Shield", 16, STATIC },
				{ SHEET_HAT, "Hat", "Items/Hat", 16, STATIC },
				{ SHEET_RING, "Ring", "Items/Ring", 16, STATIC },
				{ SHEET_AMULET_ITEM, "Amulet", "Items/Amulet", 64, STATIC },
				{ SHEET_FOOD, "Food", "Items/Food", 16, STATIC },
				{ SHEET_FLESH, "Flesh", "Items/Flesh", 64, STATIC },
				{ SHEET_MONEY, "Money", "Items/Money", 64, STATIC },

				// Item sheets
				{ SHEET_AMMO, "Ammo", "Items/Ammo", 16, STATIC },
				{ SHEET_WAND, "Wand", "Items/Wand", 16, STATIC },
				{ SHEET_BOOK, "Book", "Items/Book", 16, STATIC },
				{ SHEET_BOOT, "Boot", "Items/Boot", 16, STATIC },
				{ SHEET_GLOVE, "Glove", "Items/Glove", 16, STATIC },
				{ SHEET_KEY, "Key", "Items/Key", 16, STATIC },
				{ SHEET_LIGHT, "Light", "Items/Light", 16, STATIC },
				{ SHEET_TOOL, "Tool", "Items/Tool", 16, STATIC },
				{ SHEET_ROCK, "Rock", "Items/Rock", 16, STATIC },
				{ SHEET_MUSIC, "Music", "Items/Music", 16, STATIC },
				{ SHEET_CHEST0, "Chest0", "Items/Chest", 64, ANIMATED },

				// Generated item sheet: every item in items.json on one 64px
				// grid, 8 columns by 15 rows. Static, because items do not
				// animate.
				{ SHEET_ITEMS, "Items", "Items/Items", 64, STATIC },
				{ SHEET_SLOTS, "Slots", "GUI/Slots", 64, STATIC },
				{ SHEET_FRAME, "Frame", "GUI/Frame", 64, STATIC },
				{ SHEET_BARS, "Bars", "GUI/Bars", GUI_BARS_CELL_SIZE, STATIC },

				// Further character sheets
				{ SHEET_SLIME0, "Slime0", "Characters/Slime", 16, ANIMATED },
				{ SHEET_CAT0, "Cat0", "Characters/Cat", 16, ANIMATED },
				{ SHEET_RODENT0, "Rodent0", "Characters/Rodent", 16, ANIMATED },
				{ SHEET_PLANT0, "Plant0", "Characters/Plant", 16, ANIMATED },
				{
					SHEET_ELEMENTAL0,
					"Elemental0",
					"Characters/Elemental",
					16,
					ANIMATED,
				},
				{
					SHEET_AQUATIC0,
					"Aquatic0",
					"Characters/Aquatic",
					16,
					ANIMATED,
				},

				// Further object sheets
				{ SHEET_ORE0, "Ore0", "Objects/Ore", 16, ANIMATED },
				{ SHEET_HILL0, "Hill0", "Objects/Hill", 16, ANIMATED },
				{ SHEET_TREE0, "Tree0", "Objects/Tree", 16, ANIMATED },
				{ SHEET_GROUND0, "Ground0", "Objects/Ground", 16, ANIMATED },
				// Generated trap art: three types at 64px, armed on row 0 and
				// sprung on row 1. Static, since a trap does not animate and a
				// generated second frame boils.
				{ SHEET_TRAP0, "Trap0", "Objects/Trap0", 64, STATIC },
				{ SHEET_FENCE, "Fence", "Objects/Fence", 16, STATIC },
				{ SHEET_MAP0, "Map0", "Objects/Map", 16, ANIMATED },
			});
		} // namespace dawnlike_sheets

	} // namespace

	constexpr double animInterval = 0.5;

	constexpr std::size_t sheet_idx(TileSheet sheet) noexcept
	{
		return static_cast<std::size_t>(sheet);
	}

	// DawnLike uses magenta (255,0,255) as the transparency key.
	// Load a PNG, replace magenta pixels with alpha=0, return as Texture2D.
	Texture2D load_dawnlike_texture(std::string_view path)
	{
		std::string path_str(path);
		Image image = LoadImage(path_str.c_str());
		if (image.data == nullptr)
		{
			return Texture2D{};
		}
		ImageColorReplace(&image, RL_MAGENTA, Color{ 0, 0, 0, 0 });
		Texture2D texture = LoadTextureFromImage(image);
		SetTextureFilter(texture, TEXTURE_FILTER_POINT);
		UnloadImage(image);
		return texture;
	}

	void Renderer::init()
	{
#ifdef __EMSCRIPTEN__
		// Query the actual browser window size and snap to tile grid so no
		// partial tiles appear at the edges.
		{
			int rawWidth = EM_ASM_INT({ return window.innerWidth; });
			int rawHeight = EM_ASM_INT({ return window.innerHeight; });
			InitWindow(
				(rawWidth / tileSize) * tileSize,
				(rawHeight / tileSize) * tileSize,
				"C++RogueLike");
		}
		// Browser rAF drives timing -- disable raylib's internal
		// WaitTime/emscripten_sleep.
		SetTargetFPS(0);
#else
		// Create initial window to query monitor
		InitWindow(800, 600, "C++RogueLike");
		SetTargetFPS(60);
		SetExitKey(0);

		// Ask for the monitor's size; the window raylib reports can be smaller.
		int monitor = GetCurrentMonitor();
		SetWindowSize(GetMonitorWidth(monitor), GetMonitorHeight(monitor));
		SetWindowPosition(0, 0);
		// ToggleFullscreen();  // DISABLED FOR DEBUGGING
#endif

		init_color_pairs();

		lightMask = LoadRenderTexture(get_screen_width(), get_screen_height());
		lightMaskLoaded = (lightMask.id > 0);

		initialized = true;
	}

	void Renderer::shutdown()
	{
		for (Texture2D& texture : fighterSheets)
		{
			if (texture.id)
			{
				UnloadTexture(texture);
				texture = {};
			}
		}
		if (adventurer.id)
		{
			UnloadTexture(adventurer);
			adventurer = {};
		}
		for (SpriteSheet& sheet : sheets)
		{
			if (sheet.loaded)
			{
				UnloadTexture(sheet.frame0);
				if (sheet.animated)
				{
					UnloadTexture(sheet.frame1);
				}
				sheet.loaded = false;
			}
		}
		sheetsLoaded = false;

		if (fontLoaded)
		{
			UnloadFont(gameFont);
			fontLoaded = false;
		}

		if (lightMaskLoaded)
		{
			UnloadRenderTexture(lightMask);
			lightMaskLoaded = false;
		}

		if (initialized)
		{
			CloseWindow();
			initialized = false;
		}
	}

	void Renderer::load_sheet(
		TileSheet id,
		std::string_view name,
		std::string_view path0,
		std::string_view path1,
		int cellSize)
	{
		auto& sheet = sheets[sheet_idx(id)];
		sheet.name = name;
		sheet.cellSize = cellSize;
		sheet.frame0 = load_dawnlike_texture(path0);
		sheet.frame1 = load_dawnlike_texture(path1);
		sheet.tilesPerRow = sheet.frame0.width / cellSize;
		sheet.tilesPerCol = sheet.frame0.height / cellSize;
		sheet.animated = (sheet.frame1.id > 0);
		sheet.loaded = (sheet.frame0.id > 0);
	}

	void Renderer::load_sheet_static(
		TileSheet id,
		std::string_view name,
		std::string_view path,
		int cellSize)
	{
		auto& sheet = sheets[sheet_idx(id)];
		sheet.name = name;
		sheet.cellSize = cellSize;
		sheet.frame0 = load_dawnlike_texture(path);
		sheet.frame1 = sheet.frame0;
		sheet.tilesPerRow = sheet.frame0.width / cellSize;
		sheet.tilesPerCol = sheet.frame0.height / cellSize;
		sheet.animated = false;
		sheet.loaded = (sheet.frame0.id > 0);
	}

	int Renderer::get_sheet_cols(TileSheet sheet) const
	{
		if (sheet_idx(sheet) >= sheets.size())
		{
			return 0;
		}
		return sheets[sheet_idx(sheet)].tilesPerRow;
	}

	int Renderer::get_sheet_cell_size(TileSheet sheet) const
	{
		if (sheet_idx(sheet) >= sheets.size())
		{
			return SPRITE_SIZE;
		}
		return sheets[sheet_idx(sheet)].cellSize;
	}

	int Renderer::get_sheet_rows(TileSheet sheet) const
	{
		if (sheet_idx(sheet) >= sheets.size())
		{
			return 0;
		}
		return sheets[sheet_idx(sheet)].tilesPerCol;
	}

	bool Renderer::sheet_is_loaded(TileSheet sheet) const
	{
		if (sheet_idx(sheet) >= sheets.size())
		{
			return false;
		}
		return sheets[sheet_idx(sheet)].loaded;
	}

	std::string_view Renderer::get_sheet_name(TileSheet sheet) const
	{
		if (sheet_idx(sheet) >= sheets.size())
		{
			return {};
		}
		return sheets[sheet_idx(sheet)].name;
	}

	int Renderer::get_loaded_sheet_count() const
	{
		int count = 0;
		for (const auto& sheet : sheets)
		{
			if (sheet.loaded)
			{
				++count;
			}
		}
		return count;
	}

	void Renderer::load_dawnlike(std::string_view basePath)
	{
		std::string base(basePath);
		if (!base.empty() && base.back() != '/')
		{
			base += '/';
		}

		for (const SheetSource& source : dawnlike_sheets::ALL)
		{
			if (source.frames == SheetFrames::ANIMATED)
			{
				const std::string frame0Path =
					std::format("{}{}0.png", base, source.path);
				const std::string frame1Path =
					std::format("{}{}1.png", base, source.path);
				load_sheet(
					source.id,
					source.name,
					frame0Path,
					frame1Path,
					source.cellSize);
			}
			else
			{
				const std::string path =
					std::format("{}{}.png", base, source.path);
				load_sheet_static(
					source.id,
					source.name,
					path,
					source.cellSize);
			}
		}

		adventurer = load_dawnlike_texture(base + "Characters/Adventurer.png");
		// The fighter's sheets are smooth art, so they mipmap and filter.
		for (std::size_t index = 0; index < fighterSheets.size(); ++index)
		{
			const auto sheet =
				static_cast<FighterSheet>(index % FIGHTER_SHEET_COUNT);
			const std::string path = base + "Characters/" +
				fighter_sheet_file(sheet, index >= FIGHTER_SHEET_COUNT);
			Texture2D& texture = fighterSheets.at(index);
			texture = LoadTexture(path.c_str());
			if (texture.id)
			{
				GenTextureMipmaps(&texture);
				SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
			}
		}
		motion = {};
		sheetsLoaded = true;
	}

	void Renderer::load_font(std::string_view fontPath, int size)
	{
		fontSize = size;
		gameFont = LoadFontEx(fontPath.data(), size, nullptr, 256);
		fontLoaded = (gameFont.glyphCount > 0);
		if (fontLoaded)
		{
			SetTextureFilter(gameFont.texture, TEXTURE_FILTER_POINT);
		}
	}

	void Renderer::add_trauma(float amount)
	{
		shakeTrauma = std::min(1.0f, shakeTrauma + amount);
	}

	void Renderer::begin_frame()
	{
		assert(!frameOpen && "begin_frame: a frame is already open");
		frameOpen = true;

		// Decay trauma and compute shake offsets
		shakeTrauma = std::max(0.0f, shakeTrauma - GetFrameTime() * 3.0f);
		float magnitude = shakeTrauma * shakeTrauma;
		if (magnitude > 0.01f)
		{
			float time = static_cast<float>(GetTime());
			shakeOffset.x =
				static_cast<int>(std::sin(time * 57.3f) * magnitude * 8.0f);
			shakeOffset.y =
				static_cast<int>(std::cos(time * 43.1f) * magnitude * 8.0f);
		}
		else
		{
			shakeOffset = {};
		}

		double now = GetTime();
		if (now - lastAnimToggle >= animInterval)
		{
			currentAnimFrame = 1 - currentAnimFrame;
			lastAnimToggle = now;
		}

		BeginDrawing();
		ClearBackground(RL_BLACK);
	}

	void Renderer::end_frame()
	{
		assert(frameOpen && "end_frame: no frame is open");
		frameOpen = false;

#ifdef __EMSCRIPTEN__
		// Flush, then poll, then swap: the swap may yield, and a poll after it
		// can see prev=curr=1 and lose IsKeyPressed for good. Events arriving
		// during the yield are read next frame.
		rlDrawRenderBatchActive();
		PollInputEvents();
		SwapScreenBuffer();
#else
		EndDrawing();
#endif
	}

	void Renderer::begin_light_mask()
	{
		if (!lightMaskLoaded)
		{
			return;
		}
		BeginTextureMode(lightMask);
		ClearBackground(RL_BLACK);
	}

	void Renderer::add_light_quad(int screenX, int screenY, Color tileColor)
	{
		if (!lightMaskLoaded)
		{
			return;
		}
		int flippedY = lightMask.texture.height - screenY - tileSize;
		DrawRectangle(screenX, flippedY, tileSize, tileSize, tileColor);
	}

	void Renderer::apply_light_mask()
	{
		if (!lightMaskLoaded)
		{
			return;
		}
		EndTextureMode();
		BeginBlendMode(BLEND_MULTIPLIED);
		DrawTexture(lightMask.texture, 0, 0, RL_WHITE);
		EndBlendMode();
	}

	void Renderer::play_action(PlayerAction action, Vector2D from, Vector2D to)
	{
		motion.start(action, from, to, IsWindowReady() ? GetTime() : 0.0);
	}

	const PlayerMotion& Renderer::get_player_motion() const
	{
		return motion;
	}

	const Texture2D& Renderer::fighter_texture(
		FighterSheet sheet,
		bool isPlate) const
	{
		const std::size_t first = isPlate ? FIGHTER_SHEET_COUNT : 0;
		return fighterSheets.at(first + static_cast<std::size_t>(sheet));
	}

	bool Renderer::draw_adventurer(const Creature& player)
	{
		const TileRef tile = player.get_display_tile();
		if (!adventurer.id || tile.sheet != TileSheet::SHEET_PLAYER0 ||
			tile.col < 0 || tile.col > 3 || (tile.row != 0 && tile.row != 2))
		{
			motion = {};
			return false;
		}

		const Vector2D pos = player.position;
		const double now = GetTime();
		const WalkFrame walk = motion.update(pos, now);
		const Facing facing = motion.facing;

		// The 68px cells include two pixels of padding around the 64px figure.
		const float size = static_cast<float>(tileSize);
		const float height = tile.row == 2 ? size * DWARF_SPRITE_HEIGHT : size;
		const float x = static_cast<float>(pos.x * tileSize - camera.x);
		const float y = static_cast<float>(pos.y * tileSize - camera.y);
		const Rectangle dest{ x, y + size - height, size, height };
		DrawEllipse(
			static_cast<int>(x + size / 2),
			static_cast<int>(y + size * SHADOW_CENTRE_DOWN_TILES),
			size * SHADOW_HALF_WIDTH_TILES,
			size * SHADOW_HALF_HEIGHT_TILES,
			SHADOW_COLOUR);

		// With a sheet missing, the fighter draws in layers like the rest.
		const bool isFighterLoaded = std::ranges::all_of(
			fighterSheets,
			[](const Texture2D& texture) { return texture.id != 0; });
		if (tile.col == 0 && isFighterLoaded)
		{
			draw_fighter(player, dest, walk, now);
			return true;
		}

		// A left-hand weapon draws the right-hand layer mirrored.
		auto draw = [&](AdventurerLayer layer, bool mirror)
		{
			const int row = mirror ? facing.mirrored().row() : facing.row();
			const int column =
				mirror ? walk.mirrored().column() : walk.column();
			Rectangle source = adventurer_cell(layer, column, row);
			if (mirror)
			{
				source.width = -source.width;
			}
			DrawTexturePro(adventurer, source, dest, {}, 0, RL_WHITE);
		};
		auto worn = [&](EquipmentSlot slot)
		{
			return player.get_equipped_item(slot);
		};
		auto hand = [&](EquipmentSlot slot)
		{
			const Item* item = worn(slot);
			if (!item)
			{
				return;
			}
			const bool left = slot == EquipmentSlot::LEFT_HAND;
			if (item->is_shield())
			{
				AdventurerLayer shield = AdventurerLayer::SHIELD;
				if (item->itemKey == "small_shield")
				{
					shield = AdventurerLayer::BUCKLER;
				}
				draw(shield, false);
				return;
			}
			switch (item->itemClass)
			{
			case ItemClass::SWORD:
			case ItemClass::GREAT_SWORD:
				draw(AdventurerLayer::SWORD, left);
				break;
			case ItemClass::DAGGER:
				draw(AdventurerLayer::DAGGER, left);
				break;
			case ItemClass::AXE:
				draw(AdventurerLayer::AXE, left);
				break;
			case ItemClass::MACE:
				if (item->itemKey == "club")
				{
					draw(AdventurerLayer::CLUB, left);
				}
				else
				{
					draw(AdventurerLayer::MACE, left);
				}
				break;
			case ItemClass::HAMMER:
				draw(AdventurerLayer::HAMMER, left);
				break;
			case ItemClass::STAFF:
				draw(AdventurerLayer::STAFF, left);
				break;
			default:
				break;
			}
		};
		auto back = [&]()
		{
			if (worn(EquipmentSlot::CLOAK))
			{
				draw(AdventurerLayer::CLOAK, false);
			}
			if (const Item* item = worn(EquipmentSlot::MISSILE_WEAPON))
			{
				if (item->itemClass == ItemClass::BOW)
				{
					draw(AdventurerLayer::BOW, false);
				}
				if (item->itemClass == ItemClass::CROSSBOW)
				{
					draw(AdventurerLayer::CROSSBOW, false);
				}
			}
		};

		const bool backVisible = facing.shows_back();
		const bool rightVisible = facing.is_right_arm_near();
		const bool leftVisible = facing.is_left_arm_near();
		if (!backVisible)
		{
			back();
		}
		if (!rightVisible)
		{
			hand(EquipmentSlot::RIGHT_HAND);
		}
		if (!leftVisible)
		{
			hand(EquipmentSlot::LEFT_HAND);
		}

		// Unarmoured, the wizard wears a robe and the rest a tunic.
		AdventurerLayer body =
			tile.col == 3 ? AdventurerLayer::ROBE : AdventurerLayer::TUNIC;
		switch (armor_look(worn(EquipmentSlot::BODY)))
		{
		case ArmorLook::NONE:
			break;
		case ArmorLook::LEATHER:
			body = AdventurerLayer::LEATHER;
			break;
		case ArmorLook::CHAIN:
			body = AdventurerLayer::CHAIN;
			break;
		case ArmorLook::PLATE:
			body = AdventurerLayer::PLATE;
			break;
		}
		draw(body, false);
		if (worn(EquipmentSlot::BOOTS))
		{
			draw(AdventurerLayer::BOOTS, false);
		}
		if (!backVisible && worn(EquipmentSlot::GIRDLE))
		{
			draw(AdventurerLayer::BELT, false);
		}
		if (!backVisible && worn(EquipmentSlot::NECK))
		{
			draw(AdventurerLayer::AMULET, false);
		}
		if (worn(EquipmentSlot::HEAD))
		{
			draw(AdventurerLayer::HELM, false);
		}
		else if (tile.col == 1)
		{
			draw(AdventurerLayer::HOOD, false);
		}
		else if (tile.col == 2)
		{
			draw(AdventurerLayer::COIF, false);
		}
		else if (tile.col == 3)
		{
			draw(AdventurerLayer::COWL, false);
		}
		if (backVisible)
		{
			back();
		}
		if (rightVisible)
		{
			hand(EquipmentSlot::RIGHT_HAND);
		}
		if (leftVisible)
		{
			hand(EquipmentSlot::LEFT_HAND);
		}
		if (worn(EquipmentSlot::GAUNTLETS))
		{
			draw(AdventurerLayer::GLOVES, false);
		}
		return true;
	}

	void Renderer::draw_tile(Vector2D gridPos, TileRef tile, Color tint) const
	{
		assert(
			sheetsLoaded &&
			"Renderer::draw_tile: called before load_dawnlike loaded the sheets");
		if (!tile.is_valid())
		{
			return;
		}

		assert(
			sheet_idx(tile.sheet) < sheets.size() &&
			"Renderer::draw_tile: the tile names a sheet past the end of the table");
		const SpriteSheet& sheet = sheets[sheet_idx(tile.sheet)];
		assert(
			sheet.loaded && sheet.tilesPerRow > 0 &&
			"Renderer::draw_tile: the tile's sheet was never loaded");

		// Screen position with camera offset
		float destX = static_cast<float>(gridPos.x * tileSize - camera.x);
		float destY = static_cast<float>(gridPos.y * tileSize - camera.y);

		// Cull tiles outside the visible area
		float tileSizeFloat = static_cast<float>(tileSize);
		if (destX + tileSizeFloat < 0.0f ||
			destX >= static_cast<float>(get_screen_width()) ||
			destY + tileSizeFloat < 0.0f ||
			destY >= static_cast<float>(get_screen_height()))
		{
			return;
		}

		if (tile.sheet == TileSheet::SHEET_DUNGEON)
		{
			tile = dungeon_cell(tile, gridPos, GetTime());
		}
		const Texture2D& texture = (sheet.animated && currentAnimFrame == 1) ?
			sheet.frame1 :
			sheet.frame0;

		Rectangle srcRect = {
			static_cast<float>(tile.col * sheet.cellSize),
			static_cast<float>(tile.row * sheet.cellSize),
			static_cast<float>(sheet.cellSize),
			static_cast<float>(sheet.cellSize),
		};

		// Destination rect scaled to display tile size
		Rectangle destRect = { destX, destY, tileSizeFloat, tileSizeFloat };

		DrawTexturePro(texture, srcRect, destRect, { 0.0f, 0.0f }, 0.0f, tint);
	}

	void Renderer::draw_tile_offset(
		Vector2D gridPos,
		int pixelOffsetX,
		int pixelOffsetY,
		TileRef tile,
		Color tint) const
	{
		assert(
			sheetsLoaded &&
			"Renderer::draw_tile_offset: called before load_dawnlike loaded the sheets");
		if (!tile.is_valid())
		{
			return;
		}

		assert(
			sheet_idx(tile.sheet) < sheets.size() &&
			"Renderer::draw_tile_offset: the tile names a sheet past the end of the table");
		const SpriteSheet& sheet = sheets[sheet_idx(tile.sheet)];
		assert(
			sheet.loaded && sheet.tilesPerRow > 0 &&
			"Renderer::draw_tile_offset: the tile's sheet was never loaded");

		float destX =
			static_cast<float>(gridPos.x * tileSize - camera.x + pixelOffsetX);
		float destY =
			static_cast<float>(gridPos.y * tileSize - camera.y + pixelOffsetY);

		float tileSizeFloat = static_cast<float>(tileSize);
		if (destX + tileSizeFloat < 0.0f ||
			destX >= static_cast<float>(get_screen_width()) ||
			destY + tileSizeFloat < 0.0f ||
			destY >= static_cast<float>(get_screen_height()))
		{
			return;
		}

		const Texture2D& texture = (sheet.animated && currentAnimFrame == 1) ?
			sheet.frame1 :
			sheet.frame0;

		Rectangle srcRect = {
			static_cast<float>(tile.col * sheet.cellSize),
			static_cast<float>(tile.row * sheet.cellSize),
			static_cast<float>(sheet.cellSize),
			static_cast<float>(sheet.cellSize),
		};

		Rectangle destRect = { destX, destY, tileSizeFloat, tileSizeFloat };

		DrawTexturePro(texture, srcRect, destRect, { 0.0f, 0.0f }, 0.0f, tint);
	}

	void Renderer::draw_tile_static(
		Vector2D gridPos,
		TileRef tile,
		Color tint) const
	{
		assert(
			sheetsLoaded &&
			"Renderer::draw_tile_static: called before load_dawnlike loaded the sheets");
		if (!tile.is_valid())
		{
			return;
		}

		assert(
			sheet_idx(tile.sheet) < sheets.size() &&
			"Renderer::draw_tile_static: the tile names a sheet past the end of the table");
		const SpriteSheet& sheet = sheets[sheet_idx(tile.sheet)];
		assert(
			sheet.loaded && sheet.tilesPerRow > 0 &&
			"Renderer::draw_tile_static: the tile's sheet was never loaded");

		float destX = static_cast<float>(gridPos.x * tileSize - camera.x);
		float destY = static_cast<float>(gridPos.y * tileSize - camera.y);

		float tileSizeFloat = static_cast<float>(tileSize);
		if (destX + tileSizeFloat < 0.0f ||
			destX >= static_cast<float>(get_screen_width()) ||
			destY + tileSizeFloat < 0.0f ||
			destY >= static_cast<float>(get_screen_height()))
		{
			return;
		}

		Rectangle srcRect = {
			static_cast<float>(tile.col * sheet.cellSize),
			static_cast<float>(tile.row * sheet.cellSize),
			static_cast<float>(sheet.cellSize),
			static_cast<float>(sheet.cellSize),
		};

		Rectangle destRect = { destX, destY, tileSizeFloat, tileSizeFloat };

		DrawTexturePro(
			sheet.frame0,
			srcRect,
			destRect,
			{ 0.0f, 0.0f },
			0.0f,
			tint);
	}

	void Renderer::draw_tile_screen(Vector2D screenPos, TileRef tile) const
	{
		assert(
			sheetsLoaded &&
			"Renderer::draw_tile_screen: called before load_dawnlike loaded the sheets");
		if (!tile.is_valid())
		{
			return;
		}

		assert(
			sheet_idx(tile.sheet) < sheets.size() &&
			"Renderer::draw_tile_screen: the tile names a sheet past the end of the table");
		const SpriteSheet& sheet = sheets[sheet_idx(tile.sheet)];
		assert(
			sheet.loaded && sheet.tilesPerRow > 0 &&
			"Renderer::draw_tile_screen: the tile's sheet was never loaded");

		const Texture2D& texture = (sheet.animated && currentAnimFrame == 1) ?
			sheet.frame1 :
			sheet.frame0;

		Rectangle srcRect = {
			static_cast<float>(tile.col * sheet.cellSize),
			static_cast<float>(tile.row * sheet.cellSize),
			static_cast<float>(sheet.cellSize),
			static_cast<float>(sheet.cellSize),
		};

		float tileSizeFloat = static_cast<float>(tileSize);
		Rectangle destRect = {
			static_cast<float>(screenPos.x),
			static_cast<float>(screenPos.y),
			tileSizeFloat,
			tileSizeFloat,
		};

		DrawTexturePro(
			texture,
			srcRect,
			destRect,
			{ 0.0f, 0.0f },
			0.0f,
			RL_WHITE);
	}

	void Renderer::draw_tile_screen_color(
		Vector2D screenPos,
		TileRef tile,
		Color tint) const
	{
		assert(
			sheetsLoaded &&
			"Renderer::draw_tile_screen_color: called before load_dawnlike loaded the sheets");
		if (!tile.is_valid())
		{
			return;
		}

		assert(
			sheet_idx(tile.sheet) < sheets.size() &&
			"Renderer::draw_tile_screen_color: the tile names a sheet past the end of the table");
		const SpriteSheet& sheet = sheets[sheet_idx(tile.sheet)];
		assert(
			sheet.loaded && sheet.tilesPerRow > 0 &&
			"Renderer::draw_tile_screen_color: the tile's sheet was never loaded");

		const Texture2D& texture = (sheet.animated && currentAnimFrame == 1) ?
			sheet.frame1 :
			sheet.frame0;

		Rectangle srcRect = {
			static_cast<float>(tile.col * sheet.cellSize),
			static_cast<float>(tile.row * sheet.cellSize),
			static_cast<float>(sheet.cellSize),
			static_cast<float>(sheet.cellSize),
		};

		float tileSizeFloat = static_cast<float>(tileSize);
		Rectangle destRect = {
			static_cast<float>(screenPos.x),
			static_cast<float>(screenPos.y),
			tileSizeFloat,
			tileSizeFloat,
		};

		DrawTexturePro(texture, srcRect, destRect, { 0.0f, 0.0f }, 0.0f, tint);
	}

	void Renderer::draw_tile_screen_color_sized(
		Vector2D screenPos,
		int size,
		TileRef tile,
		Color tint) const
	{
		assert(
			sheetsLoaded &&
			"Renderer::draw_tile_screen_color_sized: called before load_dawnlike loaded the sheets");
		if (!tile.is_valid())
		{
			return;
		}

		assert(
			sheet_idx(tile.sheet) < sheets.size() &&
			"Renderer::draw_tile_screen_color_sized: the tile names a sheet past the end of the table");
		const SpriteSheet& sheet = sheets[sheet_idx(tile.sheet)];
		assert(
			sheet.loaded && sheet.tilesPerRow > 0 &&
			"Renderer::draw_tile_screen_color_sized: the tile's sheet was never loaded");

		const Texture2D& texture = (sheet.animated && currentAnimFrame == 1) ?
			sheet.frame1 :
			sheet.frame0;

		Rectangle srcRect = {
			static_cast<float>(tile.col * sheet.cellSize),
			static_cast<float>(tile.row * sheet.cellSize),
			static_cast<float>(sheet.cellSize),
			static_cast<float>(sheet.cellSize),
		};

		float sizeFloat = static_cast<float>(size);
		Rectangle destRect = {
			static_cast<float>(screenPos.x),
			static_cast<float>(screenPos.y),
			sizeFloat,
			sizeFloat,
		};

		DrawTexturePro(texture, srcRect, destRect, { 0.0f, 0.0f }, 0.0f, tint);
	}

	void Renderer::draw_tile_screen_color_rect(
		Vector2D screenPos,
		int width,
		int height,
		TileRef tile,
		Color tint) const
	{
		assert(
			sheetsLoaded &&
			"Renderer::draw_tile_screen_color_rect: called before load_dawnlike loaded the sheets");
		if (!tile.is_valid() || width <= 0 || height <= 0)
		{
			return;
		}

		assert(
			sheet_idx(tile.sheet) < sheets.size() &&
			"Renderer::draw_tile_screen_color_rect: the tile names a sheet past the end of the table");
		const SpriteSheet& sheet = sheets[sheet_idx(tile.sheet)];
		assert(
			sheet.loaded && sheet.tilesPerRow > 0 &&
			"Renderer::draw_tile_screen_color_rect: the tile's sheet was never loaded");

		const Texture2D& texture = (sheet.animated && currentAnimFrame == 1) ?
			sheet.frame1 :
			sheet.frame0;

		Rectangle srcRect = {
			static_cast<float>(tile.col * sheet.cellSize),
			static_cast<float>(tile.row * sheet.cellSize),
			static_cast<float>(sheet.cellSize),
			static_cast<float>(sheet.cellSize),
		};

		Rectangle destRect = {
			static_cast<float>(screenPos.x),
			static_cast<float>(screenPos.y),
			static_cast<float>(width),
			static_cast<float>(height),
		};

		DrawTexturePro(texture, srcRect, destRect, { 0.0f, 0.0f }, 0.0f, tint);
	}

	void Renderer::draw_tile_screen_sized(
		Vector2D screenPos,
		TileRef tile,
		int displaySize) const
	{
		assert(
			sheetsLoaded &&
			"Renderer::draw_tile_screen_sized: called before load_dawnlike loaded the sheets");
		if (!tile.is_valid())
		{
			return;
		}

		assert(
			sheet_idx(tile.sheet) < sheets.size() &&
			"Renderer::draw_tile_screen_sized: the tile names a sheet past the end of the table");
		const SpriteSheet& sheet = sheets[sheet_idx(tile.sheet)];
		assert(
			sheet.loaded && sheet.tilesPerRow > 0 &&
			"Renderer::draw_tile_screen_sized: the tile's sheet was never loaded");

		const Texture2D& texture = (sheet.animated && currentAnimFrame == 1) ?
			sheet.frame1 :
			sheet.frame0;

		Rectangle srcRect = {
			static_cast<float>(tile.col * sheet.cellSize),
			static_cast<float>(tile.row * sheet.cellSize),
			static_cast<float>(sheet.cellSize),
			static_cast<float>(sheet.cellSize),
		};

		float displaySizeFloat = static_cast<float>(displaySize);
		Rectangle destRect = {
			static_cast<float>(screenPos.x),
			static_cast<float>(screenPos.y),
			displaySizeFloat,
			displaySizeFloat,
		};

		DrawTexturePro(
			texture,
			srcRect,
			destRect,
			{ 0.0f, 0.0f },
			0.0f,
			RL_WHITE);
	}

	void Renderer::draw_text(
		Vector2D screenPos,
		std::string_view text,
		ColorPairId colorPair) const
	{
		ColorPair pair = get_color_pair(colorPair);
		std::string textStr(text);

		if (fontLoaded)
		{
			Vector2 pos = {
				static_cast<float>(screenPos.x),
				static_cast<float>(screenPos.y),
			};
			DrawTextEx(
				gameFont,
				textStr.c_str(),
				pos,
				static_cast<float>(fontSize),
				1.0f,
				pair.foreground);
		}
		else
		{
			DrawText(
				textStr.c_str(),
				screenPos.x,
				screenPos.y,
				fontSize,
				pair.foreground);
		}
	}

	void Renderer::draw_text_color(
		Vector2D screenPos,
		std::string_view text,
		Color color) const
	{
		std::string textStr(text);

		if (fontLoaded)
		{
			Vector2 pos = {
				static_cast<float>(screenPos.x),
				static_cast<float>(screenPos.y),
			};
			DrawTextEx(
				gameFont,
				textStr.c_str(),
				pos,
				static_cast<float>(fontSize),
				1.0f,
				color);
		}
		else
		{
			DrawText(
				textStr.c_str(),
				screenPos.x,
				screenPos.y,
				fontSize,
				color);
		}
	}

	void Renderer::zoom_in()
	{
		// Step to the next larger level; the largest stays put.
		for (size_t level = 0; level + 1 < ZOOM_LEVELS.size(); ++level)
		{
			if (tileSize == ZOOM_LEVELS[level])
			{
				tileSize = ZOOM_LEVELS[level + 1];
				return;
			}
		}
	}

	void Renderer::zoom_out()
	{
		// Step to the next smaller level; the smallest stays put.
		for (size_t level = 1; level < ZOOM_LEVELS.size(); ++level)
		{
			if (tileSize == ZOOM_LEVELS[level])
			{
				tileSize = ZOOM_LEVELS[level - 1];
				return;
			}
		}
	}

	void Renderer::draw_frame(
		Vector2D screenPos,
		int wTiles,
		int hTiles,
		const TileConfig& tileConfig) const
	{
		assert(
			sheetsLoaded &&
			"Renderer::draw_frame called before sheets are loaded");

		DrawRectangle(
			screenPos.x,
			screenPos.y,
			wTiles * tileSize,
			hTiles * tileSize,
			FRAME_FILL);

		// Top border
		draw_tile_screen(screenPos, tileConfig.get("GUI_FRAME_TL"));
		for (int col = 1; col < wTiles - 1; ++col)
		{
			draw_tile_screen(
				Vector2D{ screenPos.x + col * tileSize, screenPos.y },
				tileConfig.get("GUI_FRAME_T"));
		}
		draw_tile_screen(
			Vector2D{ screenPos.x + (wTiles - 1) * tileSize, screenPos.y },
			tileConfig.get("GUI_FRAME_TR"));

		// Left and right borders
		for (int row = 1; row < hTiles - 1; ++row)
		{
			draw_tile_screen(
				Vector2D{ screenPos.x, screenPos.y + row * tileSize },
				tileConfig.get("GUI_FRAME_L"));
			draw_tile_screen(
				Vector2D{
					screenPos.x + (wTiles - 1) * tileSize,
					screenPos.y + row * tileSize,
				},
				tileConfig.get("GUI_FRAME_R"));
		}

		// Bottom border
		draw_tile_screen(
			Vector2D{ screenPos.x, screenPos.y + (hTiles - 1) * tileSize },
			tileConfig.get("GUI_FRAME_BL"));
		for (int col = 1; col < wTiles - 1; ++col)
		{
			draw_tile_screen(
				Vector2D{
					screenPos.x + col * tileSize,
					screenPos.y + (hTiles - 1) * tileSize,
				},
				tileConfig.get("GUI_FRAME_B"));
		}
		draw_tile_screen(
			Vector2D{
				screenPos.x + (wTiles - 1) * tileSize,
				screenPos.y + (hTiles - 1) * tileSize,
			},
			tileConfig.get("GUI_FRAME_BR"));
	}

	void Renderer::draw_frame_pixels(
		Vector2D screenPos,
		int widthPixels,
		int heightPixels,
		const TileConfig& tileConfig) const
	{
		assert(
			sheetsLoaded &&
			"Renderer::draw_frame_pixels called before sheets are loaded");

		DrawRectangle(
			screenPos.x,
			screenPos.y,
			widthPixels,
			heightPixels,
			FRAME_FILL);

		// The far edges are placed against the rectangle rather than on the
		// tile grid, so the frame closes on a rectangle the tile size does not
		// divide.
		const int rightX = screenPos.x + widthPixels - tileSize;
		const int bottomY = screenPos.y + heightPixels - tileSize;

		// The runs first and the corners over them: a run's last tile overlaps
		// into the corner cell, and a rail drawn over a corner cuts the
		// ornament off a heavier frame.
		for (
			int pixelX = screenPos.x + tileSize; pixelX < rightX;
			pixelX += tileSize)
		{
			draw_tile_screen(
				Vector2D{ pixelX, screenPos.y },
				tileConfig.get("GUI_FRAME_T"));
			draw_tile_screen(
				Vector2D{ pixelX, bottomY },
				tileConfig.get("GUI_FRAME_B"));
		}

		for (
			int pixelY = screenPos.y + tileSize; pixelY < bottomY;
			pixelY += tileSize)
		{
			draw_tile_screen(
				Vector2D{ screenPos.x, pixelY },
				tileConfig.get("GUI_FRAME_L"));
			draw_tile_screen(
				Vector2D{ rightX, pixelY },
				tileConfig.get("GUI_FRAME_R"));
		}

		draw_tile_screen(screenPos, tileConfig.get("GUI_FRAME_TL"));
		draw_tile_screen(
			Vector2D{ rightX, screenPos.y },
			tileConfig.get("GUI_FRAME_TR"));
		draw_tile_screen(
			Vector2D{ screenPos.x, bottomY },
			tileConfig.get("GUI_FRAME_BL"));
		draw_tile_screen(
			Vector2D{ rightX, bottomY },
			tileConfig.get("GUI_FRAME_BR"));
	}

	void Renderer::set_camera_center(
		int world_tile_x,
		int world_tile_y,
		int map_w,
		int map_h)
	{
		int map_viewport_rows = get_viewport_rows() - get_gui_reserve_rows();
		int viewport_px_w = get_viewport_cols() * tileSize;
		int viewport_px_h = map_viewport_rows * tileSize;

		camera.x = world_tile_x * tileSize - viewport_px_w / 2;
		camera.y = world_tile_y * tileSize - viewport_px_h / 2;

		int map_px_w = map_w * tileSize;
		int map_px_h = map_h * tileSize;

		camera.x =
			std::clamp(camera.x, 0, std::max(0, map_px_w - viewport_px_w));
		camera.y =
			std::clamp(camera.y, 0, std::max(0, map_px_h - viewport_px_h));
	}

	ColorPair Renderer::get_color_pair(ColorPairId pair) const
	{
		// Every pair has a slot by construction, so this reads rather than
		// checks.
		return colorPairs.at(color_pair_index(pair));
	}

	ScreenMetrics Renderer::metrics() const
	{
		return ScreenMetrics{
			.tile_w = tileSize,
			.tile_h = tileSize,
			.map_cols = get_viewport_cols(),
			.map_rows = get_viewport_rows() - get_gui_reserve_rows(),
			.gui_rows = get_gui_reserve_rows(),
			.window_w = get_screen_width(),
			.window_h = get_screen_height(),
		};
	}

	std::string Renderer::fit_text_to_width(
		std::string_view text,
		int maxWidth) const
	{
		if (measure_text(text) <= maxWidth)
		{
			return std::string(text);
		}

		std::string fitted(text);
		while (!fitted.empty() && measure_text(fitted) > maxWidth)
		{
			fitted.pop_back();
		}

		// Back up to the last space, unless that would leave almost nothing.
		const std::size_t lastSpace = fitted.find_last_of(' ');
		if (lastSpace != std::string::npos && lastSpace * 2 > fitted.size())
		{
			fitted.erase(lastSpace);
		}
		return fitted;
	}

	int Renderer::measure_text(std::string_view text) const
	{
		std::string text_str(text);
		if (fontLoaded)
		{
			Vector2 size = MeasureTextEx(
				gameFont,
				text_str.c_str(),
				static_cast<float>(fontSize),
				1.0f);
			return static_cast<int>(size.x);
		}
		return MeasureText(text_str.c_str(), fontSize);
	}

	void Renderer::init_color_pairs()
	{
		// Slot zero belongs to no pair and is what an unfilled table reads as.
		colorPairs.fill(ColorPair{ RL_WHITE, RL_BLACK });

		for (std::size_t index = 0; index < ALL_COLOR_PAIR.size(); ++index)
		{
			colorPairs.at(color_pair_index(ALL_COLOR_PAIR.at(index))) =
				PAIR_COLORS.at(index);
		}
	}

	// end of file: Renderer.cpp

} // namespace CppRL
