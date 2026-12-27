#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "AbilityAllocation.h"
#include "Actor.h"
#include "Ai.h"
#include "Alignment.h"
#include "ArmorClass.h"
#include "Attacker.h"
#include "Attitude.h"
#include "BuffType.h"
#include "Colors.h"
#include "ConstitutionTracker.h"
#include "CorpseEdibility.h"
#include "CreatureClass.h"
#include "DamageInfo.h"
#include "DamageResolver.h"
#include "DamageSource.h"
#include "EquipmentSlot.h"
#include "ExperienceReward.h"
#include "GameContext.h"
#include "HealthPool.h"
#include "InventoryData.h"
#include "Item.h"
#include "Lifespan.h"
#include "MagicalItemEffects.h"
#include "Pickable.h"
#include "ShopKeeper.h"
#include "Spellcasting.h"
#include "TileRef.h"
#include "TurnSchedule.h"
#include "Vector2D.h"

namespace CppRL
{

	class DataManager;

	// One item sitting in one slot on a creature. The creature owns it while it
	// is worn; unequipping hands it back to the inventory.
	//
	// The entry owns the item, so item is never null once an entry exists. That
	// is asserted in the constructor rather than at each reader, because ten
	// readers across five files reach through it and they do not all get to
	// decide.
	struct EquippedItem
	{
		std::unique_ptr<Item> item;
		EquipmentSlot slot;

		EquippedItem(std::unique_ptr<Item> worn, EquipmentSlot wornIn);
	};

	// Finds the entry sitting in one slot. Used by every equipment query.
	constexpr auto matches_slot = [](EquipmentSlot slot)
	{
		return [slot](const EquippedItem& equipped)
		{
			return equipped.slot == slot;
		};
	};

	// Rounds a creature stays on its guard after it last saw the player, and
	// so how long hiding from it fails. Rounds, so a creature that acts twice
	// in one does not relax twice as fast.
	inline constexpr int AWARENESS_ROUNDS = 3;

	// Rounds from the wound that wakes a sleeper to the end of its sleep: the
	// round of the wound, then one entire round of waking.
	inline constexpr int ROUNDS_FROM_WOUND_TO_WAKING = 2;

	// Poison working in a creature: what it will cost, and how many rounds
	// until it does. The bite that injected it is over by then.
	struct PendingPoison
	{
		int roundsUntilOnset{ 0 };
		int damage{ 0 };
		// What the dose leaves behind when it lands, for a poison that
		// debilitates rather than wounds. NONE for the ones that only take hit
		// points.
		BuffType effect{ BuffType::NONE };
		int effectValue{ 0 };
		int effectRounds{ 0 };
	};

	// What a struggle against a web achieved this turn.
	enum class WebEscape
	{
		BROKE_FREE, // the creature tore loose on its own
		STRUGGLED_FREE, // the binding ran out and released it
		STILL_STUCK, // still held; the turn is spent
	};

	class Creature : public Actor
	{
	private:
		// how this creature feels about the player
		Attitude attitude{ Attitude::HOSTILE };
		// law/chaos axis; true neutral until data says otherwise
		Alignment::Ethics ethics{ Alignment::Ethics::NEUTRAL };
		// good/evil axis
		Alignment::Morality morality{ Alignment::Morality::NEUTRAL };
		// the clock reading this creature stops being on its guard at
		int awareUntilTime{ 0 };

		// The clock reading this creature runs out of air at, empty when it is
		// not holding its breath. Set on the round it is found in water and
		// cleared when it surfaces, so nothing has to notice the move itself.
		std::optional<int> airUntilTime{};
		// whether a priest may attempt to turn this creature
		bool undead{ false };
		bool displaceable{ true }; // whether the player may swap places with it
		// whether this creature came to the level after play began on it
		bool newcomer{ false };
		// whether the name is this creature's own, given by give_own_name
		bool ownName{ false };
		int webStuckTurns{ 0 }; // turns remaining before the web lets go
		int webStrength{ 0 }; // strength of the web holding this creature
		Vector2D webSquare{ 0, 0 }; // where the web that caught it stands

		//==Actor Attributes - Base values (buffs calculated dynamically)==
		int baseStrength{ 0 };
		// Exceptional Strength as percentile, 100 being 18/00; 0 for none.
		// Counts only while Strength is 18.
		int exceptionalStrength{ 0 };
		int baseDexterity{ 0 };
		int baseConstitution{ 0 };
		int baseIntelligence{ 0 };
		int baseWisdom{ 0 };
		int baseCharisma{ 0 };

		// Creature level and gold
		int creatureLevel{ 1 };
		int gold{ 0 };

		// Creature gender, and what its body attacks with when it holds no
		// weapon
		std::string gender{ "None" };
		std::string naturalAttack{};

