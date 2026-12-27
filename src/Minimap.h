#pragma once

namespace CppRL
{

	class Map;
	class Renderer;
	struct GameContext;
	struct Vector2D;

	class Minimap
	{
		bool visible{ false };

	public:
		void toggle() noexcept;
		[[nodiscard]] bool is_visible() const noexcept;
		// Whether the open minimap lies over that pixel of the window, its
		// frame included. A closed one lies over nothing.
		//
		// Example, open, in a window 1280 by 900:
		//   minimap.covers(Vector2D{ 1000, 100 }, map, renderer);  // -> true
		//   minimap.covers(Vector2D{ 1000, 700 }, map, renderer);  // -> false
		[[nodiscard]] bool covers(
			Vector2D pixel,
			const Map& map,
			const Renderer& renderer) const;
		void render(const GameContext& ctx) const;
	};

} // namespace CppRL
