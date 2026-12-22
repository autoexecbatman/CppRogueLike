// file: FighterSheetTest.cpp
// Which cell draws the fighter. Expected cells come from the layout written in
// tools/fighter/export_human.py's opening text: 128 pixel cells in the first,
// Cast and TwoHanded sheets and 96 in the rest, eight facing rows to a bank,
// standing and eight walking columns, then six of striking, and the same 15
// again with a bow on the back. The weapons are items.json's own.
//
// tests/Systems/fighter_sheet_mutations.json plants one fault per behaviour.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=FighterSheetTest.*

#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <raylib.h>

#include "src/Facing.h"
#include "src/FighterSheet.h"
#include "src/GameContext.h"
#include "src/Item.h"
#include "src/ItemCreator.h"
#include "src/PlayerMotion.h"
#include "src/Vector2D.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{
	namespace
	{
		// Rows of facings in a bank.
		constexpr int BANK_ROWS{ 8 };
		constexpr float WIDE{ 128.0f };
		constexpr float NARROW{ 96.0f };

		void expect_cell(
			const FighterCell& actual,
			FighterSheet sheet,
			float cell,
			int column,
			int row)
		{
			EXPECT_EQ(actual.sheet, sheet);
			EXPECT_FLOAT_EQ(actual.source.x, column * cell);
			EXPECT_FLOAT_EQ(actual.source.y, row * cell);
			EXPECT_FLOAT_EQ(actual.source.width, cell);
			EXPECT_FLOAT_EQ(actual.source.height, cell);
		}

		FighterMoment acting(PlayerAction action, int frame)
		{
			return FighterMoment{ action, frame, WalkFrame{}, Facing{} };
		}
	} // namespace

	class FighterSheetTest : public ::testing::Test
	{
	private:
		MockGameContext mock{};
		GameContext ctx{};
		std::vector<std::unique_ptr<Item>> made{};

	protected:
		void SetUp() override { ctx = mock.to_game_context(); }

		// An item of items.json, kept alive until the test ends.
		const Item* make(std::string_view key)
		{
			made.push_back(ItemCreator::create(key, Vector2D{ 0, 0 }, ctx));
			EXPECT_NE(made.back(), nullptr) << key;
			return made.back().get();
		}
	};

	TEST_F(FighterSheetTest, EveryMeleeWeaponDrawsItsOwnBank)
	{
		struct WeaponBank
		{
			std::string_view key{};
			FighterSheet sheet{ FighterSheet::SWORDS };
			float cell{ 0.0f };
			int bank{ 0 };
		};

		const std::vector<WeaponBank> weapons{
			{ "long_sword", FighterSheet::SWORDS, WIDE, 1 },
			{ "short_sword", FighterSheet::SWORDS, WIDE, 1 },
			{ "rapier", FighterSheet::SWORDS, WIDE, 1 },
			{ "hand_axe", FighterSheet::HAFTED, NARROW, 0 },
			{ "battle_axe", FighterSheet::HAFTED, NARROW, 0 },
			{ "mace", FighterSheet::HAFTED, NARROW, 1 },
			{ "flail", FighterSheet::HAFTED, NARROW, 1 },
			{ "club", FighterSheet::HAFTED, NARROW, 1 },
			{ "war_hammer", FighterSheet::SIDE_ARMS, NARROW, 0 },
			{ "dagger", FighterSheet::SIDE_ARMS, NARROW, 1 },
			{ "quarterstaff", FighterSheet::TWO_HANDED, WIDE, 0 },
			{ "two_handed_sword", FighterSheet::TWO_HANDED, WIDE, 1 },
			{ "great_axe", FighterSheet::TWO_HANDED, WIDE, 2 },
		};
		for (const WeaponBank& weapon : weapons)
		{
			SCOPED_TRACE(weapon.key);
			const FighterKit kit{ .rightHand = make(weapon.key) };
			expect_cell(
				fighter_cell(kit, FighterMoment{}),
				weapon.sheet,
				weapon.cell,
				0,
				weapon.bank * BANK_ROWS);
		}
	}

	TEST_F(FighterSheetTest, AShieldMovesOneHandedWeaponsTwoBanksDown)
	{
		const Item* shield = make("medium_shield");
		expect_cell(
			fighter_cell({ .leftHand = shield }, FighterMoment{}),
			FighterSheet::SWORDS,
			WIDE,
			0,
			2 * BANK_ROWS);
		expect_cell(
			fighter_cell(
				{ .rightHand = make("long_sword"), .leftHand = shield },
				FighterMoment{}),
			FighterSheet::SWORDS,
			WIDE,
			0,
			3 * BANK_ROWS);
		expect_cell(
			fighter_cell(
				{ .rightHand = make("mace"), .leftHand = shield },
				FighterMoment{}),
			FighterSheet::HAFTED,
			NARROW,
			0,
			3 * BANK_ROWS);
		expect_cell(
			fighter_cell(
				{ .rightHand = make("war_hammer"), .leftHand = shield },
				FighterMoment{}),
			FighterSheet::SIDE_ARMS,
			NARROW,
			0,
			2 * BANK_ROWS);
	}

	TEST_F(FighterSheetTest, WalkStrikeAndStowedBowPickTheColumn)
	{
		const FighterKit bare{};
		const FighterKit archer{ .missile = make("long_bow") };
		const FighterMoment walking{
			PlayerAction::IDLE,
			0,
			WalkFrame{ 5 },
			Facing{ 3 },
		};

		expect_cell(
			fighter_cell(bare, walking),
			FighterSheet::SWORDS,
			WIDE,
			5,
			3);
		expect_cell(
			fighter_cell(archer, walking),
			FighterSheet::SWORDS,
			WIDE,
			15 + 5,
			3);
		expect_cell(
			fighter_cell(bare, acting(PlayerAction::MELEE, 4)),
			FighterSheet::SWORDS,
			WIDE,
			9 + 4,
			0);
		expect_cell(
			fighter_cell(archer, acting(PlayerAction::MELEE, 4)),
			FighterSheet::SWORDS,
			WIDE,
			15 + 9 + 4,
			0);
	}

	TEST_F(FighterSheetTest, EachMissileWeaponHasItsOwnShot)
	{
		// The bow's frames sit two to a bank, in columns 30 and 31.
		expect_cell(
			fighter_cell(
				{ .missile = make("short_bow") },
				acting(PlayerAction::SHOOT, 5)),
			FighterSheet::SWORDS,
			WIDE,
			31,
			2 * BANK_ROWS);
		expect_cell(
			fighter_cell(
				{ .missile = make("light_crossbow") },
				acting(PlayerAction::SHOOT, 5)),
			FighterSheet::TWO_HANDED,
			WIDE,
			5,
			3 * BANK_ROWS);
		expect_cell(
			fighter_cell(
				{ .missile = make("sling") },
				acting(PlayerAction::SHOOT, 5)),
			FighterSheet::TWO_HANDED,
			WIDE,
			11,
			3 * BANK_ROWS);
		// Nothing to shoot with draws as standing.
		expect_cell(
			fighter_cell(FighterKit{}, acting(PlayerAction::SHOOT, 5)),
			FighterSheet::SWORDS,
			WIDE,
			0,
			0);
	}

	TEST_F(FighterSheetTest, ACastShowsOnlyTheShieldAndTheBow)
	{
		const Item* sword = make("long_sword");
		const Item* dagger = make("dagger");
		// A weapon in the left hand is put away; only a shield stays.
		expect_cell(
			fighter_cell(
				{ .rightHand = sword, .leftHand = dagger },
				acting(PlayerAction::CAST, 2)),
			FighterSheet::CAST,
			WIDE,
			2,
			0);
		expect_cell(
			fighter_cell(
				{
					.rightHand = sword,
					.leftHand = make("large_shield"),
					.missile = make("long_bow"),
				},
				acting(PlayerAction::CAST, 2)),
			FighterSheet::CAST,
			WIDE,
			6 + 2,
			BANK_ROWS);
	}

	TEST_F(FighterSheetTest, ALeftHandWeaponIsDrawnOverTheFigure)
	{
		struct OffHandBank
		{
			std::string_view key{};
			int bank{ 0 };
		};

		const std::vector<OffHandBank> weapons{
			{ "short_sword", 0 },
			{ "hand_axe", 1 },
			{ "club", 2 },
			{ "dagger", 3 },
		};
		// A bow on the back moves the figure's column and not the overlay's.
		const Item* sword = make("long_sword");
		const Item* bow = make("long_bow");
		for (const OffHandBank& weapon : weapons)
		{
			SCOPED_TRACE(weapon.key);
			const FighterKit kit{ sword, make(weapon.key), bow };
			const std::optional<FighterCell> cell =
				fighter_off_hand_cell(kit, acting(PlayerAction::MELEE, 1));
			ASSERT_TRUE(cell.has_value());
			expect_cell(
				*cell,
				FighterSheet::OFF_HAND,
				NARROW,
				9 + 1,
				weapon.bank * BANK_ROWS);
			// The figure under it holds only the sword.
			expect_cell(
				fighter_cell(kit, FighterMoment{}),
				FighterSheet::SWORDS,
				WIDE,
				15,
				BANK_ROWS);
		}
	}

	TEST_F(FighterSheetTest, NoOverlayForAShieldAnEmptyHandOrAShot)
	{
		const FighterKit armed{ .leftHand = make("dagger") };
		EXPECT_FALSE(
			fighter_off_hand_cell(FighterKit{}, FighterMoment{}).has_value());
		EXPECT_FALSE(fighter_off_hand_cell(
			{ .leftHand = make("small_shield") },
			FighterMoment{})
				.has_value());
		EXPECT_FALSE(
			fighter_off_hand_cell(armed, acting(PlayerAction::SHOOT, 0))
				.has_value());
		EXPECT_FALSE(fighter_off_hand_cell(armed, acting(PlayerAction::CAST, 0))
				.has_value());
	}

	TEST_F(FighterSheetTest, FilesAreNamedAsTheExporterSavesThem)
	{
		EXPECT_EQ(
			fighter_sheet_file(FighterSheet::SWORDS, false),
			"HumanFighter.png");
		EXPECT_EQ(
			fighter_sheet_file(FighterSheet::CAST, true),
			"HumanPlateCast.png");
		EXPECT_EQ(
			fighter_sheet_file(FighterSheet::HAFTED, false),
			"HumanFighterHafted.png");
		EXPECT_EQ(
			fighter_sheet_file(FighterSheet::SIDE_ARMS, true),
			"HumanPlateSideArms.png");
		EXPECT_EQ(
			fighter_sheet_file(FighterSheet::TWO_HANDED, false),
			"HumanFighterTwoHanded.png");
		EXPECT_EQ(
			fighter_sheet_file(FighterSheet::OFF_HAND, true),
			"HumanPlateOffHand.png");
	}
} // namespace CppRL
