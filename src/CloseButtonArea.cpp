#include "CloseButtonArea.h"
#include "Renderer.h"

namespace CppRL
{

	CloseButtonArea::CloseButtonArea(const Renderer& renderer)
	{
		int fontOff = (UI_PANEL_BORDER - renderer.get_font_size()) / 2;
		int textW = renderer.measure_text("[X]");
		pixelX = renderer.get_screen_width() - 2 * UI_PANEL_BORDER +
			(UI_PANEL_BORDER - textW) / 2;
		pixelY = fontOff;
		width = textW;
		height = renderer.get_font_size();
	}

} // namespace CppRL