		// The slots this creature has at all. Empty means it wears nothing -- a
		// wolf, a gelatinous cube -- which is the default until a body plan is
		// authored for it.
		std::vector<EquipmentSlot> bodyPlan{};

		// The key of the monster record this creature was built from, or
		// nothing for the player and any creature built without one.
		std::optional<std::string> monsterKey{};

		// Combat class and hit die (set by class selection or monster registry)
		CreatureClass creatureClass{ CreatureClass::MONSTER };
		int hitDie{ 8 };
		float attacksPerRound{ 1.0f };

		// The time one ordinary action takes this creature, in time units, so a
		// bigger number is slower. It prices every action, which is why it is
		// not a movement rate - something that only walks faster carries a
		// cheaper move instead.
		int actionDelay{ TIME_UNITS_PER_ROUND };

		// The point on the shared clock at which this creature acts next. A
		// creature is due when the clock reaches it, so the earliest is always
		// the one to go.
		int nextActionTime{ 0 };
		int morale{ 10 };
		int damageResistance{ 0 };
		int thaco{ 20 };
		int corpseWeight{ 50 };
		std::string corpseName{}; // what the body it leaves is called
		int corpseNutrition{ 0 }; // how much eating that body feeds
		// the line printed when it is eaten, or when eating it is refused
		std::string corpseTaste{};
		CorpseEdibility corpseEdibility{ CorpseEdibility::EDIBLE };

		// lazily resolved from TileConfig on first update()
		TileRef invisibleTile{};

		// The dose working in this creature, if any.
		std::vector<PendingPoison> pendingPoisons{};

		// The effective value of a stat: the greater of the base and any SET,
		// plus every ADD. Under a girdle of giant strength, Strength adds its
		// penalties and none of its bonuses.
		int calculate_effective_stat(
			int base_value,
			BuffType type) const noexcept;

		void release_from_web(GameContext& ctx);

		// The death the damage caused, and the player paid for it when the
		// player dealt it to a creature other than the player.
		//
		// Example, a goblin whose last hit point a blow took:
		//   die_dealt_by(DamageSource::PLAYER, ctx);
		//   // dies; the player is paid
		//   die_dealt_by(DamageSource::MONSTER, ctx); // dies; nobody is paid
		void die_dealt_by(DamageSource source, GameContext& ctx);

		// "You get N experience points.", then the experience and one kill to
		// the player. Requires a player in ctx.
		void award_kill_to_player(GameContext& ctx);

		// A wound wakes a magical sleeper, and waking takes one entire round:
		// it lies helpless for the rest of this round and all of the next. A
		// creature awake, or held, is left as it is. The player is told when it
		// happens in view.
		//
		// Example, a goblin asleep for 25 rounds, wounded at the start of the
		// game:
		//   wake_from_wound(ctx); // -> asleep until 240, two rounds on
		void wake_from_wound(GameContext& ctx);

		// One dose taking hold: its condition first, from roundEndTime, then
		// its damage, which may kill. The player is told of each.
		void feel_poison(
			const PendingPoison& dose,
			int roundEndTime,
			GameContext& ctx);

	protected:
		// Shared per-turn logic (buffs, armor, constitution) used by both
		// Creature::update() and Player::update().
		void update_creature_state(GameContext& ctx);

	public:
		// Unified buff system - modifier stack pattern (managed by BuffSystem)
		// Note: active_buffs vector is public for BuffSystem access
		std::vector<Buff> activeBuffs;

		// What this creature is currently wearing or wielding. Every entry sits
		// in a slot its body plan grants, and no slot holds two.
		std::vector<EquippedItem> equippedItems;

		// The race and age a character lives by. A player always has one and a
		// monster none, so no monster ages.
		std::optional<Lifespan> lifespan{};

		// What this creature casts from: its memorized spells, a monster's
		// stated training and its innate powers. Empty for a creature that
		// casts nothing.
		Spellcasting spellcasting{};

		Creature(Vector2D position, ActorData data) :
			Actor(position, data),
			constitutionTracker(std::make_unique<ConstitutionTracker>()),
			inventoryData(CreatureInventory(50))
		{
			add_state(ActorState::BLOCKS);
		};

		// Replaces this creature's slots wholesale. Authored per creature in
		// monsters.json rather than fixed in code, so a spider and a hobgoblin
		// do not have to agree about what a body is.
		void set_body_plan(std::vector<EquipmentSlot> slots) noexcept;

		// Whether this creature has the slot at all, which is a separate
		// question from whether anything is in it.
		[[nodiscard]] bool has_slot(EquipmentSlot slot) const noexcept;

		void load(const nlohmann::json& source) override;
		void save(nlohmann::json& output) const override;

		virtual void update(GameContext& ctx);

