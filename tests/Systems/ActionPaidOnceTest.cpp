// file: ActionPaidOnceTest.cpp
// What each of the player's actions costs on the clock, by key and by mouse.
// The function that performs an action pays for it, once, so the two ways of
// asking for one action cost the same, and an action that was refused costs
// nothing.
//
// Expected costs come from the rules: a round is 120 time units, a step or a
// door is one round, and one blow is a round divided by the attacks per round,
// so a fighter with two attacks pays 60 for a blow.
//
// The key tests need no window. The mouse and inventory tests run in a child
// process with tests/mocks/HiddenRenderer.h, and skip with the reason where
// there is no OpenGL driver.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     cd build/bin/Debug
//     ./test_exe.exe --gtest_filter=ActionPaidOnceTest.*

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <raylib.h>

#include "src/ArmorClass.h"
#include "src/Attitude.h"
#include "src/Creature.h"
#include "src/CreatureClass.h"
#include "src/Decoration.h"
#include "src/EquipmentSlot.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/HealthPool.h"
#include "src/InputSystem.h"
#include "src/InventoryOperations.h"
#include "src/InventoryUI.h"
#include "src/Item.h"
#include "src/ItemCreator.h"
#include "src/ItemIdentification.h"
#include "src/LogMessage.h"
#include "src/Map.h"
#include "src/MessageSystem.h"
#include "src/MonsterCreator.h"
#include "src/MonsterRegistry.h"
#include "src/Player.h"
#include "src/PlayerAttacker.h"
#include "src/PlayerController.h"
#include "src/Renderer.h"
#include "src/ShopKeeper.h"
#include "src/TileRef.h"
#include "src/TileType.h"
#include "src/Trap.h"
#include "src/TurnSchedule.h"
#include "src/Vector2D.h"
#include "tests/mocks/HiddenRenderer.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		constexpr Vector2D START{ 10, 10 };
		constexpr Vector2D EAST{ 11, 10 };
		constexpr float TWO_ATTACKS = 2.0f;
		constexpr int ONE_ROUND = TIME_UNITS_PER_ROUND;
		constexpr int ONE_BLOW_OF_TWO = TIME_UNITS_PER_ROUND / 2;
		// Enough that no blow in a test ends a life.
		constexpr int MANY_HIT_POINTS = 1000;
		// The confused stumble's direction roll indexes N, S, W, E and the
		// diagonals; 3 is east.
		constexpr int STUMBLE_EAST = 3;

		// An open room with a fighter of two attacks at START, and what each
		// input costs that fighter.
		class ClockWorld
		{
		public:
			MockGameContext mock{};
			GameContext ctx{};

			ClockWorld()
			{
				mock.player = std::make_unique<Player>(START);
				Player& hero = *mock.player;
				hero.set_creature_class(CreatureClass::FIGHTER);
				hero.experienceReward = std::make_unique<ExperienceReward>(0);
				hero.armorClass = std::make_unique<ArmorClass>(10);
				hero.healthPool = std::make_unique<HealthPool>(MANY_HIT_POINTS);
				hero.attacker = std::make_unique<PlayerAttacker>(hero);
				hero.set_thaco(20);
				hero.set_strength(10);
				hero.set_dexterity(10);
				hero.set_constitution(10);
				hero.set_wisdom(10);
				hero.set_attacks_per_round(TWO_ATTACKS);
				ctx = mock.to_game_context();
				// Between turns, as play is; a level still starting up charges
				// a walk nothing.
				ctx.gameState->set_game_status(GameStatus::IDLE);

				mock.map.init_tiles();
				for (int row = 5; row < 16; ++row)
				{
					for (int col = 5; col < 20; ++col)
					{
						mock.map.set_tile(
							Vector2D{ col, row },
							TileType::FLOOR);
					}
				}
				mock.stairs.position = Vector2D{ 19, 15 };
				mock.map.compute_fov(ctx);
			}

			// One frame of input as the game loop runs it, and the time it
			// took.
			int cost_of(GameKey key, int character)
			{
				const int before = ctx.gameState->get_time();
				if (key != GameKey::NONE || character != 0)
				{
					ctx.inputSystem->queue_key(key, character);
				}
				ctx.inputHandler->reset_key();
				ctx.inputSystem->poll();
				ctx.inputHandler->key_store();
				ctx.inputHandler->key_listen(*ctx.inputSystem);
				mock.player->controller->update(ctx);
				return ctx.gameState->get_time() - before;
			}

			int cost_of_stepping_east() { return cost_of(GameKey::RIGHT, 0); }

			// A door command, then the direction it asks for.
			int cost_of_door_key(char command)
			{
				const int asked = cost_of(GameKey::NONE, command);
				return asked + cost_of(GameKey::RIGHT, 0);
			}

			Creature& add_goblin(Vector2D position)
			{
				auto goblin =
					MonsterCreator::create(position, MonsterId::GOBLIN, ctx);
				goblin->healthPool =
					std::make_unique<HealthPool>(MANY_HIT_POINTS);
				mock.creatures.push_back(std::move(goblin));
				return *mock.creatures.back();
			}

			Creature& add_peaceful(Vector2D position, bool stepsAside)
			{
				Creature& peaceful = add_goblin(position);
				peaceful.set_attitude(Attitude::PEACEFUL);
				peaceful.set_displaceable(stepsAside);
				return peaceful;
			}

			void add_barrel(Vector2D position, int hitPoints)
			{
				auto barrel = std::make_unique<Decoration>();
				barrel->position = position;
				barrel->name = "barrel";
				barrel->hp = hitPoints;
				mock.decorations.push_back(std::move(barrel));
			}

			void put_on_floor(const char* itemKey, Vector2D position)
			{
				InventoryOperations::add_item(
					mock.inventory,
					ItemCreator::create(itemKey, position, ctx));
			}

			[[nodiscard]] bool was_said(std::string_view wanted) const
			{
				for (
					size_t index = 0;
					index < ctx.messageSystem->get_stored_message_count();
					++index)
				{
					std::string whole{};
					for (
						const LogMessage& run :
						ctx.messageSystem->get_attack_message_at(index))
					{
						whole += run.text;
					}
					if (whole.find(wanted) != std::string::npos)
					{
						return true;
					}
				}
				return false;
			}
		};

		// The same world with a hidden window, so a click has a tile under it
		// and a menu can open.
		class WindowedWorld
		{
		public:
			HiddenRenderer hidden{};
			ClockWorld world{};

			WindowedWorld()
			{
				load_menu_art(hidden.renderer);
				// The pack's equipment page draws its slots.
				load_sheet(hidden.renderer, TileSheet::SHEET_SLOTS);
				world.ctx.renderer = &hidden.renderer;
				// The camera follows the hero, as in play.
				hidden.renderer.set_camera_center(
					START.x,
					START.y,
					get_map_width(),
					get_map_height());
			}

			// Puts the pointer on the middle of a tile.
			void point_at(Vector2D tile)
			{
				const int tileSize = hidden.renderer.get_tile_size();
				SetMousePosition(
					tile.x * tileSize + tileSize / 2 -
						hidden.renderer.get_camera_x(),
					tile.y * tileSize + tileSize / 2 -
						hidden.renderer.get_camera_y());
			}

			// Runs the walk a click began until it ends, and what it cost.
			int cost_of_the_walk()
			{
				constexpr int MOST_STEPS = 40;
				int total = 0;
				for (
					int step = 0;
					step < MOST_STEPS && !world.mock.mousePathOverlay.empty();
					++step)
				{
					total += world.cost_of(GameKey::NONE, 0);
				}
				EXPECT_TRUE(world.mock.mousePathOverlay.empty())
					<< "the walk never ended";
				return total;
			}

			int cost_of_clicking(Vector2D tile)
			{
				point_at(tile);
				const int clicked = world.cost_of(GameKey::MOUSE_LEFT, 0);
				return clicked + cost_of_the_walk();
			}

			// One frame of the menu stack with a key pressed, and its cost.
			int cost_in_menu(GameKey key, int character)
			{
				GameContext& ctx = world.ctx;
				const int before = ctx.gameState->get_time();
				ctx.inputSystem->queue_key(key, character);
				hidden.renderer.begin_frame();
				ctx.menuManager->handle_menus(*ctx.menus, ctx);
				hidden.renderer.end_frame();
				return ctx.gameState->get_time() - before;
			}

			// The tile's context menu, its first entry, and any walk it began.
			int cost_of_first_menu_entry(Vector2D tile)
			{
				point_at(tile);
				const int opened = world.cost_of(GameKey::MOUSE_RIGHT, 0);
				EXPECT_EQ(world.mock.menus.size(), 1u)
					<< "the right-click opened no menu";
				const int chosen = cost_in_menu(GameKey::ENTER, 0);
				return opened + chosen + cost_of_the_walk();
			}
		};

		// Runs a body in a child and passes when the child did, or skips where
		// no window can open.
		void run_in_a_window(void (*body)())
		{
			const int childExitCode = exit_code_in_child(body);
			if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
			{
				GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
			}
			EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED)
				<< "the child's check that failed is in its output above";
		}

		void a_clicked_step_costs_what_a_key_step_does()
		{
			WindowedWorld open{};
			EXPECT_EQ(open.cost_of_clicking(EAST), ONE_ROUND);
			EXPECT_EQ(open.world.mock.player->position, EAST);
			finish_the_child();
		}

		void a_clicked_walk_costs_a_round_a_tile()
		{
			WindowedWorld open{};
			const Vector2D fourAway{ START.x + 4, START.y };
			EXPECT_EQ(open.cost_of_clicking(fourAway), 4 * ONE_ROUND);
			EXPECT_EQ(open.world.mock.player->position, fourAway);
			finish_the_child();
		}

		// The route is planned on open floor and a wall stands on it before the
		// step.
		void a_refused_walk_step_costs_nothing()
		{
			WindowedWorld open{};
			open.point_at(Vector2D{ START.x + 4, START.y });
			open.world.cost_of(GameKey::MOUSE_LEFT, 0);
			for (int row = 5; row < 16; ++row)
			{
				open.world.mock.map.set_tile(
					Vector2D{ EAST.x, row },
					TileType::WALL);
			}
			EXPECT_EQ(open.world.cost_of(GameKey::NONE, 0), 0);
			EXPECT_EQ(open.world.mock.player->position, START);
			EXPECT_TRUE(open.world.mock.mousePathOverlay.empty());
			finish_the_child();
		}

		void a_clicked_blow_costs_one_attack()
		{
			WindowedWorld open{};
			open.world.add_goblin(EAST);
			EXPECT_EQ(open.cost_of_clicking(EAST), ONE_BLOW_OF_TWO);
			finish_the_child();
		}

		void a_blow_from_the_menu_costs_one_attack()
		{
			WindowedWorld open{};
			open.world.add_goblin(EAST);
			EXPECT_EQ(open.cost_of_first_menu_entry(EAST), ONE_BLOW_OF_TWO);
			finish_the_child();
		}

		// The menu opens at the clicked tile's corner, so the top pixel of its
		// first entry is a border below that. The camera stands between two
		// rows of tiles, as it does in play.
		void a_clicked_menu_entry_costs_one_attack()
		{
			WindowedWorld open{};
			const Renderer& renderer = open.hidden.renderer;
			const int tileTop =
				EAST.y * renderer.get_tile_size() - renderer.get_camera_y();
			EXPECT_NE(tileTop % renderer.get_tile_size(), 0);
			open.world.add_goblin(EAST);

			open.point_at(EAST);
			EXPECT_EQ(open.world.cost_of(GameKey::MOUSE_RIGHT, 0), 0);
			SetMousePosition(GetMouseX(), tileTop + UI_PANEL_ROW_BORDER);
			EXPECT_EQ(
				open.cost_in_menu(GameKey::MOUSE_LEFT, 0),
				ONE_BLOW_OF_TWO);
			finish_the_child();
		}

		void a_clicked_barrel_costs_one_attack()
		{
			WindowedWorld open{};
			open.world.add_barrel(EAST, 5);
			EXPECT_EQ(open.cost_of_clicking(EAST), ONE_BLOW_OF_TWO);
			EXPECT_EQ(open.world.mock.decorations.front()->hp, 4);
			finish_the_child();
		}

		void a_clicked_swap_costs_a_round()
		{
			WindowedWorld open{};
			open.world.add_peaceful(EAST, true);
			EXPECT_EQ(open.cost_of_clicking(EAST), ONE_ROUND);
			EXPECT_EQ(open.world.mock.player->position, EAST);
			finish_the_child();
		}

		void trading_costs_a_round_by_key_and_by_click()
		{
			{
				WindowedWorld open{};
				open.world.add_peaceful(EAST, false).shop =
					std::make_unique<ShopKeeper>();
				EXPECT_EQ(open.world.cost_of_stepping_east(), ONE_ROUND);
				EXPECT_EQ(open.world.mock.menus.size(), 1u);

				open.world.mock.menus.clear();
				EXPECT_EQ(open.cost_of_clicking(EAST), ONE_ROUND);
				EXPECT_EQ(open.world.mock.menus.size(), 1u);
			}
			finish_the_child();
		}

		// The question takes no time; the blow it leads to is paid as any blow.
		void attacking_the_peaceful_costs_only_the_blow()
		{
			WindowedWorld open{};
			open.world.add_peaceful(EAST, false);
			EXPECT_EQ(open.world.cost_of_stepping_east(), 0);
			EXPECT_EQ(open.world.mock.menus.size(), 1u);
			EXPECT_EQ(open.cost_in_menu(GameKey::NONE, 'n'), 0);

			EXPECT_EQ(open.world.cost_of_stepping_east(), 0);
			EXPECT_EQ(open.cost_in_menu(GameKey::NONE, 'y'), ONE_BLOW_OF_TWO);
			finish_the_child();
		}

		void picking_up_by_click_costs_the_steps_and_a_round()
		{
			WindowedWorld open{};
			open.world.put_on_floor("dagger", EAST);
			EXPECT_EQ(open.cost_of_clicking(EAST), 2 * ONE_ROUND);
			EXPECT_TRUE(open.world.mock.inventory.items.empty());

			open.world.put_on_floor("dagger", EAST);
			EXPECT_EQ(open.cost_of_clicking(EAST), ONE_ROUND);
			EXPECT_TRUE(open.world.mock.inventory.items.empty());
			finish_the_child();
		}

		void a_door_worked_from_the_menu_costs_a_round()
		{
			WindowedWorld open{};
			open.world.mock.map.set_tile(EAST, TileType::CLOSED_DOOR);
			EXPECT_EQ(open.cost_of_first_menu_entry(EAST), ONE_ROUND);
			EXPECT_TRUE(open.world.mock.map.is_open_door(EAST));
			EXPECT_TRUE(open.world.was_said("You open the door."));

			EXPECT_EQ(open.cost_of_first_menu_entry(EAST), ONE_ROUND);
			EXPECT_FALSE(open.world.mock.map.is_open_door(EAST));
			finish_the_child();
		}

		void a_far_door_costs_the_steps_and_a_round()
		{
			WindowedWorld open{};
			const Vector2D farDoor{ START.x + 4, START.y };
			open.world.mock.map.set_tile(farDoor, TileType::CLOSED_DOOR);
			EXPECT_EQ(open.cost_of_first_menu_entry(farDoor), 4 * ONE_ROUND);
			EXPECT_TRUE(open.world.mock.map.is_open_door(farDoor));
			finish_the_child();
		}

		// A creature in the doorway keeps the door open, so nothing was done.
		void a_door_that_will_not_close_costs_nothing()
		{
			WindowedWorld open{};
			open.world.mock.map.set_tile(EAST, TileType::OPEN_DOOR);
			open.world.add_goblin(EAST);
			EXPECT_EQ(open.cost_of_first_menu_entry(EAST), 0);
			EXPECT_TRUE(open.world.mock.map.is_open_door(EAST));
			finish_the_child();
		}

		// A lock too strong for the player is refused by the mouse as by the
		// key, and says so.
		void a_locked_door_from_the_menu_is_refused_and_free()
		{
			WindowedWorld open{};
			open.world.mock.map.set_tile(EAST, TileType::CLOSED_DOOR);
			EXPECT_TRUE(open.world.mock.map.lock_door(EAST));
			EXPECT_EQ(open.cost_of_first_menu_entry(EAST), 0);
			EXPECT_FALSE(open.world.mock.map.is_open_door(EAST));
			EXPECT_TRUE(open.world.was_said("The door is locked."));
			finish_the_child();
		}

		// The inventory open on what is worn, its cursor on the head slot.
		class OpenEquipment
		{
		public:
			WindowedWorld window{};

			explicit OpenEquipment(BlessingStatus blessing)
			{
				ClockWorld& world = window.world;
				auto helm =
					ItemCreator::create("helm_of_telepathy", START, world.ctx);
				helm->enhancement.blessing = blessing;
				world.mock.player->equip_item(
					std::move(helm),
					EquipmentSlot::HEAD,
					world.ctx);
				EXPECT_NE(worn(), nullptr);
				world.mock.menus.push_back(
					std::make_unique<InventoryUI>(
						*world.mock.player,
						InventoryScreen::EQUIPMENT,
						world.ctx));
			}

			[[nodiscard]] const Item* worn() const
			{
				return window.world.mock.player->get_equipped_item(
					EquipmentSlot::HEAD);
			}
		};

		void taking_off_costs_a_round()
		{
			OpenEquipment open{ BlessingStatus::UNCURSED };
			EXPECT_EQ(open.window.cost_in_menu(GameKey::ENTER, 0), ONE_ROUND);
			EXPECT_EQ(open.worn(), nullptr);
			EXPECT_TRUE(open.window.world.was_said("You unequipped the"));
			finish_the_child();
		}

		void a_cursed_item_that_stays_on_costs_nothing()
		{
			OpenEquipment open{ BlessingStatus::CURSED };
			EXPECT_EQ(open.window.cost_in_menu(GameKey::ENTER, 0), 0);
			EXPECT_EQ(open.window.cost_in_menu(GameKey::DROP, 0), 0);
			EXPECT_NE(open.worn(), nullptr);
			EXPECT_FALSE(open.window.world.was_said("You unequipped the"));
			finish_the_child();
		}

		// Off the head and onto the floor is one act; an empty slot is none.
		void dropping_a_worn_item_costs_one_round()
		{
			OpenEquipment open{ BlessingStatus::UNCURSED };
			EXPECT_EQ(open.window.cost_in_menu(GameKey::DROP, 0), ONE_ROUND);
			EXPECT_EQ(open.worn(), nullptr);
			EXPECT_EQ(open.window.world.mock.inventory.items.size(), 1u);

			EXPECT_EQ(open.window.cost_in_menu(GameKey::DROP, 0), 0);
			finish_the_child();
		}

		void dropping_from_the_pack_costs_one_round()
		{
			WindowedWorld open{};
			ClockWorld& world = open.world;
			EXPECT_TRUE(
				InventoryOperations::add_item(
					world.mock.player->inventoryData,
					ItemCreator::create("dagger", START, world.ctx))
					.has_value());
			world.mock.menus.push_back(
				std::make_unique<InventoryUI>(
					*world.mock.player,
					InventoryScreen::BACKPACK,
					world.ctx));
			EXPECT_EQ(open.cost_in_menu(GameKey::DROP, 0), ONE_ROUND);
			EXPECT_EQ(world.mock.inventory.items.size(), 1u);
			EXPECT_EQ(open.cost_in_menu(GameKey::DROP, 0), 0);
			finish_the_child();
		}
	} // namespace

	TEST(ActionPaidOnceTest, AStepByKeyCostsARound)
	{
		ClockWorld world{};
		EXPECT_EQ(world.cost_of_stepping_east(), ONE_ROUND);
		EXPECT_EQ(world.mock.player->position, EAST);
	}

	TEST(ActionPaidOnceTest, ABlowByKeyCostsOneAttack)
	{
		ClockWorld world{};
		world.add_goblin(EAST);
		EXPECT_EQ(world.cost_of_stepping_east(), ONE_BLOW_OF_TWO);
	}

	// Furniture is struck as a creature is, the blow that breaks it included.
	TEST(ActionPaidOnceTest, ABlowAtABarrelCostsOneAttack)
	{
		ClockWorld world{};
		world.add_barrel(EAST, 2);
		EXPECT_EQ(world.cost_of_stepping_east(), ONE_BLOW_OF_TWO);
		EXPECT_EQ(world.cost_of_stepping_east(), ONE_BLOW_OF_TWO);
		EXPECT_TRUE(world.mock.decorations.front()->isBroken);
	}

	TEST(ActionPaidOnceTest, ASwapByKeyCostsARound)
	{
		ClockWorld world{};
		world.add_peaceful(EAST, true);
		EXPECT_EQ(world.cost_of_stepping_east(), ONE_ROUND);
		EXPECT_EQ(world.mock.player->position, EAST);
	}

	// The step was taken and the trap stopped it, so its round is gone.
	TEST(ActionPaidOnceTest, AStepStoppedByATrapCostsARound)
	{
		ClockWorld world{};
		world.mock.traps.push_back(
			std::make_unique<Trap>(
				EAST,
				TrapType::DART,
				world.mock.tile_config));
		EXPECT_EQ(world.cost_of_stepping_east(), ONE_ROUND);
		EXPECT_EQ(world.mock.player->position, START);
	}

	TEST(ActionPaidOnceTest, AConfusedStepCostsARound)
	{
		ClockWorld world{};
		world.mock.player->apply_confusion(5, 0);
		world.mock.dice.set_next_roll(1);
		world.mock.dice.set_next_roll(STUMBLE_EAST);
		EXPECT_EQ(world.cost_of(GameKey::WAIT, 0), ONE_ROUND);
		EXPECT_EQ(world.mock.player->position, EAST);
	}

	// The round went to the stumble, wherever it led.
	TEST(ActionPaidOnceTest, AConfusedStumbleIntoAWallCostsARound)
	{
		ClockWorld world{};
		world.mock.map.set_tile(EAST, TileType::WALL);
		world.mock.player->apply_confusion(5, 0);
		world.mock.dice.set_next_roll(1);
		world.mock.dice.set_next_roll(STUMBLE_EAST);
		EXPECT_EQ(world.cost_of(GameKey::WAIT, 0), ONE_ROUND);
		EXPECT_EQ(world.mock.player->position, START);
	}

	TEST(ActionPaidOnceTest, AStepIntoAWallByKeyCostsNothing)
	{
		ClockWorld world{};
		world.mock.map.set_tile(EAST, TileType::WALL);
		EXPECT_EQ(world.cost_of_stepping_east(), 0);
	}

	TEST(ActionPaidOnceTest, ADoorByKeyCostsARoundAndNothingWhenRefused)
	{
		ClockWorld world{};
		world.mock.map.set_tile(EAST, TileType::CLOSED_DOOR);
		EXPECT_EQ(world.cost_of_door_key('o'), ONE_ROUND);
		EXPECT_EQ(world.cost_of_door_key('o'), 0);
		EXPECT_EQ(world.cost_of_door_key('k'), ONE_ROUND);
		EXPECT_EQ(world.cost_of_door_key('k'), 0);
	}

	TEST(ActionPaidOnceTest, PickingUpByKeyCostsARound)
	{
		ClockWorld world{};
		world.put_on_floor("dagger", START);
		EXPECT_EQ(world.cost_of(GameKey::NONE, 'p'), ONE_ROUND);
		EXPECT_TRUE(world.mock.inventory.items.empty());
	}

	TEST(ActionPaidOnceTest, AClickedStepCostsWhatAKeyStepDoes)
	{
		run_in_a_window(&a_clicked_step_costs_what_a_key_step_does);
	}

	TEST(ActionPaidOnceTest, AClickedWalkCostsARoundATile)
	{
		run_in_a_window(&a_clicked_walk_costs_a_round_a_tile);
	}

	TEST(ActionPaidOnceTest, ARefusedWalkStepCostsNothing)
	{
		run_in_a_window(&a_refused_walk_step_costs_nothing);
	}

	TEST(ActionPaidOnceTest, AClickedBlowCostsOneAttack)
	{
		run_in_a_window(&a_clicked_blow_costs_one_attack);
	}

	TEST(ActionPaidOnceTest, ABlowFromTheMenuCostsOneAttack)
	{
		run_in_a_window(&a_blow_from_the_menu_costs_one_attack);
	}

	TEST(ActionPaidOnceTest, AClickedMenuEntryCostsOneAttack)
	{
		run_in_a_window(&a_clicked_menu_entry_costs_one_attack);
	}

	TEST(ActionPaidOnceTest, AClickedBarrelCostsOneAttack)
	{
		run_in_a_window(&a_clicked_barrel_costs_one_attack);
	}

	TEST(ActionPaidOnceTest, AClickedSwapCostsARound)
	{
		run_in_a_window(&a_clicked_swap_costs_a_round);
	}

	TEST(ActionPaidOnceTest, TradingCostsARoundByKeyAndByClick)
	{
		run_in_a_window(&trading_costs_a_round_by_key_and_by_click);
	}

	TEST(ActionPaidOnceTest, AttackingThePeacefulCostsOnlyTheBlow)
	{
		run_in_a_window(&attacking_the_peaceful_costs_only_the_blow);
	}

	TEST(ActionPaidOnceTest, PickingUpByClickCostsTheStepsAndARound)
	{
		run_in_a_window(&picking_up_by_click_costs_the_steps_and_a_round);
	}

	TEST(ActionPaidOnceTest, ADoorWorkedFromTheMenuCostsARound)
	{
		run_in_a_window(&a_door_worked_from_the_menu_costs_a_round);
	}

	TEST(ActionPaidOnceTest, AFarDoorCostsTheStepsAndARound)
	{
		run_in_a_window(&a_far_door_costs_the_steps_and_a_round);
	}

	TEST(ActionPaidOnceTest, ADoorThatWillNotCloseCostsNothing)
	{
		run_in_a_window(&a_door_that_will_not_close_costs_nothing);
	}

	TEST(ActionPaidOnceTest, ALockedDoorFromTheMenuIsRefusedAndFree)
	{
		run_in_a_window(&a_locked_door_from_the_menu_is_refused_and_free);
	}

	TEST(ActionPaidOnceTest, TakingOffCostsARound)
	{
		run_in_a_window(&taking_off_costs_a_round);
	}

	TEST(ActionPaidOnceTest, ACursedItemThatStaysOnCostsNothing)
	{
		run_in_a_window(&a_cursed_item_that_stays_on_costs_nothing);
	}

	TEST(ActionPaidOnceTest, DroppingAWornItemCostsOneRound)
	{
		run_in_a_window(&dropping_a_worn_item_costs_one_round);
	}

	TEST(ActionPaidOnceTest, DroppingFromThePackCostsOneRound)
	{
		run_in_a_window(&dropping_from_the_pack_costs_one_round);
	}

	// end of file: ActionPaidOnceTest.cpp

} // namespace CppRL
