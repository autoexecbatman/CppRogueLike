// file: PlayerController.h
// Translates human input (keyboard + mouse) into game actions for the player.
// Not an AI -- does not inherit from Ai. Player owns this; monsters never touch it.
#pragma once

#include <functional>
#include <optional>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "Actor.h"
#include "GameContext.h"
#include "TurnSchedule.h"
#include "UniqueId.h"

namespace CppRL
{

	class Player;
	class Item;
	struct Vector2D;

	enum class Controls;

	enum class PendingDoorAction
	{
		NONE,
		OPEN,
		CLOSE,
		DISARM
	};

	class PlayerController final
	{
	private:
		Player& playerOwner;

		// Mouse navigation mode -- one authoritative state, no scattered
		// optionals
		enum class MouseMode
		{
			IDLE,
			WALK,
			WALK_TO_PICKUP,
			WALK_TO_DOOR,
			WALK_TO_STAIRS
		};

		// What the hero had to fear at one moment of a walk.
		struct WalkDanger
		{
			int hitPoints{ 0 };
			std::vector<UniqueId::IdType> enemiesInView{};
		};

		bool shouldComputeFOV{ false };
		bool isWaiting{ false };
		// The clock reading the confusion ends at, held until the player is
		// told it has ended; empty when no confusion is pending. A clock
		// reading rather than a count of rounds, which would fall once per
		// action and free a hasted player in half the rounds named.
		std::optional<int> confusionEndTime{};
		PendingDoorAction pendingDoorAction{ PendingDoorAction::NONE };
		MouseMode mouseMode{ MouseMode::IDLE };
		PendingDoorAction mouseDoorAction{ PendingDoorAction::NONE };
		Vector2D mouseDoorTarget{ -1, -1 };
		WalkDanger dangerAtLastStep{};

		void move(Vector2D target);
		// Picks up the first item lying on the player's own tile. Gold goes
		// straight to the purse and is never carried. Anything else is refused
		// before ownership moves - a full pack says so, and one that would be
		// overloaded says "Too heavy to carry" - so a refused item stays on the
		// floor rather than being destroyed. Reaching down costs a round,
		// whatever comes of it.
		//
		// Example, standing on a potion with room to carry it:
		//   pick_item(ctx);
		//   // "You picked up a health potion." - the floor loses it
		//   pick_item(ctx);
		//   // "There's nothing here to pick up." - the tile is bare now
		void pick_item(GameContext& ctx);