		// Getters for the effective values: the greater of the base and any
		// SET, plus every ADD.
		int get_strength() const noexcept
		{
			return calculate_effective_stat(baseStrength, BuffType::STRENGTH);
		}

		// Percentile of exceptional Strength, 1-100 with 100 as 18/00, or 0 for
		// none: the creature's own, or a worn item's that sets Strength to
		// 18/xx if that is higher. The Strength table reads it only when
		// get_strength() is 18.
		//
		// Example, a fighter of 18/50:
		//   fighter.get_exceptional_strength();   // -> 50
		//   ... wearing gauntlets of ogre power ...
		//   fighter.get_exceptional_strength();   // -> 100
		int get_exceptional_strength() const noexcept;
		// The worn gauntlets that set Strength, gauntlets of ogre power, when a
		// girdle of giant strength is worn too. Theirs is the one other bonus
		// the girdle takes, so it still counts on a blow. Null without both.
		//
		// Example, a fighter in a girdle of hill giant strength:
		//   fighter.get_gauntlets_beside_girdle(); // -> nullptr
		//   ... putting on gauntlets of ogre power ...
		//   fighter.get_gauntlets_beside_girdle();
		//   // -> the gauntlets, 18 and a percentile of 100
		const Gauntlets* get_gauntlets_beside_girdle() const noexcept;

		int get_dexterity() const noexcept
		{
			return calculate_effective_stat(baseDexterity, BuffType::DEXTERITY);
		}

		int get_constitution() const noexcept
		{
			return calculate_effective_stat(
				baseConstitution,
				BuffType::CONSTITUTION);
		}

		int get_intelligence() const noexcept
		{
			return calculate_effective_stat(
				baseIntelligence,
				BuffType::INTELLIGENCE);
		}

		int get_wisdom() const noexcept
		{
			return calculate_effective_stat(baseWisdom, BuffType::WISDOM);
		}

		int get_charisma() const noexcept
		{
			return calculate_effective_stat(baseCharisma, BuffType::CHARISMA);
		}

		int get_creature_level() const noexcept { return creatureLevel; }

		int get_gold() const noexcept { return gold; }

		const std::string& get_gender() const noexcept { return gender; }

		const std::string& get_natural_attack() const noexcept
		{
			return naturalAttack;
		}

		// Setter methods - modify base stats
		void set_strength(int value) noexcept { baseStrength = value; }

		void set_exceptional_strength(int percentile) noexcept
		{
			exceptionalStrength = percentile;
		}

		void set_dexterity(int value) noexcept { baseDexterity = value; }

		void set_constitution(int value) noexcept { baseConstitution = value; }

		void set_intelligence(int value) noexcept { baseIntelligence = value; }

		void set_wisdom(int value) noexcept { baseWisdom = value; }

		void set_charisma(int value) noexcept { baseCharisma = value; }

		void set_creature_level(int value) noexcept { creatureLevel = value; }

		void set_gold(int value) noexcept { gold = value; }

		void set_gender(const std::string& new_gender) noexcept
		{
			gender = new_gender;
		}

		void set_natural_attack(const std::string& attack) noexcept
		{
			naturalAttack = attack;
		}

		// Modifier methods for increment/decrement operations - modify base
		// stats
		void adjust_strength(int delta) noexcept { baseStrength += delta; }

		void adjust_dexterity(int delta) noexcept { baseDexterity += delta; }

		void adjust_constitution(int delta) noexcept
		{
			baseConstitution += delta;
		}

		void adjust_intelligence(int delta) noexcept
		{
			baseIntelligence += delta;
		}

		void adjust_wisdom(int delta) noexcept { baseWisdom += delta; }

		void adjust_charisma(int delta) noexcept { baseCharisma += delta; }

		// One of the six, chosen at run time rather than by name. For code that
		// works on whichever ability it was handed - a racial table, an
		// allocation screen - where six near-identical calls would say the same
		// thing six times.
		//
		// Example:
		//   halfling.adjust_ability(Ability::STRENGTH, -1);
		//   fighter.set_ability(Ability::WISDOM, 12);
		void set_ability(Ability ability, int value) noexcept;
		void adjust_ability(Ability ability, int delta) noexcept;

		void adjust_gold(int delta) noexcept { gold += delta; }

		void adjust_level(int delta) noexcept { creatureLevel += delta; }

		// Experience reward
		[[nodiscard]] int get_xp() const noexcept
		{
			return experienceReward->get_xp();
		}

		void set_xp(int value) noexcept { experienceReward->set_xp(value); }

		void add_xp(int amount) noexcept { experienceReward->add_xp(amount); }

		CreatureClass get_creature_class() const noexcept
		{
			return creatureClass;
		}

		int get_hit_die() const noexcept { return hitDie; }

		float get_attacks_per_round() const noexcept { return attacksPerRound; }

