#pragma once

#include <optional>
#include <string>

#include <nlohmann/json_fwd.hpp>

#include "Ai.h"
#include "Pathfinding.h"
#include "Vector2D.h"

namespace CppRL
{

	class Creature;
	struct GameContext;

	// A monster acts on what it saw. While it sees the player it hunts; once it
	// loses them it walks to the square it last saw them on, looks round for
	// ten rounds and gives up. With nobody to look for, a newcomer walks from
	// room to room and a resident keeps to its place.
	class AiMonster : public Ai
	{
	private:
		// Where it last saw the player, until it gives up looking.
		std::optional<Vector2D> lastSeenAt{};
		// The clock reading its look round ends at; empty while it is still on
		// its way to that square.
		std::optional<int> searchEndTime{};
		// The square in another room a newcomer is walking to.
		std::optional<Vector2D> wanderGoal{};

		void decide_action(Creature& owner, GameContext& ctx);
		void search(Creature& owner, GameContext& ctx);
		void walk_between_rooms(Creature& owner, GameContext& ctx);

	protected:
		virtual void move_or_attack(
			Creature& owner,
			Creature& target,
			GameContext& ctx);

		// Whether the creature sees the player now: the player's sight reaches
		// it, the player is not invisible, and it has not failed a save against
		// their Sanctuary.
		//
		// Example, in plain view of the player:
		//   sees_player(goblin, ctx); // -> true
		//   sees_player(goblin, ctx); // -> false once the player is invisible
		[[nodiscard]] static bool sees_player(
			const Creature& owner,
			const GameContext& ctx);

		// Brings the memory up to date for this turn. Seeing the player records
		// their square and ends any search or walk; ignoring a warded player
		// forgets them.
		void remember_player(Creature& owner, const GameContext& ctx);

		// Drops the remembered square and the search for it.
		void forget_player();

		// Where the player was last seen, or nullopt with nobody to look for.
		[[nodiscard]] std::optional<Vector2D> last_seen_at() const
		{
			return lastSeenAt;
		}

		// The turn of a creature that does not see the player: search, else
		// walk between rooms as a newcomer, else drift on 1 turn in 20.
		void act_unseeing(Creature& owner, GameContext& ctx);

		// One step toward a square by the cheapest way, round whoever stands in
		// it. With no way open it comes as near as it can. REFUSED means no
		// step was made. Requires a goal other than the creature's own square.
		//
		// Example, along a corridor from (9,5):
		//   walk_toward(goblin, Vector2D{ 5, 5 }, ctx); // -> MOVED, to (8,5)
		static Pathfinding::StepResult walk_toward(
			Creature& owner,
			Vector2D goal,
			GameContext& ctx);

		// A square in a saved record: written only when there is one, and read
		// back as nullopt when the key is absent.
		//
		// Example:
		//   save_square(output, "wanderGoal", Vector2D{ 3, 5 });
		//   load_square(output, "wanderGoal"); // -> (3,5)
		//   load_square(output, "lastSeenAt"); // -> nullopt
		static void save_square(
			nlohmann::json& output,
			const std::string& key,
			const std::optional<Vector2D>& square);
		[[nodiscard]] static std::optional<Vector2D> load_square(
			const nlohmann::json& source,
			const std::string& key);

	public:
		void update(Creature& owner, GameContext& ctx) override;

		[[nodiscard]] AiType get_ai_type() const noexcept override
		{
			return AiType::MONSTER;
		}

		void load(const nlohmann::json& source) override;
		void save(nlohmann::json& output) const override;
	};

} // namespace CppRL
