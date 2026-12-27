// file: WalkEndTest.cpp
//
// What ends a walk that a click began: any input, an enemy the hero did not see
// at the last step, and a hit. An input also does what it always does, except
// Escape, which only stops the hero, and one that comes with the danger, before
// the player could see it.
//
// Each enemy who ends a walk is named in the message log.
//
// A walk past an enemy who was in view when it began goes on, and so does one
// past a creature that is no danger or that the player cannot tell is one. The
// errand at the end of a walk waits too when the last step brought danger.
//
// The tests run in a child process with a hidden window
// (tests/mocks/HiddenRenderer.h), and skip where no OpenGL driver exists.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     cd build/bin/Debug
//     ./test_exe.exe --gtest_filter=WalkEndTest.*

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include <raylib.h>

#include "src/Actor.h"
#include "src/ArmorClass.h"
#include "src/Attitude.h"
#include "src/Creature.h"
#include "src/CreatureClass.h"
#include "src/DamageInfo.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/HealthPool.h"
#include "src/InputSystem.h"
#include "src/InventoryOperations.h"
#include "src/ItemCreator.h"
#include "src/LogMessage.h"
#include "src/Map.h"
#include "src/MonsterCreator.h"
#include "src/MonsterRegistry.h"
#include "src/Player.h"
#include "src/Renderer.h"
#include "src/TileRef.h"
#include "src/TileType.h"
#include "src/Vector2D.h"
#include "tests/mocks/HiddenRenderer.h"
#include "tests/mocks/InputFrame.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		constexpr int HERO_HIT_POINTS{ 20 };

		// A hero without a torch sees four tiles far, so this tile beside the
		// way is in view.
		constexpr Vector2D NEARBY{ 0, 3 };

		// A goal this far off is still in the window, and leaves a walk under
		// way through every check.
		constexpr Vector2D FAR_EAST{ 8, 0 };

		// Longer than any walk in these tests.
		constexpr int MOST_STEPS{ 40 };

		// A level of bare floor with the hero in the middle, seen through a
		// window, where nothing moves but the hero.
		class OpenFloor
		{
		public:
			HiddenRenderer hidden{};
			MockGameContext mock{};
			GameContext ctx{};
			Vector2D start{ 0, 0 };

			OpenFloor()
			{
				load_menu_art(hidden.renderer);
				load_sheet(hidden.renderer, TileSheet::SHEET_SLOTS);
				mock.map.init_tiles();
				for (int row = 0; row < mock.map.get_height(); ++row)
				{
					for (int col = 0; col < mock.map.get_width(); ++col)
					{
						mock.map.set_tile(
							Vector2D{ col, row },
							TileType::FLOOR);
					}
				}
				start = Vector2D{
					mock.map.get_width() / 2,
					mock.map.get_height() / 2,
				};
				put_the_hero_at_the_start();
			}

			[[nodiscard]] Player& hero() { return *mock.player; }

			// A hero with no walk behind them, and nobody and nothing else on
			// the level.
			void put_the_hero_at_the_start()
			{
				mock.menus.clear();
				mock.creatures.clear();
				mock.inventory.items.clear();
				mock.mousePathOverlay.clear();
				mock.player = std::make_unique<Player>(start);
				hero().healthPool =
					std::make_unique<HealthPool>(HERO_HIT_POINTS);
				hero().armorClass = std::make_unique<ArmorClass>(10);
				hero().experienceReward = std::make_unique<ExperienceReward>(0);
				hero().set_creature_class(CreatureClass::FIGHTER);
				hero().set_creature_level(1);
				hero().set_strength(10);

				ctx = mock.to_game_context();
				ctx.renderer = &hidden.renderer;
				ctx.gameState->set_game_status(GameStatus::IDLE);
				mock.map.compute_fov(ctx);
				hidden.renderer.set_camera_center(
					start.x,
					start.y,
					mock.map.get_width(),
					mock.map.get_height());
			}

			[[nodiscard]] bool is_walking() const
			{
				return !mock.mousePathOverlay.empty();
			}

			// A frame without input, in which a walk takes a step.
			void walk_on() { play_frame(ctx, GameKey::NONE, 0); }

			void walk_until_it_ends()
			{
				for (int step = 0; step < MOST_STEPS && is_walking(); ++step)
				{
					walk_on();
				}
				EXPECT_FALSE(is_walking()) << "the walk never ended";
			}

			void click(GameKey button, Vector2D tile)
			{
				const int tileSize = hidden.renderer.get_tile_size();
				SetMousePosition(
					tile.x * tileSize + tileSize / 2 -
						hidden.renderer.get_camera_x(),
					tile.y * tileSize + tileSize / 2 -
						hidden.renderer.get_camera_y());
				play_frame(ctx, button, 0);
			}

			void lay_a_potion(Vector2D tile)
			{
				InventoryOperations::add_item(
					mock.inventory,
					ItemCreator::create("health_potion", tile, ctx));
			}

			// A walk to a potion in the far east, with one step behind it.
			void begin_a_long_walk()
			{
				put_the_hero_at_the_start();
				lay_a_potion(start + FAR_EAST);
				click(GameKey::MOUSE_LEFT, start + FAR_EAST);
				walk_on();
				exit_unless(
					is_walking() && hero().position == start + DIR_E,
					"the walk never began");
			}

			// What the log has gained since it held this many lines.
			[[nodiscard]] std::vector<std::string> lines_since(
				size_t linesBefore) const
			{
				std::vector<std::string> lines{};
				for (
					size_t index = linesBefore;
					index < mock.messages.get_stored_message_count();
					++index)
				{
					std::string line{};
					for (
						const LogMessage& part :
						mock.messages.get_attack_message_at(index))
					{
						line += part.text;
					}
					lines.push_back(line);
				}
				return lines;
			}

			Creature& put_monster(MonsterId kind, Vector2D tile)
			{
				mock.creatures.push_back(
					MonsterCreator::create(tile, kind, ctx));
				return *mock.creatures.back();
			}

			// Plays a frame in which the hero has to stand still, and one more
			// to see that they stay.
			void expect_the_walk_is_over()
			{
				const Vector2D stoodAt = hero().position;
				const int before = ctx.gameState->get_time();
				walk_on();
				EXPECT_FALSE(is_walking()) << "the walk goes on";
				walk_on();
				EXPECT_EQ(hero().position, stoodAt) << "the hero walked on";
				EXPECT_EQ(ctx.gameState->get_time(), before)
					<< "standing still took time";
			}

			void expect_the_walk_goes_on()
			{
				const Vector2D stoodAt = hero().position;
				walk_on();
				EXPECT_TRUE(is_walking()) << "the walk ended";
				EXPECT_EQ(hero().position, stoodAt + DIR_E);
			}
		};

		// The enemy walks into view. The player who clicks again has seen it,
		// so that walk arrives.
		[[noreturn]] void an_enemy_who_appears_ends_the_walk()
		{
			OpenFloor open{};
			open.begin_a_long_walk();
			open.put_monster(MonsterId::GOBLIN, open.hero().position + NEARBY);
			open.expect_the_walk_is_over();

			open.click(GameKey::MOUSE_LEFT, open.start + FAR_EAST);
			open.walk_until_it_ends();
			EXPECT_EQ(open.hero().position, open.start + FAR_EAST)
				<< "a known enemy ended the walk";

			// One who was gone for a step and comes back has appeared again.
			open.begin_a_long_walk();
			Creature& goblin = open.put_monster(
				MonsterId::GOBLIN,
				open.hero().position + NEARBY);
			open.expect_the_walk_is_over();
			open.click(GameKey::MOUSE_LEFT, open.start + FAR_EAST);
			goblin.position = open.start - FAR_EAST;
			open.expect_the_walk_goes_on();
			goblin.position = open.hero().position + NEARBY;
			open.expect_the_walk_is_over();

			// A second one is new, whoever else is in view.
			open.begin_a_long_walk();
			open.put_monster(MonsterId::GOBLIN, open.hero().position + NEARBY);
			open.expect_the_walk_is_over();
			open.click(GameKey::MOUSE_LEFT, open.start + FAR_EAST);
			open.put_monster(MonsterId::GOBLIN, open.hero().position - NEARBY);
			open.expect_the_walk_is_over();
			finish_the_child();
		}

		// One line for each, and none for an enemy the hero knows.
		[[noreturn]] void each_new_enemy_is_named()
		{
			OpenFloor open{};
			const std::vector<std::string> goblinAndOrc{
				"You catch sight of a goblin.",
				"You catch sight of an orc.",
			};
			open.begin_a_long_walk();
			open.put_monster(MonsterId::GOBLIN, open.hero().position + NEARBY);
			open.put_monster(MonsterId::ORC, open.hero().position - NEARBY);
			size_t linesBefore = open.mock.messages.get_stored_message_count();
			open.expect_the_walk_is_over();
			EXPECT_EQ(open.lines_since(linesBefore), goblinAndOrc);

			// They are known now, and only the troll is news.
			open.click(GameKey::MOUSE_LEFT, open.start + FAR_EAST);
			open.put_monster(
				MonsterId::TROLL,
				open.hero().position + Vector2D{ 1, 3 });
			linesBefore = open.mock.messages.get_stored_message_count();
			open.expect_the_walk_is_over();
			EXPECT_EQ(
				open.lines_since(linesBefore),
				std::vector<std::string>{ "You catch sight of a troll." });

			// One with a name of its own is seen by that name.
			open.click(GameKey::MOUSE_LEFT, open.start + FAR_EAST);
			open.put_monster(
					MonsterId::GOBLIN,
					open.hero().position + Vector2D{ 2, 3 })
				.give_own_name("Valdus the Cruel");
			linesBefore = open.mock.messages.get_stored_message_count();
			open.expect_the_walk_is_over();
			EXPECT_EQ(
				open.lines_since(linesBefore),
				std::vector<std::string>{
					"You catch sight of Valdus the Cruel." });
			finish_the_child();
		}

		// The input was given before the player could see the enemy.
		[[noreturn]] void an_input_as_the_enemy_appears_only_stops()
		{
			OpenFloor open{};
			const auto expect_the_input_only_stops = [&open](const auto& give)
			{
				open.begin_a_long_walk();
				open.put_monster(
					MonsterId::GOBLIN,
					open.hero().position + NEARBY);
				const size_t linesBefore =
					open.mock.messages.get_stored_message_count();
				give();
				EXPECT_EQ(open.hero().position, open.start + DIR_E)
					<< "the input counted";
				EXPECT_TRUE(open.mock.menus.empty()) << "the input counted";
				open.expect_the_walk_is_over();
				EXPECT_EQ(open.lines_since(linesBefore).size(), 1u);
			};
			const auto click_onward = [&open]()
			{
				open.click(GameKey::MOUSE_LEFT, open.start + FAR_EAST);
			};
			const auto step_down = [&open]()
			{
				play_frame(open.ctx, GameKey::DOWN, 0);
			};
			const auto open_the_pack = [&open]()
			{
				play_frame(open.ctx, GameKey::NONE, 'i');
			};
			{
				SCOPED_TRACE("a click on the way ahead");
				expect_the_input_only_stops(click_onward);
			}
			{
				SCOPED_TRACE("a step");
				expect_the_input_only_stops(step_down);
			}
			{
				SCOPED_TRACE("the pack");
				expect_the_input_only_stops(open_the_pack);
			}
			finish_the_child();
		}

		// The enemy stands still and the hero's own steps bring it into view.
		[[noreturn]] void an_enemy_walked_up_to_ends_the_walk()
		{
			OpenFloor open{};
			open.begin_a_long_walk();
			const Vector2D lair = open.start + Vector2D{ 7, 2 };
			open.put_monster(MonsterId::GOBLIN, lair);
			for (
				int step = 0;
				step < MOST_STEPS && !open.mock.map.is_in_fov(lair);
				++step)
			{
				open.walk_on();
			}
			EXPECT_TRUE(open.mock.map.is_in_fov(lair))
				<< "the walk ended before the enemy was in view";
			open.expect_the_walk_is_over();
			finish_the_child();
		}

		// Nobody here is a danger the player can see.
		[[noreturn]] void nobody_else_ends_the_walk()
		{
			OpenFloor open{};
			const Vector2D nearby = open.start + DIR_E + NEARBY;

			{
				SCOPED_TRACE("a peaceful creature");
				open.begin_a_long_walk();
				open.put_monster(MonsterId::GOBLIN, nearby)
					.set_attitude(Attitude::PEACEFUL);
				open.expect_the_walk_goes_on();
			}
			{
				SCOPED_TRACE("a mimic that looks like an item");
				open.begin_a_long_walk();
				const Creature& mimic =
					open.put_monster(MonsterId::MIMIC, nearby);
				ASSERT_EQ(mimic.get_attitude(), Attitude::HOSTILE);
				open.expect_the_walk_goes_on();
			}
			{
				SCOPED_TRACE("an invisible enemy");
				open.begin_a_long_walk();
				open.put_monster(MonsterId::GOBLIN, nearby)
					.add_state(ActorState::IS_INVISIBLE);
				open.expect_the_walk_goes_on();
			}
			{
				SCOPED_TRACE("an enemy too far away to see");
				open.begin_a_long_walk();
				open.put_monster(MonsterId::GOBLIN, open.start - FAR_EAST);
				open.expect_the_walk_goes_on();
			}
			{
				SCOPED_TRACE("a dead enemy not yet cleared away");
				open.begin_a_long_walk();
				open.put_monster(MonsterId::GOBLIN, nearby).set_hp(0);
				open.expect_the_walk_goes_on();
			}
			finish_the_child();
		}

		[[noreturn]] void a_hit_ends_the_walk()
		{
			OpenFloor open{};
			const auto hurt_the_hero = [&open]()
			{
				open.hero().take_damage(1, open.ctx, DamageType::PHYSICAL);
			};

			open.begin_a_long_walk();
			hurt_the_hero();
			EXPECT_EQ(open.hero().get_hp(), HERO_HIT_POINTS - 1);
			open.expect_the_walk_is_over();

			// The hurt hero walks on when told to, and healing is no hit.
			open.click(GameKey::MOUSE_LEFT, open.start + FAR_EAST);
			open.expect_the_walk_goes_on();
			EXPECT_EQ(open.hero().heal(1), 1);
			open.expect_the_walk_goes_on();

			// The next hit leaves as many hit points as the walk began with.
			hurt_the_hero();
			open.expect_the_walk_is_over();

			// A hit the hero's temporary hit points take is a hit all the same.
			open.begin_a_long_walk();
			open.hero().set_temp_hp(5);
			open.walk_on();
			hurt_the_hero();
			EXPECT_EQ(open.hero().get_hp(), HERO_HIT_POINTS);
			open.expect_the_walk_is_over();
			finish_the_child();
		}

		// The enemy comes into view from the goal itself, four tiles away, and
		// from no tile before it.
		[[noreturn]] void danger_at_the_goal_stops_the_errand()
		{
			OpenFloor open{};
			const Vector2D goal = open.start + Vector2D{ 3, 0 };
			open.lay_a_potion(goal);
			open.put_monster(MonsterId::GOBLIN, goal + Vector2D{ 0, 4 });
			open.click(GameKey::MOUSE_LEFT, goal);
			const size_t linesBefore =
				open.mock.messages.get_stored_message_count();
			open.walk_until_it_ends();
			const std::vector<std::string> potionThenGoblin{
				"There's a red potion here",
				"You catch sight of a goblin.",
			};
			EXPECT_EQ(open.lines_since(linesBefore), potionThenGoblin);
			EXPECT_EQ(open.hero().position, goal);
			EXPECT_EQ(open.mock.inventory.items.size(), 1u)
				<< "the hero stooped for a potion in front of the enemy";
			EXPECT_TRUE(open.hero().inventoryData.items.empty());
			open.expect_the_walk_is_over();

			// With nobody there the walk ends in the picking up.
			open.put_the_hero_at_the_start();
			open.lay_a_potion(goal);
			open.click(GameKey::MOUSE_LEFT, goal);
			open.walk_until_it_ends();
			EXPECT_TRUE(open.mock.inventory.items.empty());
			EXPECT_EQ(open.hero().inventoryData.items.size(), 1u);
			finish_the_child();
		}

		[[noreturn]] void a_click_during_a_walk_counts()
		{
			OpenFloor open{};
			const Vector2D newGoal = open.start + Vector2D{ -5, 1 };

			// On the map: the hero turns round and goes there.
			open.begin_a_long_walk();
			open.click(GameKey::MOUSE_LEFT, newGoal);
			EXPECT_EQ(open.hero().position, open.start + DIR_E)
				<< "the click also took a step of the old walk";
			open.walk_until_it_ends();
			EXPECT_EQ(open.hero().position, newGoal);

			// On the panels: the hero stops.
			open.begin_a_long_walk();
			SetMousePosition(GetScreenWidth() / 2, GetScreenHeight() - 5);
			play_frame(open.ctx, GameKey::MOUSE_LEFT, 0);
			EXPECT_TRUE(open.mock.menus.empty());
			open.expect_the_walk_is_over();

			// With the right button: the hero stops and the menu opens.
			open.begin_a_long_walk();
			open.click(GameKey::MOUSE_RIGHT, newGoal);
			EXPECT_EQ(open.mock.menus.size(), 1u) << "no menu opened";
			open.expect_the_walk_is_over();
			finish_the_child();
		}

		// Every key ends the walk. What it does otherwise, it does now too.
		[[noreturn]] void a_key_during_a_walk_counts()
		{
			OpenFloor open{};
			const auto press_during_a_walk = [&open](GameKey key, int character)
			{
				open.begin_a_long_walk();
				play_frame(open.ctx, key, character);
			};

			press_during_a_walk(GameKey::DOWN, 0);
			EXPECT_EQ(open.hero().position, open.start + DIR_E + DIR_S);
			open.expect_the_walk_is_over();

			press_during_a_walk(GameKey::NONE, 'i');
			EXPECT_EQ(open.mock.menus.size(), 1u) << "the pack stayed shut";
			open.expect_the_walk_is_over();

			// No command is on this letter.
			press_during_a_walk(GameKey::NONE, 'y');
			EXPECT_TRUE(open.mock.menus.empty());
			open.expect_the_walk_is_over();
			finish_the_child();
		}

		// The first Escape stops the hero, and the second opens the menu.
		[[noreturn]] void escape_only_stops_the_walk()
		{
			OpenFloor open{};
			open.begin_a_long_walk();
			play_frame(open.ctx, GameKey::ESCAPE, 0);
			EXPECT_TRUE(open.mock.menus.empty()) << "Escape opened a menu too";
			open.expect_the_walk_is_over();
			play_frame(open.ctx, GameKey::ESCAPE, 0);
			EXPECT_EQ(open.mock.menus.size(), 1u);
			finish_the_child();
		}

		// A hero caught in a web struggles once a frame while the walk lasts.
		// Danger ends that too, and the next struggle is the player's to ask
		// for.
		[[noreturn]] void danger_ends_the_struggle_in_a_web()
		{
			OpenFloor open{};
			open.begin_a_long_walk();
			open.hero().apply_web_effect(9, 9, open.hero().position);
			open.put_monster(MonsterId::GOBLIN, open.hero().position + NEARBY);
			const int before = open.ctx.gameState->get_time();
			open.walk_on();
			EXPECT_FALSE(open.is_walking());
			EXPECT_EQ(open.ctx.gameState->get_time(), before)
				<< "the hero struggled on by themselves";
			EXPECT_TRUE(open.hero().is_webbed());
			finish_the_child();
		}

		// Runs one child and turns its code into a pass, a skip or a failure.
		void expect_child_passes(void (*childBody)())
		{
			const int childExitCode = exit_code_in_child(childBody);
			if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
			{
				GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
			}
			EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED);
		}
	} // namespace

	TEST(WalkEndTest, AnEnemyWhoAppearsEndsTheWalk)
	{
		expect_child_passes(&an_enemy_who_appears_ends_the_walk);
	}

	TEST(WalkEndTest, EachNewEnemyIsNamed)
	{
		expect_child_passes(&each_new_enemy_is_named);
	}

	TEST(WalkEndTest, AnInputAsTheEnemyAppearsOnlyStops)
	{
		expect_child_passes(&an_input_as_the_enemy_appears_only_stops);
	}

	TEST(WalkEndTest, AnEnemyWalkedUpToEndsTheWalk)
	{
		expect_child_passes(&an_enemy_walked_up_to_ends_the_walk);
	}

	TEST(WalkEndTest, NobodyElseEndsTheWalk)
	{
		expect_child_passes(&nobody_else_ends_the_walk);
	}

	TEST(WalkEndTest, AHitEndsTheWalk)
	{
		expect_child_passes(&a_hit_ends_the_walk);
	}

	TEST(WalkEndTest, DangerAtTheGoalStopsTheErrand)
	{
		expect_child_passes(&danger_at_the_goal_stops_the_errand);
	}

	TEST(WalkEndTest, AClickDuringAWalkCounts)
	{
		expect_child_passes(&a_click_during_a_walk_counts);
	}

	TEST(WalkEndTest, AKeyDuringAWalkCounts)
	{
		expect_child_passes(&a_key_during_a_walk_counts);
	}

	TEST(WalkEndTest, EscapeOnlyStopsTheWalk)
	{
		expect_child_passes(&escape_only_stops_the_walk);
	}

	TEST(WalkEndTest, DangerEndsTheStruggleInAWeb)
	{
		expect_child_passes(&danger_ends_the_struggle_in_a_web);
	}

} // namespace CppRL
