// file: CreatureNamingTest.cpp
// How each message names a creature. A goblin is "The goblin" where the
// sentence opens and "the goblin" inside it; a creature with a name of its own
// and the hero are named without an article.
//
// Every message is played twice: once about a goblin, and once about the same
// goblin after it was named Valdus the Cruel, as the treasure room names its
// warden.
//
// Run it from the folder CTest uses:
//
//     cmake --build build --config Debug --target test_exe
//     cd build/bin/Debug
//     ./test_exe.exe --gtest_filter=CreatureNamingTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/Actor.h"
#include "src/AiSpider.h"
#include "src/AiWebSpinner.h"
#include "src/ArmorClass.h"
#include "src/AttackKind.h"
#include "src/Attacker.h"
#include "src/Attitude.h"
#include "src/BuffType.h"
#include "src/Creature.h"
#include "src/CreatureClass.h"
#include "src/DamageInfo.h"
#include "src/DamageSource.h"
#include "src/EquipmentSlot.h"
#include "src/ExperienceReward.h"
#include "src/GameContext.h"
#include "src/HealthPool.h"
#include "src/InputSystem.h"
#include "src/InventoryOperations.h"
#include "src/Item.h"
#include "src/ItemCreator.h"
#include "src/ListMenu.h"
#include "src/LogMessage.h"
#include "src/Map.h"
#include "src/MenuEntry.h"
#include "src/MonsterRegistry.h"
#include "src/MonsterSpellcasting.h"
#include "src/MonsterStrike.h"
#include "src/PickPocket.h"
#include "src/Pickable.h"
#include "src/Player.h"
#include "src/PlayerAttacker.h"
#include "src/PlayerRaceState.h"
#include "src/RandomDice.h"
#include "src/SpellRegistry.h"
#include "src/SpellSystem.h"
#include "src/Spellcasting.h"
#include "src/ThiefSkills.h"
#include "src/TileType.h"
#include "src/Trap.h"
#include "src/TurnSchedule.h"
#include "src/Vector2D.h"
#include "src/Web.h"
#include "tests/mocks/BuildFromNewRecord.h"
#include "tests/mocks/HiddenRenderer.h"
#include "tests/mocks/InputFrame.h"
#include "tests/mocks/MockGameContext.h"

namespace CppRL
{

	namespace
	{
		constexpr int CORRIDOR_ROW{ 5 };
		constexpr Vector2D HERO_TILE{ 4, CORRIDOR_ROW };
		constexpr Vector2D BESIDE{ 5, CORRIDOR_ROW };
		constexpr Vector2D BEYOND{ 6, CORRIDOR_ROW };
		// In view, and near enough that a web is a big one.
		constexpr Vector2D THREE_AWAY{ 7, CORRIDOR_ROW };
		constexpr Vector2D OUT_OF_SIGHT{ 17, CORRIDOR_ROW };

		// Outlives anything a scene does to its owner.
		constexpr int MANY_HIT_POINTS{ 100 };

		// The hero in a lit corridor and whoever a test puts there.
		class Scene
		{
		private:
			// An attack from THAC0 20 at armour class 10 needs a 10, and no
			// score of 10 adds to it or to the damage.
			static void make_sturdy(Creature& creature)
			{
				creature.healthPool =
					std::make_unique<HealthPool>(MANY_HIT_POINTS);
				creature.armorClass = std::make_unique<ArmorClass>(10);
				creature.set_thaco(20);
				creature.set_strength(10);
				creature.set_dexterity(10);
				creature.set_constitution(10);
				creature.set_wisdom(10);
			}

		public:
			MockGameContext mock{};
			GameContext ctx{ mock.to_game_context() };

			Scene()
			{
				mock.map.init_tiles();
				for (int col = 1; col < 19; ++col)
				{
					mock.map.set_tile(
						Vector2D{ col, CORRIDOR_ROW },
						TileType::FLOOR);
				}
				mock.player = std::make_unique<Player>(HERO_TILE);
				make_sturdy(hero());
				hero().set_creature_class(CreatureClass::FIGHTER);
				hero().attacker = std::make_unique<PlayerAttacker>(hero());
				hero().experienceReward = std::make_unique<ExperienceReward>(0);
				mock.map.compute_fov(ctx);
			}

			[[nodiscard]] Player& hero() { return *mock.player; }