		void drop_item(GameContext& ctx);
		bool is_pickable_at_position(const Actor& actor) const;
		Item* chose_from_inventory(int ascii, GameContext& ctx);
		// Names every item lying on one tile, one message each. Reports nothing
		// when the tile is bare - it is the look command's floor half, so
		// silence is the answer for an empty tile rather than a message saying
		// so.
		//
		// Example, a tile holding a sword and a potion:
		//   look_on_floor(tile, ctx);
		//   // "There's a long sword here", "There's a health potion here"
		void look_on_floor(Vector2D target, GameContext& ctx);
		bool look_to_attack(Vector2D& target, GameContext& ctx);
		bool look_to_move(const Vector2D& targetPosition, GameContext& ctx);
		void call_action(Controls key, GameContext& ctx);
		bool resolve_pending_door(GameContext& ctx);
		void resolve_peaceful_bump(Creature& target, GameContext& ctx);
		void swap_places_with(Creature& target, GameContext& ctx);
		void attempt_turn_undead(GameContext& ctx);
		void confirm_attack_on_peaceful(Creature& target, GameContext& ctx);
		void strike(Creature& target, GameContext& ctx);
		Vector2D handle_direction_input(int dirKey, GameContext& ctx);
		void flush_fov(GameContext& ctx);
		// What there is to fear now: the hero's hit points, the temporary ones
		// included, and every enemy the player can see.
		//
		// Example, a hero of 20 hit points, a goblin in view and one behind a
		// wall:
		//   walk_danger(ctx).hitPoints;              // -> 20
		//   walk_danger(ctx).enemiesInView.size();   // -> 1
		[[nodiscard]] WalkDanger walk_danger(const GameContext& ctx) const;
		// The enemies in view who were not at the last step of the walk. The
		// pointers hold until the list of creatures changes.
		//
		// Example, a goblin who was in view when the walk began and an orc who
		// comes round the corner:
		//   new_enemies(ctx).front()->get_name();   // -> "orc"
		[[nodiscard]] std::vector<const Creature*> new_enemies(
			const GameContext& ctx) const;
		// Whether the hero has been hurt since the last step of the walk, or
		// sees an enemy who was not in view then. A wound that has healed again
		// since that step is not noticed.
		//
		// Example, a goblin who was in view when the walk began:
		//   has_new_danger(ctx);   // -> false
		//   // a second goblin comes round the corner
		//   has_new_danger(ctx);   // -> true
		[[nodiscard]] bool has_new_danger(const GameContext& ctx) const;
		// Names each new enemy in the message log, one line for each, and is
		// silent when there is none: a hit has a line of its own.
		//
		// Example, an orc who comes round the corner:
		//   tell_of_new_enemies(ctx);
		//   // "You catch sight of an orc."
		void tell_of_new_enemies(GameContext& ctx) const;
		// Forgets the route and the errand at its end. The hero stands where
		// they are.
		//
		// Example, three steps from a potion the player clicked:
		//   stop_walking(ctx);
		//   // the next frame without input does nothing
		void stop_walking(GameContext& ctx);
		// Takes the next step of a walk, and at the goal does the errand the
		// walk was for. The walk ends where a step is refused, and an errand is
		// left undone when the last step brought new danger, which is told.
		// Returns false when no walk is under way, so the input is the hero's
		// to answer.
		//
		// Example, two squares from a potion the player clicked:
		//   handle_mouse_path(ctx);   // -> true, one square on
		//   handle_mouse_path(ctx);   // -> true, there, and the potion taken
		//   handle_mouse_path(ctx);   // -> false, the walk is over
		bool handle_mouse_path(GameContext& ctx);
		bool execute_arrival(GameContext& ctx);
		// Turns a left click on the map into an action, chosen by what is under
		// it. Clicking the player's own tile takes the stairs when standing on
		// them and picks up otherwise. Clicking an adjacent creature attacks it
		// at once; a distant one is not walked to, because a route never runs
		// through a creature. Any other tile begins a path, and a tile holding
		// an item or a door walks to pick up or to open. A click where no tile
		// is drawn, as on the panels, does nothing.
		//
		// Example, clicking a tile two squares away that holds a potion:
		//   handle_left_click(ctx);
		//   // mode becomes WALK_TO_PICKUP and the path begins
		void handle_left_click(GameContext& ctx);
		// Opens a context menu for whatever is under the cursor, built from
		// what is actually there: an item on the tile adds "Pick up", a door
		// adds its own actions, and "Cancel" comes last. No menu opens where
		// there is nothing to do, as on rock, on the panels or on the minimap.
		//
		// Example, right-clicking a tile holding a dagger:
		//   handle_right_click(ctx);
		//   // a menu with "Pick up dagger" and "Cancel"
		void handle_right_click(GameContext& ctx);
		// The command a context menu runs to walk to worldTile and pick up what
		// lies there.
		//
		// Example, the entry for a dagger two tiles away:
		//   actions.push_back(
		//       { "Pick up dagger", walk_to_pick_up_command(tile) });
		std::function<void(GameContext&)> walk_to_pick_up_command(
			Vector2D worldTile);
		// The command a context menu runs to open or close the door on
		// worldTile: at once when the player stands beside it, after a walk to
		// its approach otherwise.
		//
		// Example, the entry for a closed door:
		//   const auto open = work_the_door_command(
		//       door,
		//       PendingDoorAction::OPEN);
		//   actions.push_back({ "Open door", open });
		std::function<void(GameContext&)> work_the_door_command(
			Vector2D worldTile,
			PendingDoorAction doorAction);
		Vector2D find_door_approach(
			Vector2D doorTile,
			const GameContext& ctx) const;
		// Four-branch locked-door resolution: key, Open Locks, force by
		// Strength, blocked. A pick takes 1d10 rounds and is tried once per
		// lock per level; a refused pick goes on to forcing in the same bump.
		// Forcing is tried once per door, and only on a Strength row that has a
		// chance for it. Returns true when time is spent.
		bool resolve_locked_door(Vector2D doorPos, GameContext& ctx);
		// Opens or closes the door beside the player, says what happened, and
		// spends a round when the door moved. A locked door goes to
		// resolve_locked_door, which charges what its own attempt takes. A
		// door already as asked, or blocked, costs nothing.
		//
		// Example, a shut door to the east:
		//   work_door(east, PendingDoorAction::OPEN, ctx);
		//   // "You open the door." - the clock moves 120
		//   work_door(east, PendingDoorAction::OPEN, ctx);
		//   // "The door is already open." - the clock stands
		void work_door(
			Vector2D doorPos,
			PendingDoorAction doorAction,
			GameContext& ctx);
		// Plans a route to walkDest and starts a walk on it; the first step
		// comes with the next frame. actionTarget is what the errand at the end
		// is about: a door, say, while walkDest is the square beside it. An
		// enemy in view now is one the player knows, and does not end this
		// walk. Where no route leads, nothing starts.
		//
		// Example, a potion three squares away:
		//   begin_path_walk(
		//       potion,
		//       potion,
		//       MouseMode::WALK_TO_PICKUP,
		//       PendingDoorAction::NONE,
		//       ctx);
		void begin_path_walk(
			Vector2D walkDest,
			Vector2D actionTarget,
			MouseMode mode,
			PendingDoorAction doorAction,
			GameContext& ctx);

	public:
		explicit PlayerController(Player& owner);

		void update(GameContext& ctx);
		void load(const nlohmann::json& savedState);
		void save(nlohmann::json& savedState) const;
		void display_inventory(GameContext& ctx);

		void apply_confusion(int durationRounds, int currentTime)
		{
			confusionEndTime = expiry_time(currentTime, durationRounds);
		}

		[[nodiscard]] bool is_confused(int currentTime) const
		{
			return confusionEndTime.has_value() &&
				currentTime < *confusionEndTime;
		}
	};

} // namespace CppRL
