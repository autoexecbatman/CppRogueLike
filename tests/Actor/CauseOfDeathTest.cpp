// file: CauseOfDeathTest.cpp
// What the death screen puts the hero's death down to. Every way to die is
// played through the code that deals it, and the words are read off the dead
// hero: "Killed by a goblin", "Starved to death".
//
// Run it from the folder CTest uses:
//
//     cmake --build build --config Debug --target test_exe
//     cd build/bin/Debug
//     ./test_exe.exe --gtest_filter=CauseOfDeath*

#include <gtest/gtest.h>

#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>
#include <raylib.h>

#include "src/ArmorClass.h"
#include "src/BaseMenu.h"
#include "src/Colors.h"
#include "src/Creature.h"
#include "src/CreatureClass.h"
#include "src/DamageSource.h"
#include "src/DeathMenu.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/GameLoopCoordinator.h"
#include "src/HealthPool.h"
#include "src/HungerSystem.h"
#include "src/InputSystem.h"
#include "src/InventoryOperations.h"
#include "src/Item.h"
#include "src/ItemCreator.h"
#include "src/Lifespan.h"
#include "src/Map.h"
#include "src/MenuManager.h"
#include "src/MonsterCreator.h"
#include "src/MonsterStrike.h"
#include "src/Pickable.h"
#include "src/Player.h"
#include "src/PlayerRaceState.h"
#include "src/Renderer.h"
#include "src/SpellRegistry.h"
#include "src/SpellSystem.h"
#include "src/Spellcasting.h"
#include "src/TileRef.h"
#include "src/TileType.h"
#include "src/Trap.h"
#include "src/TurnSchedule.h"
#include "src/Vector2D.h"
#include "src/Wording.h"
#include "tests/mocks/HiddenRenderer.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		constexpr int CORRIDOR_ROW{ 5 };
		constexpr Vector2D HERO_TILE{ 4, CORRIDOR_ROW };
		constexpr Vector2D BESIDE{ 5, CORRIDOR_ROW };
		// Outside the burst of a fireball on the hero: no caster stands in it.
		constexpr Vector2D A_SPELLS_THROW_AWAY{ 10, CORRIDOR_ROW };

		// Survives a bite and dies of a giant spider's venom.
		constexpr int A_FEW_HIT_POINTS{ 12 };
		// Past every breath the hero could hold.
		constexpr int LONG_AFTER{ 1000000 };

		// A hero on the edge of death in a lit corridor.
		class LastStand
		{
		public:
			MockGameContext mock{};
			GameContext ctx{ mock.to_game_context() };

			LastStand()
			{
				mock.map.init_tiles();
				for (int col = 1; col < 19; ++col)
				{
					mock.map.set_tile(
						Vector2D{ col, CORRIDOR_ROW },
						TileType::FLOOR);
				}
				mock.player = std::make_unique<Player>(HERO_TILE);
				hero().healthPool = std::make_unique<HealthPool>(1);
				hero().armorClass = std::make_unique<ArmorClass>(10);
				hero().experienceReward = std::make_unique<ExperienceReward>(0);
				hero().set_creature_class(CreatureClass::FIGHTER);
				hero().set_strength(10);
				hero().set_dexterity(10);
				hero().set_constitution(10);
				hero().set_wisdom(10);
				mock.map.compute_fov(ctx);
			}

			[[nodiscard]] Player& hero() { return *mock.player; }

			// A monster as the dungeon builds it, beside the hero.
			Creature& add(std::string_view key)
			{
				mock.creatures.push_back(
					MonsterCreator::create(BESIDE, key, ctx));
				return *mock.creatures.back();
			}

			// A lich with this spell ready.
			Creature& add_caster_of(std::string_view spell)
			{
				Creature& lich = add("lich");
				lich.position = A_SPELLS_THROW_AWAY;
				lich.spellcasting.training =
					SpellcasterTraining{ CasterClass::WIZARD, 18 };
				lich.spellcasting.memorizedSpells = { std::string{ spell } };
				return lich;
			}

			void script(std::initializer_list<int> rolls)
			{
				for (const int roll : rolls)
				{
					mock.dice.set_next_roll(roll);
				}
			}

			// One round of the clock, and what it does to the hero.
			void pass_a_round()
			{
				ctx.gameState->advance_clock(TIME_UNITS_PER_ROUND);
				ctx.gameLoopCoordinator->apply_round_upkeep(ctx);
			}

			void expect_death_by(std::string_view wanted)
			{
				ASSERT_TRUE(hero().is_dead()) << "the hero still lives";
				const std::optional<DamageSource>& cause =
					hero().get_cause_of_death();
				ASSERT_TRUE(cause.has_value()) << "nothing is said to blame";
				EXPECT_EQ(Wording::cause_of_death(*cause), wanted);
			}
		};

		void ignore_completion([[maybe_unused]] GameContext& ctx) {}

		// A wizard's spell of that name and effect, as the spell editor adds
		// one, by its key.
		[[nodiscard]] std::string add_spell(
			LastStand& scene,
			std::string_view name,
			SpellEffectType effect)
		{
			return scene.mock.spellRegistry.add_custom(
				SpellDefinition{
					.name = std::string{ name },
					.level = 3,
					.spellClass = SpellClass::WIZARD,
					.effect_type = effect,
				});
		}

		// A lich casts that spell at the hero.
		void cast_at_the_hero(LastStand& scene, std::string_view spell)
		{
			SpellSystem::cast_spell_at(
				spell,
				scene.add_caster_of(spell),
				SpellSource::MEMORIZED,
				scene.hero(),
				&ignore_completion,
				scene.ctx);
		}
	} // namespace

	TEST(CauseOfDeathTest, ALivingHeroHasNone)
	{
		LastStand scene{};

		EXPECT_FALSE(scene.hero().get_cause_of_death().has_value());
	}

	TEST(CauseOfDeathTest, AMonstersBlow)
	{
		LastStand scene{};
		Creature& goblin = scene.add("goblin");
		scene.script({ 20 });

		MonsterStrike::strike(goblin, scene.hero(), scene.ctx);

		scene.expect_death_by("Killed by a goblin");
	}

	TEST(CauseOfDeathTest, ABlowOfOneWithANameOfItsOwn)
	{
		LastStand scene{};
		Creature& warden = scene.add("goblin");
		warden.give_own_name("Valdus the Cruel");
		scene.script({ 20 });

		MonsterStrike::strike(warden, scene.hero(), scene.ctx);

		scene.expect_death_by("Killed by Valdus the Cruel");
	}

	// The save that fails is a 1, and the venom kills at once.
	TEST(CauseOfDeathTest, ADeadlyVenom)
	{
		LastStand scene{};
		scene.hero().healthPool = std::make_unique<HealthPool>(100);
		Creature& weaver = scene.add("spider_weaver");
		scene.script({ 20, 1, 1 });

		MonsterStrike::strike(weaver, scene.hero(), scene.ctx);

		scene.expect_death_by("Killed by a web weaver's venom");
	}

	// The spider is gone by the time its venom kills, and the hero was saved
	// and loaded in between.
	TEST(CauseOfDeathTest, AVenomThatOutlivedItsSpiderAndASave)
	{
		LastStand scene{};
		scene.hero().healthPool =
			std::make_unique<HealthPool>(A_FEW_HIT_POINTS);
		Creature& spider = scene.add("spider_giant");
		scene.script({ 20, 1, 1 });
		MonsterStrike::strike(spider, scene.hero(), scene.ctx);
		ASSERT_EQ(scene.hero().get_pending_poisons().size(), 1u)
			<< "the bite left no venom";
		scene.mock.creatures.clear();
		nlohmann::json saved{};
		scene.hero().save(saved);
		scene.mock.player = std::make_unique<Player>(HERO_TILE);
		scene.hero().load(saved);

		const int onset =
			scene.hero().get_pending_poisons().front().roundsUntilOnset;
		for (int round = 0; round < onset; ++round)
		{
			scene.pass_a_round();
		}

		scene.expect_death_by("Killed by a giant spider's venom");
	}

	TEST(CauseOfDeathTest, ATrap)
	{
		struct SprungTrap
		{
			TrapType type{};
			std::string_view told{};
		};

		const std::vector<SprungTrap> sprungTraps{
			{ TrapType::PIT, "Killed by a pit trap" },
			{ TrapType::DART, "Killed by a dart trap" },
			{ TrapType::ARROW, "Killed by an arrow trap" },
		};
		for (const SprungTrap& sprung : sprungTraps)
		{
			LastStand scene{};
			Trap trap{ HERO_TILE, sprung.type, scene.mock.tile_config };

			trap.on_creature_enter(scene.hero(), scene.ctx);

			scene.expect_death_by(sprung.told);
		}
	}

	TEST(CauseOfDeathTest, AMonstersSpell)
	{
		LastStand struckByMissiles{};
		cast_at_the_hero(struckByMissiles, "magic_missile");
		struckByMissiles.expect_death_by("Killed by a lich's Magic Missile");

		LastStand burned{};
		cast_at_the_hero(burned, "fireball");
		burned.expect_death_by("Killed by a lich's Fireball");
	}

	// Spells made in the editor, on the two effects that kill.
	TEST(CauseOfDeathTest, ASpellGoesByTheNameInItsRecord)
	{
		LastStand struckByMissiles{};
		cast_at_the_hero(
			struckByMissiles,
			add_spell(
				struckByMissiles,
				"Force Darts",
				SpellEffectType::MAGIC_MISSILE));
		struckByMissiles.expect_death_by("Killed by a lich's Force Darts");

		LastStand burned{};
		cast_at_the_hero(
			burned,
			add_spell(burned, "Hellfire", SpellEffectType::FIREBALL));
		burned.expect_death_by("Killed by a lich's Hellfire");
	}

	// A starving hero loses a hit point when the d20 shows 1, a dying one
	// every round.
	TEST(CauseOfDeathTest, Hunger)
	{
		LastStand starving{};
		starving.mock.hungerSystem.increase_hunger(starving.ctx, 900);
		ASSERT_EQ(
			starving.mock.hungerSystem.get_hunger_state(),
			HungerState::STARVING);
		starving.script({ 2, 1 });
		starving.mock.hungerSystem.apply_hunger_effects(starving.ctx);
		starving.expect_death_by("Starved to death");

		LastStand dying{};
		dying.mock.hungerSystem.increase_hunger(
			dying.ctx,
			dying.mock.hungerSystem.get_hunger_max());
		dying.mock.hungerSystem.apply_hunger_effects(dying.ctx);
		dying.expect_death_by("Starved to death");
	}

	// The first round in water is the gulp of air; long after it, a 20 fails
	// the check.
	TEST(CauseOfDeathTest, Drowning)
	{
		LastStand scene{};
		scene.mock.map.set_tile(HERO_TILE, TileType::WATER);
		scene.hero().tick_breath(0, scene.ctx);
		scene.script({ 20 });

		scene.hero().tick_breath(LONG_AFTER, scene.ctx);

		scene.expect_death_by("Drowned");
	}

	TEST(CauseOfDeathTest, OldAge)
	{
		LastStand scene{};
		scene.hero().lifespan =
			Lifespan{ PlayerRaceState::HUMAN, 92, 93, 0, 0 };

		scene.hero().pass_a_year(scene.ctx);

		scene.expect_death_by("Died of old age");
	}

	// The hit points a high Constitution gave go with it, and they were the
	// last.
	TEST(CauseOfDeathTest, ALostConstitution)
	{
		LastStand scene{};
		scene.hero().set_constitution(17);
		scene.hero().update_constitution_bonus(scene.ctx);
		scene.hero().set_hp(1);
		scene.hero().set_constitution(10);

		scene.hero().update_constitution_bonus(scene.ctx);

		scene.expect_death_by("Drained of life");
	}

	// The venom kills and hunger reaches the body in the same round.
	TEST(CauseOfDeathTest, TheFirstOfTwoInARoundStands)
	{
		LastStand scene{};
		scene.mock.hungerSystem.increase_hunger(
			scene.ctx,
			scene.mock.hungerSystem.get_hunger_max());
		scene.hero().take_poison(
			PendingPoison{
				.roundsUntilOnset = 1,
				.damage = 5,
				.biter = "a giant spider",
			});

		scene.pass_a_round();

		scene.expect_death_by("Killed by a giant spider's venom");
	}

	namespace
	{
		// The hero reads a scroll of fireball or casts a spell that bursts, and
		// confirms the cursor where it opens: on themselves.
		class AimedAtOneself
		{
		public:
			HiddenRenderer hidden{};
			LastStand scene{};

			AimedAtOneself()
			{
				// The aiming cursor's menu draws the map under it.
				load_sheet(hidden.renderer, TileSheet::SHEET_DUNGEON);
				load_sheet(hidden.renderer, TileSheet::SHEET_DECOR0);
				scene.ctx.renderer = &hidden.renderer;
			}

			void confirm_and_expect_death_by(std::string_view wanted)
			{
				exit_unless(
					scene.mock.menus.size() == 1,
					"no targeting cursor opened");
				scene.ctx.inputSystem->queue_key(GameKey::ENTER, 0);
				hidden.renderer.begin_frame();
				scene.ctx.menuManager->handle_menus(
					*scene.ctx.menus,
					scene.ctx);
				hidden.renderer.end_frame();
				scene.expect_death_by(wanted);
			}
		};

		// The scroll is unidentified, and the death tells what it was.
		[[noreturn]] void a_scroll_read_at_oneself()
		{
			AimedAtOneself aimed{};
			Player& hero = aimed.scene.hero();
			auto scroll = ItemCreator::create(
				"scroll_fireball",
				hero.position,
				aimed.scene.ctx);
			Item& read = *scroll;
			exit_unless(
				InventoryOperations::add_item(
					hero.inventoryData,
					std::move(scroll))
					.has_value(),
				"the scroll did not fit the pack");
			exit_unless(
				!read.is_type_identified(),
				"the scroll was identified before it was read");
			use_item(*read.behavior, read, hero, aimed.scene.ctx);

			aimed.confirm_and_expect_death_by(
				"Killed by your own scroll of fireball");
			finish_the_child();
		}

		[[noreturn]] void a_spell_cast_at_oneself()
		{
			AimedAtOneself aimed{};
			Player& hero = aimed.scene.hero();
			hero.spellcasting.training =
				SpellcasterTraining{ CasterClass::WIZARD, 5 };
			const std::string key =
				add_spell(aimed.scene, "Hellfire", SpellEffectType::FIREBALL);
			hero.spellcasting.memorizedSpells = { key };
			SpellSystem::cast_spell_by_key(
				key,
				hero,
				SpellSource::MEMORIZED,
				&ignore_completion,
				aimed.scene.ctx);

			aimed.confirm_and_expect_death_by("Killed by your own Hellfire");
			finish_the_child();
		}

		// As long as a name of its own and a spell make the line.
		constexpr std::string_view LONGEST_EPITAPH{
			"Killed by Korrigan the Unyielding's Magic Missile on level 1"
		};

		// The screen's first row holds the cause and the level, whole: its
		// picture is the same as that of a bare panel with those words.
		[[noreturn]] void the_first_line_of_the_death_screen()
		{
			HiddenRenderer hidden{};
			load_menu_art(hidden.renderer);
			LastStand scene{};
			scene.ctx.renderer = &hidden.renderer;
			scene.hero().set_creature_level(3);
			scene.hero().set_hp(0);
			scene.hero().die(
				DealtByMonster{ "Korrigan the Unyielding", "Magic Missile" },
				scene.ctx);
			DeathMenu screen{ scene.ctx };

			const auto draw_the_screen = [&]()
			{
				screen.menu(scene.ctx);
			};
			const std::vector<Color> picture = picture_of(draw_the_screen);
			const PaintedBox panel = painted_box(picture);
			const int textX = panel.left + UI_PANEL_SIDE_BORDER;
			const int textY = panel.top + UI_PANEL_ROW_BORDER;
			const auto draw_the_wanted_line = [&]()
			{
				hidden.renderer.draw_frame(
					Vector2D{ panel.left, panel.top },
					panel.right - panel.left + 1,
					panel.bottom - panel.top + 1,
					*scene.ctx.tileConfig);
				hidden.renderer.draw_text(
					Vector2D{ textX, textY },
					LONGEST_EPITAPH,
					ColorPairId::RED_BLACK);
			};
			const std::vector<Color> wanted = picture_of(draw_the_wanted_line);

			int different{ 0 };
			for (int row = textY; row < textY + UI_FONT_SIZE; ++row)
			{
				for (int col = panel.left; col <= panel.right; ++col)
				{
					if (!is_same_colour(
							pixel_at(picture, col, row),
							pixel_at(wanted, col, row)))
					{
						++different;
					}
				}
			}
			EXPECT_EQ(different, 0)
				<< "the first line does not read \"" << LONGEST_EPITAPH << '"';
			finish_the_child();
		}

		void expect_child_passes(void (*body)())
		{
			const int childExitCode = exit_code_in_child(body);
			if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
			{
				GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
			}
			EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED)
				<< "the child's check that failed is in its output above";
		}
	} // namespace

	TEST(CauseOfDeathScreenTest, AScrollReadAtOneself)
	{
		expect_child_passes(&a_scroll_read_at_oneself);
	}

	TEST(CauseOfDeathScreenTest, ASpellCastAtOneself)
	{
		expect_child_passes(&a_spell_cast_at_oneself);
	}

	TEST(CauseOfDeathScreenTest, TheFirstLineSaysWhatKilledAndWhere)
	{
		expect_child_passes(&the_first_line_of_the_death_screen);
	}

	// end of file: CauseOfDeathTest.cpp

} // namespace CppRL