		void set_creature_class(CreatureClass newClass) noexcept
		{
			creatureClass = newClass;
		}

		void set_hit_die(int newHitDie) noexcept { hitDie = newHitDie; }

		void set_attacks_per_round(float apr) noexcept
		{
			attacksPerRound = apr;
		}

		// The time one ordinary action takes this creature, in time units; a
		// bigger number is slower. It prices every action, so it reaches
		// movement, attacks and the rest alike, and it is what one ordinary
		// action costs with no conversion. While a SPEED buff is present it is
		// half the base delay, however many there are: a second Haste adds
		// nothing.
		//
		// Example, a creature of the ordinary delay before and after a potion
		// of speed:
		//   creature.get_action_delay();   // -> 120
		//   creature.get_action_delay();   // -> 60, with SPEED in activeBuffs
		[[nodiscard]] int get_action_delay() const noexcept;

		// The delay with no haste applied: what is saved, and what a
		// spellcasting costs.
		[[nodiscard]] int get_unhasted_action_delay() const noexcept
		{
			return actionDelay;
		}

		void set_action_delay(int timeUnits) noexcept
		{
			actionDelay = timeUnits;
		}

		// Adds years of magical ageing, or takes them away when negative, and
		// says so when the body reaches a new age band. Asserts the creature
		// has a lifespan.
		//
		// Example, a human of 44:
		//   creature.add_magical_years(1, ctx);
		//   // magicalYears 0 -> 1, "You feel the years: middle age."
		void add_magical_years(int years, GameContext& ctx);

		// One year of game time: the natural age rises, a new age band is
		// announced, and a natural age reaching the maximum dies of old age.
		// Asserts a lifespan with a race.
		//
		// Example, a human of 92 who lives to 93:
		//   creature.pass_a_year(ctx);
		//   // yearsLived +1, "You die of old age.", then die(ctx)
		void pass_a_year(GameContext& ctx);

		// The point on the shared clock at which this creature acts next.
		[[nodiscard]] int get_next_action_time() const noexcept
		{
			return nextActionTime;
		}

		void set_next_action_time(int timeUnits) noexcept
		{
			nextActionTime = timeUnits;
		}

		// How many actions this creature is due before the clock reaches that
		// point. Zero when it has already overshot, which is a skipped turn and
		// needs nothing anywhere to say so.
		//
		// Example, an ordinary creature standing at the start of a round, and
		// one whose action delay is half as long beside it:
		//   ordinary.scheduled_actions_before(TIME_UNITS_PER_ROUND);   // -> 1
		//   quickling.scheduled_actions_before(TIME_UNITS_PER_ROUND);  // -> 2
		[[nodiscard]] int scheduled_actions_before(
			int clockLimit) const noexcept
		{
			return actions_before(
				nextActionTime,
				get_action_delay(),
				clockLimit);
		}

		int get_morale() const noexcept { return morale; }

		void set_morale(int value) noexcept { morale = value; }

		int get_dr() const noexcept { return damageResistance; }

		int get_thaco() const noexcept { return thaco; }

		void set_dr(int value) noexcept { damageResistance = value; }

		void set_thaco(int value) noexcept { thaco = value; }

		int get_corpse_weight() const noexcept { return corpseWeight; }

		void set_corpse_weight(int value) noexcept { corpseWeight = value; }

		// The body this creature leaves when it dies: its name, its nutrition
		// and its taste.
		[[nodiscard]] const std::string& get_corpse_name() const noexcept
		{
			return corpseName;
		}

		[[nodiscard]] int get_corpse_nutrition() const noexcept
		{
			return corpseNutrition;
		}

		[[nodiscard]] const std::string& get_corpse_taste() const noexcept
		{
			return corpseTaste;
		}

		[[nodiscard]] CorpseEdibility get_corpse_edibility() const noexcept
		{
			return corpseEdibility;
		}

		void set_corpse(
			std::string name,
			int nutrition,
			std::string taste,
			CorpseEdibility edibility)
		{
			corpseName = std::move(name);
			corpseNutrition = nutrition;
			corpseTaste = std::move(taste);
			corpseEdibility = edibility;
		}

		// Replaces the creature's mind with a confused one until the clock
		// reaches the end of the duration. The caller passes the clock because
		// the creature does not hold one.
		virtual void apply_confusion(int durationRounds, int currentTime);

		void drop(Item& item, GameContext& ctx);

		bool is_invisible() const noexcept
		{
			return has_state(ActorState::IS_INVISIBLE);
		}

		// Equipment query. Read by ArmorClass, Web and targeting, each of which
		// runs for any creature.
		[[nodiscard]] Item* get_equipped_item(
			EquipmentSlot slot) const noexcept;

