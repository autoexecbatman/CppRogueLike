#pragma once

namespace CppRL
{

	class Creature;
	struct Vector2D;
	struct GameContext;

	namespace SpellAnimations
	{
		// Plays the player's casting gesture toward target when the caster is
		// the player; a monster's casting, or a context with no renderer,
		// plays nothing. A target on the caster's own tile keeps the facing.
		//
		// Example, the player at { 5, 5 }:
		//   player_cast(player, { 9, 5 }, ctx);
		//   // -> CAST, facing east
		//   player_cast(kobold, { 5, 5 }, ctx);
		//   // -> nothing; the player stays as it was
		void player_cast(
			const Creature& caster,
			Vector2D target,
			GameContext& ctx);
		void animate_lightning(Vector2D from, Vector2D to, GameContext& ctx);
		void animate_explosion(Vector2D center, int radius, GameContext& ctx);
		void animate_creature_hit(Vector2D position, GameContext& ctx);
		void animate_magic_missile(
			Vector2D from,
			Vector2D to,
			GameContext& ctx);
	} // namespace SpellAnimations

} // namespace CppRL
