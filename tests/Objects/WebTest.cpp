// file: WebTest.cpp
// Verifies that webs catch any creature without CAN_WALK_WEBS, that creatures
// with that state pass freely, that a caught creature struggles for a turn
// before it is released, and that breaking free tears the web that held it, if
// that web still stands.

#include <gtest/gtest.h>

#include <memory>
#include <utility>
#include <vector>

#include "src/Actor.h"
#include "src/ArmorClass.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/EquipmentSlot.h"
#include "src/HealthPool.h"
#include "src/ItemCreator.h"
#include "src/Player.h"
#include "src/TileFeature.h"
#include "src/TileRef.h"
#include "src/Vector2D.h"
#include "src/Web.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	class WebTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			ctx = mock.to_game_context();
			ctx.playerOwner = &player;
			player->healthPool = std::make_unique<HealthPool>(20);
			player->armorClass = std::make_unique<ArmorClass>(10);
			player->set_dexterity(10);
			player->set_strength(10);
		}

		// Rolls are consumed in order by RandomDice's fixed-roll queue, so each
		// test states exactly the rolls the code under test will draw.
		void force_next_roll(int value) { mock.dice.set_next_roll(value); }

		// Lays a web of strength 2 on the square. The level owns it, as it
		// owns the webs a spider lays.
		Web& lay_web(Vector2D square)
		{
			auto laid = std::make_unique<Web>(square, 2, mock.tile_config);
			Web& standing = *laid;
			mock.spellTiles.push_back(std::move(laid));
			return standing;
		}

		// The creature walks into the web and is caught for three turns.
		void walk_into(Web& standing, Creature& creature)
		{
			force_next_roll(1); // caught
			force_next_roll(1); // one turn on top of the web's strength
			EXPECT_EQ(
				standing.on_creature_enter(creature, ctx),
				EntryResult::BLOCKED);
		}

		MockGameContext mock{};
		GameContext ctx{};
		std::unique_ptr<Player> player{ std::make_unique<Player>(
			Vector2D{ 5, 5 }) };
		Web web{ Vector2D{ 5, 5 }, 2, mock.tile_config };
		Creature goblin{
			Vector2D{ 7, 5 },
			ActorData{ TileRef{}, "goblin", ColorPairId::WHITE_BLACK },
		};
	};

	// A creature that cannot walk webs is caught and its move is stopped.
	TEST_F(WebTest, CatchesCreatureWithoutWebWalking)
	{
		force_next_roll(1); // caught
		force_next_roll(1); // stuck-turn roll

		EXPECT_EQ(web.on_creature_enter(*player, ctx), EntryResult::BLOCKED);
		EXPECT_TRUE(player->is_webbed());
	}

	// A spider walks its own webs: nothing happens and the web is untouched.
	TEST_F(WebTest, CreatureThatWalksWebsIsUnaffected)
	{
		player->add_state(ActorState::CAN_WALK_WEBS);

		EXPECT_EQ(web.on_creature_enter(*player, ctx), EntryResult::UNAFFECTED);
		EXPECT_FALSE(player->is_webbed());
		EXPECT_FALSE(web.is_destroyed());
	}

	// A ring of free action tears the web: the wearer passes, unbound, and the
	// web is gone.
	TEST_F(WebTest, ARingOfFreeActionTearsTheWeb)
	{
		ASSERT_TRUE(player->equip_item(
			ItemCreator::create("ring_of_free_action", player->position, ctx),
			EquipmentSlot::LEFT_RING,
			ctx));

		EXPECT_EQ(web.on_creature_enter(*player, ctx), EntryResult::AFFECTED);
		EXPECT_FALSE(player->is_webbed());
		EXPECT_TRUE(web.is_destroyed());
	}

	// A failed catch roll still counts as an effect, and never binds the
	// creature.
	TEST_F(WebTest, FailedCatchLeavesCreatureFree)
	{
		force_next_roll(100); // escapes the catch
		force_next_roll(2); // web survives the tear roll

		EXPECT_EQ(web.on_creature_enter(*player, ctx), EntryResult::AFFECTED);
		EXPECT_FALSE(player->is_webbed());
	}

	// A held creature that fails its break roll stays stuck and spends the
	// turn.
	TEST_F(WebTest, FailedBreakKeepsCreatureStuck)
	{
		player->apply_web_effect(3, 2, Vector2D{ 6, 5 });

		force_next_roll(100); // fails to break free

		EXPECT_EQ(player->try_break_web(ctx), WebEscape::STILL_STUCK);
		EXPECT_TRUE(player->is_webbed());
	}

	// A successful break roll frees the creature immediately.
	TEST_F(WebTest, SuccessfulBreakFreesCreature)
	{
		player->apply_web_effect(3, 2, Vector2D{ 6, 5 });

		force_next_roll(1); // breaks free

		EXPECT_EQ(player->try_break_web(ctx), WebEscape::BROKE_FREE);
		EXPECT_FALSE(player->is_webbed());
	}

	// The binding expires on its own even when every break roll fails.
	TEST_F(WebTest, BindingExpiresAfterItsDuration)
	{
		player->apply_web_effect(1, 2, Vector2D{ 6, 5 });

		force_next_roll(100); // fails to break, but the last turn runs out

		EXPECT_EQ(player->try_break_web(ctx), WebEscape::STRUGGLED_FREE);
		EXPECT_FALSE(player->is_webbed());
	}

	// Breaking free tears the web that held the creature and no other.
	TEST_F(WebTest, BreakingFreeTearsTheWebThatHeldIt)
	{
		const Web& elsewhere = lay_web(Vector2D{ 3, 3 });
		Web& holding = lay_web(Vector2D{ 6, 5 });
		walk_into(holding, *player);

		force_next_roll(1); // breaks free
		ASSERT_EQ(player->try_break_web(ctx), WebEscape::BROKE_FREE);

		EXPECT_TRUE(holding.is_destroyed())
			<< "the web it broke out of still stands";
		EXPECT_FALSE(elsewhere.is_destroyed())
			<< "a web on another square was torn";
	}

	// A binding that runs out tears the web as breaking free does.
	TEST_F(WebTest, ABindingThatRunsOutTearsTheWeb)
	{
		Web& holding = lay_web(Vector2D{ 6, 5 });
		walk_into(holding, *player);

		force_next_roll(100);
		ASSERT_EQ(player->try_break_web(ctx), WebEscape::STILL_STUCK);
		force_next_roll(100);
		ASSERT_EQ(player->try_break_web(ctx), WebEscape::STILL_STUCK);
		EXPECT_FALSE(holding.is_destroyed())
			<< "the web was torn while it still held";
		force_next_roll(100); // the last of the three turns
		ASSERT_EQ(player->try_break_web(ctx), WebEscape::STRUGGLED_FREE);

		EXPECT_TRUE(holding.is_destroyed())
			<< "the web that let go still stands";
	}

	// Two creatures caught in one web: the first tears it, the turn's end
	// takes it off the level, and the second breaks free of nothing.
	TEST_F(WebTest, ACreatureBreaksFreeAfterItsWebIsGone)
	{
		const Web& elsewhere = lay_web(Vector2D{ 3, 3 });
		Web& shared = lay_web(Vector2D{ 6, 5 });
		walk_into(shared, goblin);
		walk_into(shared, *player);

		force_next_roll(1); // the goblin tears the web
		ASSERT_EQ(goblin.try_break_web(ctx), WebEscape::BROKE_FREE);
		const auto is_torn = [](const auto& spellTile)
		{
			return spellTile->is_destroyed();
		};
		std::erase_if(mock.spellTiles, is_torn);
		ASSERT_EQ(mock.spellTiles.size(), 1) << "the torn web is still there";
		ASSERT_TRUE(player->is_webbed());

		force_next_roll(1);
		EXPECT_EQ(player->try_break_web(ctx), WebEscape::BROKE_FREE);
		EXPECT_FALSE(player->is_webbed());
		EXPECT_FALSE(elsewhere.is_destroyed())
			<< "a web on another square was torn";
	}

} // namespace CppRL