		// Whether a magical ring with this effect is on either hand.
		//
		// Example, wearing a ring of free action on the left hand:
		//   creature.wears_ring_of(MagicalEffect::FREE_ACTION); // -> true
		//   creature.wears_ring_of(MagicalEffect::REGENERATION); // -> false
		[[nodiscard]] bool wears_ring_of(MagicalEffect effect) const noexcept;

		// Whether anything worn, in any slot, grants this effect.
		//
		// Example, wearing gauntlets of swimming and climbing:
		//   creature.wears_item_with(MagicalEffect::SWIMMING);   // -> true
		[[nodiscard]] bool wears_item_with(MagicalEffect effect) const noexcept;

		// Whether the creature may cross a tile guarded by this state - of its
		// own, or from something it wears. Asked where the tile is tested, so a
		// worn source is never copied onto the creature and never has to be
		// taken off again.
		//
		// Example, a creature with no state of its own, in gauntlets of
		// swimming:
		//   creature.has_bypass(ActorState::CAN_SWIM);   // -> true
		//   creature.has_state(ActorState::CAN_SWIM);    // -> false
		[[nodiscard]] bool has_bypass(ActorState state) const noexcept;

		// Whether this creature can attack at a distance: a ranged weapon is in
		// its missile slot. Asked of the slot when it matters rather than
		// mirrored into a flag, so there is nothing to keep in step and nothing
		// to go stale.
		//
		// Example, holding a long bow:
		//   creature.has_ranged_weapon();   // -> true
		//   creature.has_ranged_weapon();   // -> false once the slot is empty
		// Whether this item belongs in that slot: a shield in the left hand, a
		// ranged weapon in the missile slot, and so on, including what is
		// already worn - a two-handed weapon leaves no left hand free. One
		// rule, so the player equipping and the data arming a monster are held
		// to the same one.
		//
		// Example:
		//   creature.can_equip(bow, EquipmentSlot::MISSILE_WEAPON);
		//   // -> true
		//   creature.can_equip(dagger, EquipmentSlot::MISSILE_WEAPON);
		//   // -> false
		[[nodiscard]] bool can_equip(
			const Item& item,
			EquipmentSlot slot) const noexcept;

		[[nodiscard]] bool has_ranged_weapon() const noexcept;

		// How strongly the worn equipment resists the given type, in rings: the
		// greatest over every worn item of its own effect and its enhancement.
		// Like protections do not stack, so two rings of fire resistance are
		// one ring. Read from what is worn when asked; nothing is kept in step
		// with the slots.
		//
		// Example, wearing a ring of fire resistance:
		//   worn_resistance_strength(DamageType::FIRE);   // -> 1
		//   worn_resistance_strength(DamageType::COLD);   // -> 0
		[[nodiscard]] int worn_resistance_strength(
			DamageType damageType) const noexcept;

		// Puts an item into one of this creature's slots and takes ownership of
		// it. The slot must be one the body plan grants, and empty: boots on a
		// wolf, or two swords in one hand, are a data error, not a runtime
		// outcome.
		void wear(std::unique_ptr<Item> item, EquipmentSlot slot);

		// Puts an item on, and what it displaces into the pack: both hands for
		// a two-handed weapon. Answers false, with nothing taken off and the
		// item in the pack, when the item does not belong in the slot, is a bow
		// too strong to draw, or meets a cursed item.
		//
		// Example, wearing a cursed dagger and ordinary leather armor:
		//   orc.equip_item(std::move(sword), EquipmentSlot::RIGHT_HAND, ctx);
		//   // -> false, the dagger worn and the sword in the pack
		//   orc.equip_item(std::move(mail), EquipmentSlot::BODY, ctx);
		//   // -> true, the mail worn and the leather in the pack
		bool equip_item(
			std::unique_ptr<Item> item,
			EquipmentSlot slot,
			GameContext& ctx);

		// Takes off what the slot holds, into the pack, or onto the floor when
		// the pack cannot take it. Answers false for an empty slot and for a
		// cursed item, which stays on.
		//
		// Example, wearing a cursed dagger and ordinary leather armor:
		//   orc.unequip_item(EquipmentSlot::BODY, ctx);         // -> true
		//   orc.unequip_item(EquipmentSlot::RIGHT_HAND, ctx);   // -> false
		[[nodiscard]] bool unequip_item(EquipmentSlot slot, GameContext& ctx);
		bool is_slot_occupied(EquipmentSlot slot) const noexcept;
		bool is_item_equipped(uint64_t itemUniqueId) const noexcept;
		bool is_dual_wielding() const noexcept;
		bool toggle_armor(uint64_t itemUniqueId, GameContext& ctx);
		bool toggle_shield(uint64_t itemUniqueId, GameContext& ctx);
		bool toggle_weapon(
			uint64_t itemUniqueId,
			EquipmentSlot preferredSlot,
			GameContext& ctx);
		bool toggle_equipment(
			uint64_t itemUniqueId,
			EquipmentSlot slot,
			GameContext& ctx);