			// A monster with nothing but its own 1d4 bite.
			Creature& add(std::string_view key, Vector2D tile)
			{
				MonsterParams params = mock.monsterRegistry.get_params(key);
				params.equipment.clear();
				params.damage = DamageInfo{ "1d4", DamageType::PHYSICAL };
				mock.creatures.push_back(build_from_new_record(params, ctx));
				Creature& added = *mock.creatures.back();
				added.position = tile;
				added.set_natural_attack("bite");
				added.set_dr(0);
				make_sturdy(added);
				return added;
			}

			void script(std::initializer_list<int> rolls)
			{
				for (const int roll : rolls)
				{
					mock.dice.set_next_roll(roll);
				}
			}

			void ward(Creature& warded)
			{
				mock.buffs.add_buff(
					warded,
					BuffType::SANCTUARY,
					0,
					10,
					BuffApplication::ADD,
					ctx.gameState->get_time());
			}

			// Every line of the log, its coloured parts joined.
			[[nodiscard]] std::vector<std::string> lines() const
			{
				std::vector<std::string> told{};
				for (
					size_t index = 0;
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
					// A death and a drowning end their line with a line break.
					if (line.ends_with('\n'))
					{
						line.pop_back();
					}
					told.push_back(std::move(line));
				}
				return told;
			}

			void expect_line(std::string_view wanted) const
			{
				const std::vector<std::string> told = lines();
				std::string log{};
				for (const std::string& line : told)
				{
					log += "\n  " + line;
				}
				EXPECT_TRUE(std::ranges::contains(told, wanted))
					<< "no line reads \"" << wanted << "\" in:" << log;
			}
		};

		using Act = std::function<void(Scene&, Creature&)>;
		using Lines = std::initializer_list<std::string_view>;

		// Plays the act with a goblin beside the hero, then again with one that
		// has a name of its own, and expects these lines in the two logs.
		void expect_told(const Act& act, Lines ofGoblin, Lines ofValdus)
		{
			Scene withGoblin{};
			act(withGoblin, withGoblin.add("goblin", BESIDE));
			for (const std::string_view line : ofGoblin)
			{
				withGoblin.expect_line(line);
			}

			Scene withValdus{};
			Creature& valdus = withValdus.add("goblin", BESIDE);
			valdus.give_own_name("Valdus the Cruel");
			act(withValdus, valdus);
			for (const std::string_view line : ofValdus)
			{
				withValdus.expect_line(line);
			}
		}

		void hurt(Creature& creature, GameContext& ctx)
		{
			creature.take_damage_and_check_death(
				1,
				ctx,
				DamageType::PHYSICAL,
				DealtByNobody::DROWNING);
		}

		// The hero raises the holy symbol at an undead of these hit dice.
		Act turning(int heroLevel, int hitDice, int roll)
		{
			return [heroLevel, hitDice, roll](Scene& scene, Creature& undead)
			{
				scene.hero().set_creature_class(CreatureClass::CLERIC);
				scene.hero().set_creature_level(heroLevel);
				undead.set_undead(true);
				undead.set_creature_level(hitDice);
				// The d20, then the 2d6 of how many are reached.
				scene.script({ roll, 3, 3 });
				play_frame(scene.ctx, GameKey::NONE, 'U');
			};
		}
	} // namespace

	TEST(CreatureNamingTest, ADeath)
	{
		const auto die = [](Scene& scene, Creature& creature)
		{
			creature.die(DealtByNobody::DROWNING, scene.ctx);
		};
		expect_told(
			die,
			{ "The goblin is dead." },
			{ "Valdus the Cruel is dead." });
	}

	// A d20 of 15 beats the 10 needed and the bite does 3; a 5 misses.
	TEST(CreatureNamingTest, ABlowGivenAndTaken)
	{
		const auto trade_blows = [](Scene& scene, Creature& creature)
		{
			Creature& orc = scene.add("orc", BEYOND);
			scene.script({ 15, 3, 5, 3, 15, 3, 5, 3 });
			creature.attacker->attack(orc, AttackKind::MELEE, scene.ctx);
			creature.attacker->attack(orc, AttackKind::MELEE, scene.ctx);
			orc.attacker->attack(creature, AttackKind::MELEE, scene.ctx);
			orc.attacker->attack(creature, AttackKind::MELEE, scene.ctx);
		};
		expect_told(
			trade_blows,
			{
				"The goblin (bite) rolls 15 vs 10. Hit! The orc takes 3 dmg (1d4).",
				"The goblin (bite) rolls 5 vs 10. Miss! The orc is unharmed.",
				"The orc (bite) rolls 15 vs 10. Hit! The goblin takes 3 dmg (1d4).",
				"The orc (bite) rolls 5 vs 10. Miss! The goblin is unharmed.",
			},
			{
				"Valdus the Cruel (bite) rolls 15 vs 10. Hit! The orc takes 3 dmg (1d4).",
				"Valdus the Cruel (bite) rolls 5 vs 10. Miss! The orc is unharmed.",
				"The orc (bite) rolls 15 vs 10. Hit! Valdus the Cruel takes 3 dmg (1d4).",
				"The orc (bite) rolls 5 vs 10. Miss! Valdus the Cruel is unharmed.",
			});
	}

