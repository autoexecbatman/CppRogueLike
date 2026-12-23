#pragma once

#include <optional>

#include <nlohmann/json_fwd.hpp>

#include "Ai.h"
#include "AiMonster.h"
#include "Vector2D.h"

namespace CppRL
{

	// Forward declarations
	class Creature;
	struct GameContext;

	// A spider hunts and searches as any monster does. While it does not see
	// the player it may also pick a spot by the walls, walk there and lie in
	// wait.
	class AiSpider : public AiMonster
	{
	private:
		// The spot it is walking to, to lie in wait there.
		std::optional<Vector2D> ambushSpot{};

		// Sometimes picks a spot to lie in wait on. More often while it looks
		// for a player it lost; never as a newcomer with nobody to look for.
		void consider_ambush(const Creature& owner, GameContext& ctx);

		// One turn of going to the picked spot and settling there. The spot is
		// given up when no step toward it can be made.
		void go_to_ambush(Creature& owner, GameContext& ctx);

		// Stop here and lie in wait.
		void lie_in_wait(const GameContext& ctx);

	protected:
		// The clock reading the ambush ends at. Read only while isAmbushing,
		// and always set when an ambush begins, so there is no reading it
		// before it means anything.
		int ambushEndTime{ 0 };
		bool isAmbushing{ false }; // Is this spider currently in ambush mode?
		bool webLaid{ false }; // Tracks if this spider has created a web

		// Bites a target it stands beside, with its venom, and otherwise walks
		// toward it. A spider takes no morale check.
		void move_or_attack(
			Creature& owner,
			Creature& target,
			GameContext& ctx) override;

		// One round of the spider's attacks: its bite, and the venom a bite
		// that lands injects.
		//
		// Example, beside the player:
		//   bite(owner, *ctx.player(), ctx);
		//   // attack roll, damage on a hit, then the venom
		void bite(Creature& owner, Creature& target, GameContext& ctx);

		// What this spider's venom does to a victim its bite has just landed
		// on. This one is the Monstrous Manual's hairy spider, whose weak
		// poison penalises rather than wounds; the kinds with a Table 51 poison
		// override it.
		virtual void inject_venom(
			Creature& owner,
			Creature& target,
			GameContext& ctx);

		// A spot by the walls to lie in wait on, picked at random from those
		// within eight steps' walk; its own square when that already serves.
		// With a player to look for, the spot is 3 to 12 tiles from where it
		// last saw them. Returns nullopt when there is no such spot.
		//
		// Example, in the middle of a walled chamber:
		//   find_ambush_position(spider, ctx); // -> a square along its edge
		std::optional<Vector2D> find_ambush_position(
			const Creature& owner,
			GameContext& ctx);

		// Check if a position is a good ambush spot (near walls)
		bool is_good_ambush_spot(Vector2D position, GameContext& ctx);

	public:
		void update(Creature& owner, GameContext& ctx) override;

		[[nodiscard]] AiType get_ai_type() const noexcept override
		{
			return AiType::SPIDER;
		}

		void load(const nlohmann::json& source) override;
		void save(nlohmann::json& output) const override;

		bool has_laid_web() const { return webLaid; }

		void set_web_laid(bool status) { webLaid = status; }
	};

} // namespace CppRL