		// What this creature strikes with: the weapon in its main hand, or the
		// attack its body provides when no slot holds one. "unarmed" when it
		// has neither, which is a creature with hands and nothing in them.
		[[nodiscard]] std::string get_attack_name() const;

		// A creature's name is its record's; an item composes its own in
		// Item::get_name.
		[[nodiscard]] std::string_view get_name() const
		{
			return actorData.name;
		}

		// Gives this creature a name of its own in place of its kind's, so a
		// message names it without an article. An empty name is refused by an
		// assertion.
		//
		// Example:
		//   warden.give_own_name("Valdus the Cruel");
		//   warden.get_name();   // -> "Valdus the Cruel"
		void give_own_name(std::string name);

		// Whether the name is this creature's own: the player's always is, and
		// any other creature's once give_own_name was called.
		//
		// Example:
		//   player.has_own_name();   // -> true
		//   goblin.has_own_name();   // -> false
		[[nodiscard]] bool has_own_name() const noexcept;

		// Type query - allows polymorphic identification without RTTI or
		// cross-module deps
		virtual bool is_player() const noexcept { return false; }

		// Binds this creature for duration turns into the web that stands on
		// the square. Pure state: the web decides what, if anything, the
		// player is told.
		void apply_web_effect(int duration, int strength, Vector2D square);

		// Whether this creature is undead, which is what turning acts on.
		[[nodiscard]] bool is_undead() const noexcept { return undead; }

		void set_undead(bool value) noexcept { undead = value; }

		// Hit dice, the row a turning attempt reads. Derived from the
		// creature's level, which is what the hit dice roll was based on.
		//
		// Example:
		//   skeleton.get_hit_dice(); // -> 1
		[[nodiscard]] int get_hit_dice() const noexcept
		{
			return creatureLevel;
		}

		// The reading this creature runs out of air at, if it is holding its
		// breath.
		[[nodiscard]] std::optional<int> get_air_until_time() const noexcept
		{
			return airUntilTime;
		}

		void set_air_until_time(std::optional<int> reading) noexcept
		{
			airUntilTime = reading;
		}

		// Whether this creature has to breathe at all while in water. A
		// creature that lives there does not, and nor does one wearing a helm
		// of underwater action, which keeps a globe of air about its head.
		[[nodiscard]] bool needs_air_underwater() const noexcept;

		// Whether this creature crosses ground by flying over it. A flier above
		// water is not in the water, so it holds no breath there.
		//
		// Example:
		//   bat.is_flying();      // -> true
		//   goblin.is_flying();   // -> false
		[[nodiscard]] bool is_flying() const noexcept
		{
			return has_state(ActorState::CAN_FLY);
		}

		// One round of holding a breath. A creature found in water takes a gulp
		// of air that lasts breath_rounds of its Constitution; past that it
		// rolls a Constitution check each round, worsening by two each time,
		// and drowns on a failure. Surfacing clears it, so nothing has to watch
		// the move - standing somewhere dry on any round is enough.
		// roundEndTime is the clock reading at which this round ends, so each
		// round of a long action is held against its own time rather than the
		// action's.
		void tick_breath(int roundEndTime, GameContext& ctx);

		// Whether this creature is on its guard against the player at
		// `currentTime`. Where it looks for them is its Ai's to remember.
		[[nodiscard]] bool is_aware(int currentTime) const noexcept
		{
			return currentTime < awareUntilTime;
		}

		// Puts the creature on its guard when the player is in sight, until
		// AWARENESS_ROUNDS ahead of the clock. Losing sight does nothing at
		// all: the guard ends when the clock reaches it. An invisible player
		// is never seen.
		//
		// Example, with the clock at the start of the game:
		//   creature.update_awareness(ctx);
		//   // player in view -> is_aware(0) == true
		//   creature.is_aware(360);           // -> false, three rounds later
		void update_awareness(const GameContext& ctx);

		[[nodiscard]] Alignment::Ethics get_ethics() const noexcept
		{
			return ethics;
		}

		void set_ethics(Alignment::Ethics value) noexcept { ethics = value; }

		[[nodiscard]] Alignment::Morality get_morality() const noexcept
		{
			return morality;
		}

		void set_morality(Alignment::Morality value) noexcept
		{
			morality = value;
		}

		// True when this creature is evil, which is what alignment-keyed
		// effects such as Protection from Evil test.
		//
		// Example:
		//   goblin.set_morality(Alignment::Morality::EVIL);
		//   goblin.is_evil(); // -> true
		[[nodiscard]] bool is_evil() const noexcept
		{
			return morality == Alignment::Morality::EVIL;
		}

		[[nodiscard]] Attitude get_attitude() const noexcept
		{
			return attitude;
		}