	// The hero's name is their own wherever it stands.
	TEST(CreatureNamingTest, TheHeroIsNamedWithoutAnArticle)
	{
		Scene scene{};
		Creature& goblin = scene.add("goblin", BESIDE);
		scene.script({ 5, 3, 5, 1 });

		goblin.attacker->attack(scene.hero(), AttackKind::MELEE, scene.ctx);
		scene.hero().attacker->attack(goblin, AttackKind::MELEE, scene.ctx);

		scene.expect_line(
			"The goblin (bite) rolls 5 vs 10. Miss! Player is unharmed.");
		scene.expect_line(
			"Player (unarmed) rolls 5 vs 10. Miss! The goblin is unharmed.");
	}

	TEST(CreatureNamingTest, AnAttackOnTheDead)
	{
		const auto strike_the_dead = [](Scene& scene, Creature& creature)
		{
			Creature& orc = scene.add("orc", BEYOND);
			orc.set_hp(0);
			creature.attacker->attack(orc, AttackKind::MELEE, scene.ctx);
			orc.set_hp(MANY_HIT_POINTS);
			creature.set_hp(0);
			orc.attacker->attack(creature, AttackKind::MELEE, scene.ctx);
		};
		expect_told(
			strike_the_dead,
			{
				"The goblin attacks the orc in vain.",
				"The orc attacks the goblin in vain.",
			},
			{
				"Valdus the Cruel attacks the orc in vain.",
				"The orc attacks Valdus the Cruel in vain.",
			});
	}

	// Strength 10 is too little for a composite bow.
	TEST(CreatureNamingTest, ABowTooStrong)
	{
		const auto shoot = [](Scene& scene, Creature& creature)
		{
			creature.set_body_plan({ EquipmentSlot::MISSILE_WEAPON });
			creature.wear(
				ItemCreator::create(
					"composite_bow",
					creature.position,
					scene.ctx),
				EquipmentSlot::MISSILE_WEAPON);
			creature.attacker->attack(
				scene.hero(),
				AttackKind::RANGED,
				scene.ctx);
		};
		expect_told(
			shoot,
			{ "The goblin is not strong enough to draw the composite bow." },
			{ "Valdus the Cruel is not strong enough to draw the composite bow." });
	}

	// Each attacker rolls a 1 to save against the other's ward.
	TEST(CreatureNamingTest, AnAttackSanctuaryTurnsAway)
	{
		const auto fail_the_save = [](Scene& scene, Creature& creature)
		{
			Creature& orc = scene.add("orc", BEYOND);
			scene.ward(orc);
			scene.ward(creature);
			scene.script({ 1, 1 });
			creature.attacker->attack(orc, AttackKind::MELEE, scene.ctx);
			orc.attacker->attack(creature, AttackKind::MELEE, scene.ctx);
		};
		expect_told(
			fail_the_save,
			{
				"The goblin cannot bring itself to attack the orc.",
				"The orc cannot bring itself to attack the goblin.",
			},
			{
				"Valdus the Cruel cannot bring itself to attack the orc.",
				"The orc cannot bring itself to attack Valdus the Cruel.",
			});
	}

	TEST(CreatureNamingTest, AVenomTakingHold)
	{
		const auto feel_the_venom = [](Scene& scene, Creature& creature)
		{
			creature.take_poison(
				PendingPoison{
					.roundsUntilOnset = 1,
					.damage = 2,
					.effect = BuffType::HAIRY_SPIDER_VENOM,
					.effectValue = -1,
					.effectRounds = 3,
				});
			creature.tick_poison(TIME_UNITS_PER_ROUND, scene.ctx);
		};
		expect_told(
			feel_the_venom,
			{
				"The goblin is weakened by the venom!",
				"The goblin is racked by the venom!",
			},
			{
				"Valdus the Cruel is weakened by the venom!",
				"Valdus the Cruel is racked by the venom!",
			});
	}

