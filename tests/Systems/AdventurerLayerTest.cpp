// file: AdventurerLayerTest.cpp
// The adventurer sheet's cell layout and the armour rule. Expected cells come
// from tools/heroes.py, which writes the sheet: cell x is
// ((layer % 5) * 9 + pose) * 68 and y is ((layer / 5) * 8 + facing) * 68, with
// the layers in its own list order. Expected looks come from items.json's
// armour keys.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=AdventurerLayerTest.*

#include <gtest/gtest.h>

#include <memory>
#include <string_view>

#include <raylib.h>

#include "src/AdventurerLayer.h"
#include "src/GameContext.h"
#include "src/Item.h"
#include "src/ItemCreator.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{
	namespace
	{
		// heroes.py's cell size, poses per layer, layers per block row and
		// facing rows per block.
		constexpr float CELL_PIXELS{ 68.0f };
		constexpr int POSES_PER_LAYER{ 9 };
		constexpr int LAYERS_PER_BLOCK_ROW{ 5 };
		constexpr int FACINGS_PER_BLOCK{ 8 };

		// The cell heroes.py writes for the layer at that place in its list.
		Rectangle written_cell(int layerIndex, int pose, int facing)
		{
			return Rectangle{
				((layerIndex % LAYERS_PER_BLOCK_ROW) * POSES_PER_LAYER + pose) *
					CELL_PIXELS,
				((layerIndex / LAYERS_PER_BLOCK_ROW) * FACINGS_PER_BLOCK +
					facing) *
					CELL_PIXELS,
				CELL_PIXELS,
				CELL_PIXELS,
			};
		}

		void expect_cell(Rectangle actual, Rectangle expected)
		{
			EXPECT_FLOAT_EQ(actual.x, expected.x);
			EXPECT_FLOAT_EQ(actual.y, expected.y);
			EXPECT_FLOAT_EQ(actual.width, expected.width);
			EXPECT_FLOAT_EQ(actual.height, expected.height);
		}
	} // namespace

	class AdventurerLayerTest : public ::testing::Test
	{
	protected:
		void SetUp() override { ctx = mock.to_game_context(); }

		// The look of a freshly made item of that key.
		ArmorLook look_of(std::string_view key)
		{
			const std::unique_ptr<Item> item =
				ItemCreator::create(key, Vector2D{ 0, 0 }, ctx);
			EXPECT_NE(item, nullptr) << key;
			return armor_look(item.get());
		}

		MockGameContext mock{};
		GameContext ctx{};
	};

	// The first cell, a middle one and the last, against heroes.py's layout.
	TEST_F(AdventurerLayerTest, CellsFollowTheLayoutHeroesWrites)
	{
		// tunic is first in heroes.py's list, cloak 15th, crossbow 25th.
		expect_cell(
			adventurer_cell(AdventurerLayer::TUNIC, 0, 0),
			written_cell(0, 0, 0));
		expect_cell(
			adventurer_cell(AdventurerLayer::CLOAK, 3, 5),
			written_cell(14, 3, 5));
		expect_cell(
			adventurer_cell(AdventurerLayer::CROSSBOW, 8, 7),
			written_cell(24, 8, 7));
	}

	// The last cell ends exactly at the sheet's corner, 45 cells by 40.
	TEST_F(AdventurerLayerTest, TheLastCellEndsAtTheSheetsCorner)
	{
		const Rectangle last = adventurer_cell(AdventurerLayer::CROSSBOW, 8, 7);

		EXPECT_FLOAT_EQ(last.x + last.width, 45 * CELL_PIXELS);
		EXPECT_FLOAT_EQ(last.y + last.height, 40 * CELL_PIXELS);
	}

	// Nothing worn has no armour look.
	TEST_F(AdventurerLayerTest, NothingWornIsNone)
	{
		EXPECT_EQ(armor_look(nullptr), ArmorLook::NONE);
	}

	// Soft armour is leather.
	TEST_F(AdventurerLayerTest, SoftArmourIsLeather)
	{
		EXPECT_EQ(look_of("leather_armor"), ArmorLook::LEATHER);
		EXPECT_EQ(look_of("studded_leather"), ArmorLook::LEATHER);
	}

	// Every mail, and brigandine, is chain.
	TEST_F(AdventurerLayerTest, MailAndBrigandineAreChain)
	{
		EXPECT_EQ(look_of("chain_mail"), ArmorLook::CHAIN);
		EXPECT_EQ(look_of("ring_mail"), ArmorLook::CHAIN);
		EXPECT_EQ(look_of("splint_mail"), ArmorLook::CHAIN);
		EXPECT_EQ(look_of("brigandine"), ArmorLook::CHAIN);
	}

	// All three plates are plate.
	TEST_F(AdventurerLayerTest, EveryPlateIsPlate)
	{
		EXPECT_EQ(look_of("plate_mail"), ArmorLook::PLATE);
		EXPECT_EQ(look_of("field_plate"), ArmorLook::PLATE);
		EXPECT_EQ(look_of("full_plate"), ArmorLook::PLATE);
	}
} // namespace CppRL
