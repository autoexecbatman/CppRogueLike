#pragma once

#include "SpellTile.h"
#include "TileFeature.h"

namespace CppRL
{

	struct GameContext;
	struct Vector2D;
	class Creature;
	class TileConfig;

	// A spider web, which can trap any creature that does not walk webs
	class Web : public SpellTile
	{
	private:
		// How strong the web is (affects escape difficulty)
		int webStrength{ 2 };

	public:
		Web(Vector2D position, int strength, const TileConfig& tileConfig);

		// Web properties
		int get_strength() const { return webStrength; }

		void set_strength(int strength) { webStrength = strength; }

		// Apply web effect to a creature trying to pass through

		EntryResult on_creature_enter(
			Creature& creature,
			GameContext& ctx) override;

		// Destroy this web
		void destroy();
	};

} // namespace CppRL