	// A 20 to hit, 1 of damage, and a 20 for the hero's save.
	TEST(CreatureNamingTest, AVenomousBite)
	{
		const auto bite = [](Scene& scene, Creature& creature)
		{
			creature.set_monster_key("spider_small");
			scene.script({ 20, 1, 20 });
			MonsterStrike::strike(creature, scene.hero(), scene.ctx);
		};
		expect_told(
			bite,
			{ "The goblin injects a weak poison, and it does not take hold." },
			{ "Valdus the Cruel injects a weak poison, and it does not take hold." });
	}

	TEST(CreatureNamingTest, AWoundedSleeper)
	{
		const auto wound_in_sleep = [](Scene& scene, Creature& creature)
		{
			scene.mock.buffs.add_buff(
				creature,
				BuffType::SLEEP,
				0,
				10,
				BuffApplication::ADD,
				scene.ctx.gameState->get_time());
			hurt(creature, scene.ctx);
		};
		expect_told(
			wound_in_sleep,
			{ "The goblin starts to wake." },
			{ "Valdus the Cruel starts to wake." });
	}

	// Out of air since the start of the game; a 20 fails the check.
	TEST(CreatureNamingTest, ADrowning)
	{
		const auto run_out_of_air = [](Scene& scene, Creature& creature)
		{
			scene.mock.map.set_tile(creature.position, TileType::WATER);
			creature.remove_state(ActorState::CAN_SWIM);
			creature.set_air_until_time(0);
			scene.script({ 20 });
			creature.tick_breath(TIME_UNITS_PER_ROUND, scene.ctx);
		};
		expect_told(
			run_out_of_air,
			{ "The goblin cannot hold out any longer and drowns!" },
			{ "Valdus the Cruel cannot hold out any longer and drowns!" });
	}

	TEST(CreatureNamingTest, ASpellCast)
	{
		const auto cast_at_the_hero = [](Scene& scene, Creature& creature)
		{
			creature.spellcasting.training =
				SpellcasterTraining{ CasterClass::WIZARD, 1 };
			creature.spellcasting.memorizedSpells = { "magic_missile" };
			EXPECT_EQ(
				MonsterSpellcasting::try_cast_at(
					creature,
					scene.hero(),
					scene.ctx),
				MonsterCast::CAST);
		};
		expect_told(
			cast_at_the_hero,
			{ "The goblin casts Magic Missile!" },
			{ "Valdus the Cruel casts Magic Missile!" });
	}

	TEST(CreatureNamingTest, AnAmbush)
	{
		const auto spring = [](Scene& scene, Creature& creature)
		{
			auto ambusher = std::make_unique<AiSpider>();
			ambusher->load(
				nlohmann::json{
					{ "isAmbushing", true },
					{ "ambushEndTime", expiry_time(0, 10) },
				});
			creature.set_monster_key("spider_small");
			creature.ai = std::move(ambusher);
			creature.ai->update(creature, scene.ctx);
		};
		expect_told(
			spring,
			{ "The goblin ambushes you from hiding!" },
			{ "Valdus the Cruel ambushes you from hiding!" });
	}

	// A 1 always spins. Near the hero the web is a big one, and out of sight it
	// is a trap.
	TEST(CreatureNamingTest, AWebSpun)
	{
		const auto spin_at = [](Vector2D tile)
		{
			return [tile](Scene& scene, Creature& creature)
			{
				creature.position = tile;
				creature.ai = std::make_unique<AiWebSpinner>();
				scene.script({ 1, 0 });
				creature.ai->update(creature, scene.ctx);
			};
		};
		expect_told(
			spin_at(THREE_AWAY),
			{
				"The goblin creates a massive web network!",
				"The goblin spins a sticky web!",
			},
			{
				"Valdus the Cruel creates a massive web network!",
				"Valdus the Cruel spins a sticky web!",
			});
		expect_told(
			spin_at(OUT_OF_SIGHT),
			{ "The goblin spins a complex web structure!" },
			{ "Valdus the Cruel spins a complex web structure!" });
	}

