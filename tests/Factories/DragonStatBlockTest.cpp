// file: DragonStatBlockTest.cpp
// The dragon in monsters.json is a juvenile red dragon. The numbers below are
// typed in by hand rather than read from the file, so a record edited to the
// wrong one fails here.
//
// What it holds:
// - 15 Hit Dice of eight sides, with nothing added for its age.
// - Armour class -3, and 12,000 experience.
// - THAC0 5, for its 15 Hit Dice.
// - One bite of 3d10, and the 4 a juvenile adds to each of its attacks.
// - Morale 18.
// - Gargantuan, and first met on the ninth level beside the pit fiend.
//
// What the record does not model, and so a dragon here does not do: its breath weapon
// (8d10+4 fire, the dragon's defining attack - issues/0206), the claw/claw pair, its
// one wizard spell and the innate powers of its age, magic resistance, immunity to
// fire, and the snatch and plummet attacks of a flying dragon.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=DragonStatBlockTest.*

#include <gtest/gtest.h>

#include "src/CreatureSize.h"
#include "src/DamageInfo.h"
#include "src/MonsterHitDice.h"
#include "src/MonsterRegistry.h"
#include "src/Paths.h"

namespace CppRL
{

	namespace
	{
		// The dragon's record as the monster editor reads it from the data
		// file.
		MonsterParams dragon_from_data()
		{
			MonsterRegistry monsters{};
			monsters.load(Paths::MONSTERS);
			return monsters.get_params("dragon");
		}
	} // namespace

	// 15 Hit Dice of eight sides, with nothing added for its age.
	TEST(DragonStatBlockTest, AJuvenileHasFifteenEightSidedHitDice)
	{
		const MonsterParams dragon = dragon_from_data();

		ASSERT_EQ(dragon.hitDice.counts.size(), 1u);
		EXPECT_EQ(dragon.hitDice.counts.front().count, 15);
		EXPECT_EQ(dragon.hitDice.sides, 8);
		EXPECT_EQ(dragon.hitDice.bonus, 0);
	}

	// A creature of 15 Hit Dice hits armour class 0 on a 5 or better.
	TEST(DragonStatBlockTest, ItsThac0IsThatOfFifteenHitDice)
	{
		EXPECT_EQ(dragon_from_data().thaco, 5);
	}

	TEST(DragonStatBlockTest, AJuvenileHasArmorClassMinusThree)
	{
		EXPECT_EQ(dragon_from_data().ac, -3);
	}

	TEST(DragonStatBlockTest, AJuvenileIsWorthTwelveThousandExperience)
	{
		EXPECT_EQ(highest_count(dragon_from_data().hitDice).xp, 12000);
	}

	TEST(DragonStatBlockTest, ItsMoraleIsEighteen)
	{
		EXPECT_EQ(dragon_from_data().morale, 18);
	}

	TEST(DragonStatBlockTest, ItIsGargantuan)
	{
		EXPECT_EQ(dragon_from_data().size, CreatureSize::GARGANTUAN);
	}

	// First drawn on the ninth level, and on every level below it.
	TEST(DragonStatBlockTest, ItIsFirstMetOnTheNinthLevel)
	{
		const MonsterParams dragon = dragon_from_data();

		EXPECT_EQ(dragon.levelMinimum, 9);
		EXPECT_EQ(dragon.levelMaximum, 0);
	}

	// One attack, the bite: 3d10 plus the juvenile's +4, physical. The breath
	// is not a melee hit and is not this attack.
	TEST(DragonStatBlockTest, ItsOneAttackIsAPhysicalBite)
	{
		const MonsterParams dragon = dragon_from_data();

		EXPECT_EQ(dragon.naturalAttack, "bite");
		EXPECT_EQ(dragon.damage.dice.num, 3);
		EXPECT_EQ(dragon.damage.dice.sides, 10);
		EXPECT_EQ(dragon.damage.dice.bonus, 4);
		EXPECT_EQ(dragon.damage.damageType, DamageType::PHYSICAL);
	}

	// end of file: DragonStatBlockTest.cpp

} // namespace CppRL
