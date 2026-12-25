#pragma once

namespace CppRL
{

	// CloseButtonArea -- hit-test region for the close button of a panel that
	// fills the window. Answers whether a pixel falls inside the button.

	class Renderer;

	class CloseButtonArea
	{
	private:
		int pixelX{};
		int pixelY{};
		int width{};
		int height{};

	public:
		explicit CloseButtonArea(const Renderer& renderer);

		bool contains(int pointX, int pointY) const
		{
			return pointX >= pixelX && pointX < pixelX + width &&
				pointY >= pixelY && pointY < pixelY + height;
		}

		int get_x() const { return pixelX; }

		int get_y() const { return pixelY; }
	};

} // namespace CppRL