	// The targeting cursor starts on the hero, so the creature stands there.
	TEST(CreatureNamingTest, ASilence)
	{
		const auto silence = [](Scene& scene, Creature& creature)
		{
			creature.position = scene.hero().position;
			const auto ignore_completion = [](GameContext&) {
			};
			SpellSystem::cast_spell_by_key(
				"silence",
				scene.hero(),
				SpellSource::MEMORIZED,
				ignore_completion,
				scene.ctx);
			ASSERT_FALSE(scene.mock.menus.empty());
			scene.ctx.inputSystem->queue_key(GameKey::ENTER, 0);
			scene.mock.menus.back()->menu(scene.ctx);
		};
		expect_told(
			silence,
			{ "Silence! The goblin is struck mute for 2 rounds." },
			{ "Silence! Valdus the Cruel is struck mute for 2 rounds." });
	}

	TEST(CreatureNamingTest, AConfusionScroll)
	{
		const auto read_at = [](Scene& scene, Creature& creature)
		{
			read_confusion_at(scene.hero(), creature.position, 3, scene.ctx);
		};
		expect_told(
			read_at,
			{ "The eyes of the goblin look vacant, and it starts to stumble around!" },
			{ "The eyes of Valdus the Cruel look vacant, and it starts to stumble around!" });
	}

	TEST(CreatureNamingTest, AConfusionScrollReadAtTheHero)
	{
		Scene scene{};

		read_confusion_at(scene.hero(), HERO_TILE, 3, scene.ctx);

		EXPECT_EQ(
			scene.lines(),
			std::vector<std::string>{
				"Your eyes glaze over, and you start to stumble around!" });
	}

	TEST(CreatureNamingTest, AScrollSanctuaryTurnsAway)
	{
		const auto read_at_the_warded = [](Scene& scene, Creature& creature)
		{
			scene.ward(creature);
			scene.script({ 1 });
			read_confusion_at(scene.hero(), creature.position, 3, scene.ctx);
		};
		expect_told(
			read_at_the_warded,
			{ "You cannot bring yourself to read the scroll at the goblin." },
			{ "You cannot bring yourself to read the scroll at Valdus the Cruel." });
	}

	TEST(CreatureNamingTest, ALightningScroll)
	{
		const auto read_lightning = [](Scene& scene, Creature& creature)
		{
			auto scroll =
				ItemCreator::create("scroll_lightning", HERO_TILE, scene.ctx);
			ASSERT_TRUE(scroll->behavior.has_value());
			use_item(*scroll->behavior, *scroll, scene.hero(), scene.ctx);
		};
		expect_told(
			read_lightning,
			{ "A lightning bolt strikes the goblin with a loud thunder!" },
			{ "A lightning bolt strikes Valdus the Cruel with a loud thunder!" });
	}

	// The dart does 3, and a 2 leaves the trap standing.
	TEST(CreatureNamingTest, ATrapSprung)
	{
		const auto step_on_darts = [](Scene& scene, Creature& creature)
		{
			Trap trap{
				creature.position,
				TrapType::DART,
				scene.mock.tile_config,
			};
			scene.script({ 3, 2 });
			trap.on_creature_enter(creature, scene.ctx);
		};
		expect_told(
			step_on_darts,
			{ "The goblin triggers the dart trap and takes 3 damage!" },
			{ "Valdus the Cruel triggers the dart trap and takes 3 damage!" });
	}

	// A 1 is caught; a 100 is through, and the 1 after it tears the web.
	TEST(CreatureNamingTest, AWebWalkedInto)
	{
		const auto walk_in_twice = [](Scene& scene, Creature& creature)
		{
			Web web{ BEYOND, 2, scene.mock.tile_config };
			scene.script({ 1, 1, 100, 1 });
			web.on_creature_enter(creature, scene.ctx);
			web.on_creature_enter(creature, scene.ctx);
		};
		expect_told(
			walk_in_twice,
			{
				"The goblin is caught in a sticky web!",
				"The goblin pushes through the web.",
				"The goblin tears the web apart.",
			},
			{
				"Valdus the Cruel is caught in a sticky web!",
				"Valdus the Cruel pushes through the web.",
				"Valdus the Cruel tears the web apart.",
			});
	}

