// file: AnimationSystem.h
#pragma once

#include <functional>
#include <random>
#include <vector>

#include "ProjectileLaunch.h"
#include "TileRef.h"
#include "Vector2D.h"

namespace CppRL
{

	class Renderer;
	class TileConfig;

	enum class ParticleShape
	{
		CIRCLE, // Raylib filled circle - blood, sparks
		TILE, // one cell of a sheet - named effects
		PIXEL, // Single DrawPixel - fire, embers
	};

	struct AnimEntry
	{
		float pixelX{ 0.0f }; // world-space pixel position
		float pixelY{ 0.0f };
		float velocityX{ 0.0f }; // world-space pixels per second
		float velocityY{ 0.0f };
		// upward buoyancy - negative = rises; zero = drag only
		float accelerationY{ 0.0f };
		// perpendicular swirl per frame; 0 = straight arcs
		float turbulence{ 0.0f };
		float radius{ 4.0f }; // pixels, for CIRCLE shape
		TileRef tile{}; // used only for TILE shape
		unsigned char red{ 0 };
		unsigned char green{ 0 };
		unsigned char blue{ 0 };
		// color at end of lifetime - interpolated over duration
		unsigned char redEnd{ 0 };
		unsigned char greenEnd{ 0 }; // default 0,0,0 = cool to black
		unsigned char blueEnd{ 0 };
		float spawnTime{ 0.0f };
		float duration{ 0.0f };
		ParticleShape shape{ ParticleShape::CIRCLE };
		bool additive{ false };
	};

	// One projectile in flight, in world pixels at the tile size the system
	// was given at init. spawn_projectile makes one; update_and_render moves
	// and draws it, and drops it after it arrives or overstays maxDuration.
	struct ProjectileEntry
	{
		// How it is drawn: a glowing missile, an arrow or a stone.
		ProjectileLook look{ ProjectileLook::SPELL };
		// Where it is now, across and down.
		float pixelX{ 0.0f };
		// See pixelX.
		float pixelY{ 0.0f };
		// The centre of the target tile, across and down.
		float targetPixelX{ 0.0f };
		// See targetPixelX.
		float targetPixelY{ 0.0f };
		// Pixels per second.
		float speed{ 0.0f };
		// How far it weaves across its path at launch; 0 flies straight.
		float wobbleStrength{ 0.0f };
		// The distance to the target at launch, at least one pixel.
		float initialDistance{ 0.0f };
		// Game clock seconds when the last spark of its trail was left.
		float lastTrailTime{ 0.0f };
		// The missile tile a SPELL look draws.
		TileRef tile{};
		// The tint of a SPELL look's tile and trail, red channel.
		unsigned char red{ 255 };
		// The tint's green channel.
		unsigned char green{ 255 };
		// The tint's blue channel.
		unsigned char blue{ 255 };
		// Game clock seconds when it appears; it waits unseen until then.
		float spawnTime{ 0.0f };
		// Seconds after spawnTime that it is dropped if it has not arrived.
		float maxDuration{ 0.0f };
		// Called once, within half a tile of the target; null afterwards.
		std::function<void()> onArrive{};
	};

	class AnimationSystem
	{
	private:
		std::vector<AnimEntry> entries;
		std::vector<ProjectileEntry> projectiles;
		TileRef bloodTile{};
		TileRef sparkTile{};
		TileRef missileTile{};
		int tileSize{ 32 };
		std::mt19937 generator;

		float random_range(float low, float high);

	public:
		void init(const TileConfig& tileConfig, int tile_size);

		// Particle bursts
		void spawn_melee_hit(Vector2D worldPosition);
		void spawn_death(Vector2D worldPosition);
		void spawn_blood_burst(Vector2D worldPosition, int count);
		void spawn_spark_burst(
			Vector2D worldPosition,
			int count,
			unsigned char red,
			unsigned char green,
			unsigned char blue);

		// Multi-phase fire explosion: radial wavefront, color gradient, rising
		// embers
		void spawn_fireball_explosion(Vector2D center, int radius);

		// Lightning: flash tiles along a bresenham path
		void spawn_lightning_path(
			const std::vector<Vector2D>& path,
			unsigned char red,
			unsigned char green,
			unsigned char blue);

		[[nodiscard]] TileRef get_missile_tile() const noexcept
		{
			return missileTile;
		}

		// Sends a projectile from tile from to tile to, leaving as launch
		// says, at speed pixels per second, weaving by wobbleStrength, and
		// calls onArrive once when it gets there. tile and the three colour
		// channels draw a SPELL look; an arrow or stone ignores them.
		//
		// Example:
		//   animSystem.spawn_projectile({ 3, 4 }, { 7, 4 },
		//       PlayerMotion::release({ 4, 0 }, false, false),
		//       boltTile, 210, 180, 100, 550.0f, 0.0f, on_arrive);
		//   // -> an arrow appears at the archer's hand 0.16 s later, flies
		//   //    east and calls on_arrive half a tile short of { 7, 4 }
		//   animSystem.spawn_projectile(from, to, ProjectileLaunch{},
		//       missileTile, 200, 220, 255, 400.0f, 2.5f, on_arrive);
		//   // -> a glowing missile leaves from's centre at once, weaving
		void spawn_projectile(
			Vector2D from,
			Vector2D to,
			ProjectileLaunch launch,
			TileRef tile,
			unsigned char red,
			unsigned char green,
			unsigned char blue,
			float speed,
			float wobbleStrength,
			std::function<void()> onArrive);

		// Generic single effect
		void spawn_effect(
			Vector2D worldPosition,
			TileRef tile,
			unsigned char red,
			unsigned char green,
			unsigned char blue,
			float duration);

		void update_and_render(const Renderer& renderer);

		[[nodiscard]] bool has_active_entries() const noexcept
		{
			return !entries.empty() || !projectiles.empty();
		}
	};

} // namespace CppRL