		void set_attitude(Attitude value) noexcept { attitude = value; }

		// Whether the player swaps places with this creature instead of being
		// blocked. Unique NPCs that must not be pushed around set this false.
		[[nodiscard]] bool is_displaceable() const noexcept
		{
			return displaceable;
		}

		void set_displaceable(bool value) noexcept { displaceable = value; }

		// Whether this creature came to the level after play began on it, which
		// is what the limit on newcomers counts.
		[[nodiscard]] bool is_newcomer() const noexcept { return newcomer; }

		void set_newcomer(bool value) noexcept { newcomer = value; }

		// The key of the monster record this creature was built from. Its name
		// is no substitute: a mimic goes by its disguise and a warden by a name
		// of its own.
		//
		// Example, a warden the vault named Malgrath the Cruel:
		//   warden.get_monster_key();   // -> "dungeon_warden"
		//   player.get_monster_key();   // -> nullopt
		[[nodiscard]] const std::optional<std::string>& get_monster_key()
			const noexcept
		{
			return monsterKey;
		}

		// Called once, by MonsterCreator, when it builds from a record.
		void set_monster_key(std::string key) { monsterKey = std::move(key); }

		// Whether this creature lies asleep or held, so that it cannot act and
		// no attack on it misses.
		//
		// Example, a goblin under Hold Person:
		//   goblin.is_helpless(); // -> true
		[[nodiscard]] bool is_helpless() const noexcept
		{
			return has_state(ActorState::IS_SLEEPING) ||
				has_state(ActorState::IS_HELD);
		}

		// Whether this creature may take an action at all. The dead, the
		// sleeping and the held may not. A creature stuck in a spider's web
		// may: its action is the struggle.
		//
		// Example, a goblin under the Sleep spell:
		//   goblin.can_act(); // -> false, and true again when it wakes
		[[nodiscard]] bool can_act() const noexcept
		{
			return !is_dead() && !is_helpless();
		}

		[[nodiscard]] bool is_webbed() const noexcept
		{
			return webStuckTurns > 0;
		}

		// Rolls once against the web's strength and ages the binding by a turn.
		// Either escape frees the creature and destroys the web, if it still
		// stands.
		WebEscape try_break_web(GameContext& ctx);

		// Armor Class accessors
		[[nodiscard]] int get_armor_class() const noexcept
		{
			return armorClass->get_armor_class();
		}

		[[nodiscard]] int get_base_armor_class() const noexcept
		{
			return armorClass->get_base_armor_class();
		}

		void set_armor_class(int value) noexcept
		{
			armorClass->set_armor_class(value);
		}

		void set_base_armor_class(int value) noexcept
		{
			armorClass->set_base_armor_class(value);
		}

		void update_armor_class(GameContext& ctx);

		// Health Pool accessors Gives the creature the hit points rolled from
		// its hit dice. The dice already stand for the constitution, so the
		// score is recorded as accounted for and no adjustment is ever applied
		// on top. Call it after the scores are set. A character takes its
		// adjustment once instead, so it builds its pool directly. Refuses a
		// roll at or below zero.
		void set_hit_dice(int hitPoints);

		[[nodiscard]] bool is_dead() const noexcept
		{
			return healthPool->is_dead();
		}

		[[nodiscard]] int get_hp() const noexcept
		{
			return healthPool->get_hp();
		}

		[[nodiscard]] int get_max_hp() const noexcept
		{
			return healthPool->get_max_hp();
		}

		[[nodiscard]] int get_hp_base() const noexcept
		{
			return healthPool->get_hp_base();
		}

		[[nodiscard]] int get_temp_hp() const noexcept
		{
			return healthPool->get_temp_hp();
		}

		[[nodiscard]] int get_effective_hp() const noexcept
		{
			return healthPool->get_effective_hp();
		}

		// The fire and acid part of the damage taken, which Constitution
		// regeneration cannot heal.
		[[nodiscard]] int get_unregenerable_damage() const noexcept
		{
			return healthPool->get_unregenerable_damage();
		}

		void set_hp(int value) noexcept { healthPool->set_hp(value); }

		void set_max_hp(int value) noexcept { healthPool->set_max_hp(value); }

		void set_hp_base(int value) noexcept { healthPool->set_hp_base(value); }

		void set_temp_hp(int value) noexcept { healthPool->set_temp_hp(value); }

		void add_temp_hp(int amount) noexcept
		{
			healthPool->add_temp_hp(amount);
		}

		int heal(int hpToHeal) { return healthPool->heal(hpToHeal); }

		// The one body both damage paths share, once the type has been vetted.
		int take_damage_hit_points(
			int damage,
			GameContext& ctx,
			DamageType damageType);