	TEST(CreatureNamingTest, AWebThatHoldsNobodyWithARing)
	{
		const auto walk_in_with_a_ring = [](Scene& scene, Creature& creature)
		{
			creature.set_body_plan({ EquipmentSlot::LEFT_RING });
			creature.wear(
				ItemCreator::create(
					"ring_of_free_action",
					creature.position,
					scene.ctx),
				EquipmentSlot::LEFT_RING);
			Web web{ BEYOND, 2, scene.mock.tile_config };
			web.on_creature_enter(creature, scene.ctx);
		};
		expect_told(
			walk_in_with_a_ring,
			{ "The web cannot hold the goblin." },
			{ "The web cannot hold Valdus the Cruel." });
	}

	// A 100 takes nothing and is noticed; a 1 takes the dagger.
	TEST(CreatureNamingTest, APickedPocket)
	{
		const auto steal_twice = [](Scene& scene, Creature& creature)
		{
			Player& thief = scene.hero();
			thief.set_creature_class(CreatureClass::ROGUE);
			thief.lifespan->race = PlayerRaceState::HUMAN;
			thief.thiefSkillPoints.at(
				thief_skill_index(ThiefSkill::PICK_POCKETS)) = 30;
			ASSERT_TRUE(
				InventoryOperations::add_item(
					creature.inventoryData,
					ItemCreator::create("dagger", creature.position, scene.ctx))
					.has_value());
			scene.script({ 100, 1, 0 });
			EXPECT_EQ(
				attempt_pick_pocket(thief, creature, scene.ctx),
				PickPocketAttempt::TOOK_NOTHING);
			EXPECT_EQ(
				attempt_pick_pocket(thief, creature, scene.ctx),
				PickPocketAttempt::TOOK_ITEM);
		};
		expect_told(
			steal_twice,
			{
				"You lift the dagger from the goblin.",
				"The goblin catches you!",
			},
			{
				"You lift the dagger from Valdus the Cruel.",
				"Valdus the Cruel catches you!",
			});
	}

	// At level 7 one hit die is destroyed, five are driven off by a 12 and
	// eight are not.
	TEST(CreatureNamingTest, AnUndeadTurned)
	{
		expect_told(
			turning(7, 1, 10),
			{ "The goblin crumbles to dust!" },
			{ "Valdus the Cruel crumbles to dust!" });
		expect_told(
			turning(7, 5, 12),
			{ "The goblin recoils and flees!" },
			{ "Valdus the Cruel recoils and flees!" });
		expect_told(
			turning(7, 8, 12),
			{ "The goblin is unmoved." },
			{ "Valdus the Cruel is unmoved." });
	}

	namespace
	{
		// A peaceful creature that will not step aside is attacked after a
		// question, and the question is answered in a window.
		[[noreturn]] void attack_the_peaceful()
		{
			HiddenRenderer hidden{};
			load_menu_art(hidden.renderer);
			const auto bump_and_say_yes =
				[&hidden](Scene& scene, Creature& creature)
			{
				scene.ctx.renderer = &hidden.renderer;
				creature.set_attitude(Attitude::PEACEFUL);
				creature.set_displaceable(false);
				play_frame(scene.ctx, GameKey::RIGHT, 0);
				exit_unless(
					scene.mock.menus.size() == 1,
					"the bump asked no question");
				// The menu looks like one that asks in the right words.
				ListMenu wanted{
					creature.get_name() == "goblin" ?
						"Really attack the goblin?" :
						"Really attack Valdus the Cruel?",
					{ { "Yes, attack", 'y', {} }, { "No", 'n', {} } },
					{},
					{},
					scene.ctx,
				};
				const auto draw_asked = [&scene]()
				{
					scene.mock.menus.back()->menu(scene.ctx);
				};
				const auto draw_wanted = [&scene, &wanted]()
				{
					wanted.menu(scene.ctx);
				};
				EXPECT_TRUE(
					std::ranges::equal(
						picture_of(draw_asked),
						picture_of(draw_wanted),
						is_same_colour))
					<< "the question about " << creature.get_name();
				scene.ctx.inputSystem->queue_key(GameKey::NONE, 'y');
				scene.mock.menus.back()->menu(scene.ctx);
			};
			expect_told(
				bump_and_say_yes,
				{ "You attack the goblin!" },
				{ "You attack Valdus the Cruel!" });
			finish_the_child();
		}
	} // namespace

	TEST(CreatureNamingTest, AnAttackOnThePeaceful)
	{
		const int childExitCode = exit_code_in_child(&attack_the_peaceful);
		if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
		{
			GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
		}
		EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED);
	}

	// end of file: CreatureNamingTest.cpp

} // namespace CppRL