		// A hit as a plain total, for the types that are not resisted per die.
		// Refuses fire and cold: those arrive as ResistedDamage from
		// DamageResolver::reduce_dice, so a producer cannot skip the reduction.
		int take_damage(int damage, GameContext& ctx, DamageType damageType);
		// The hit, then the death if it killed: the creature dies, and when the
		// player dealt it to anyone else the player is paid for the kill.
		void take_damage_and_check_death(
			int damage,
			GameContext& ctx,
			DamageType damageType,
			DamageSource source);
		// A hit whose dice have been reduced by this creature's resistance.
		int take_damage(
			const DamageResolver::ResistedDamage& damage,
			GameContext& ctx);
		void take_damage_and_check_death(
			const DamageResolver::ResistedDamage& damage,
			GameContext& ctx,
			DamageSource source);

		// Who this creature is as a dealer of damage: PLAYER for the player,
		// MONSTER for every other creature.
		//
		// Example:
		//   player->as_damage_source(); // -> DamageSource::PLAYER
		//   goblin.as_damage_source(); // -> DamageSource::MONSTER
		[[nodiscard]] DamageSource as_damage_source() const noexcept
		{
			return is_player() ? DamageSource::PLAYER : DamageSource::MONSTER;
		}

		// Constitution tracking accessors
		[[nodiscard]] std::optional<int> get_last_constitution() const noexcept
		{
			return constitutionTracker->get_last_constitution();
		}

		void set_last_constitution(int value) noexcept
		{
			constitutionTracker->set_last_constitution(value);
		}

		void update_constitution_bonus(GameContext& ctx);

		// Constitution mends wounds: from a score of 20 any creature, monsters
		// included, heals 1 point each time its row's number of turns has run,
		// counted in rounds since the game began.
		//
		// Example, a fighter at Constitution 25, one turn between points:
		//   fighter.regenerate_from_constitution(10, dataManager);   // heals 1
		//   fighter.regenerate_from_constitution(11, dataManager);
		//   // heals nothing
		void regenerate_from_constitution(
			int roundsElapsed,
			const DataManager& dataManager);

		// A worn ring of regeneration heals a point each time a turn of rounds
		// has run, fire and acid wounds included, never past the maximum, for
		// any wearer. It never raises a dead wearer.
		//
		// Example, a wounded fighter wearing one:
		//   fighter.regenerate_from_ring(10); // heals 1
		//   fighter.regenerate_from_ring(11); // heals nothing
		void regenerate_from_ring(int roundsElapsed);

		// The doses at work in this creature, in the order it took them.
		[[nodiscard]] const std::vector<PendingPoison>& get_pending_poisons()
			const noexcept
		{
			return pendingPoisons;
		}

		// Takes a dose, which lands once its roundsUntilOnset rounds have run.
		// Each dose keeps its own count and lands in full, whatever else is
		// working.
		//
		// Example, bitten by a huge spider and again ten rounds later:
		//   victim.take_poison(
		//       PendingPoison{ .roundsUntilOnset = 15, .damage = 15 });
		//   // ten rounds on, the same again
		//   // -> 15 points five rounds later, and 15 more ten after that
		void take_poison(PendingPoison dose);

		// One round of that wait, for every dose. A dose lands when its rounds
		// run out, and a creature already dead is left alone. A dose that
		// debilitates starts its condition at roundEndTime, the clock reading
		// at which the round it landed in ends.
		void tick_poison(int roundEndTime, GameContext& ctx);

		// Lifecycle hooks - Player overrides; monsters no-op Called when a
		// creature dies - Player saves/defeats; a monster drops its pack and
		// what it wore where it fell, and leaves a corpse. Pays nobody: the
		// kill's credit is take_damage_and_check_death's, which knows who dealt
		// it.
		virtual void die(GameContext& ctx);

		// False, since a creature may have walked off. True for a mimic in
		// disguise, which stands still as the item it looks like.
		//
		// Example:
		//   goblin.stays_where_seen();           // -> false
		//   disguisedMimic.stays_where_seen();   // -> true
		[[nodiscard]] bool stays_where_seen() const noexcept override;

		TileRef get_display_tile() const noexcept override;
		ColorPairId get_display_color() const noexcept override;

		std::unique_ptr<Attacker> attacker; // the actor can attack
		// the actor can earn experience
		std::unique_ptr<ExperienceReward> experienceReward;
		std::unique_ptr<ArmorClass> armorClass; // the actor has armor class
		std::unique_ptr<HealthPool> healthPool; // the actor has health
		// tracks constitution changes for HP adjustments
		std::unique_ptr<ConstitutionTracker> constitutionTracker;
		std::unique_ptr<Ai> ai; // the actor can have AI
		std::unique_ptr<ShopKeeper> shop; // shopkeeper component for trading
		CreatureInventory inventoryData;
	};

} // namespace CppRL
