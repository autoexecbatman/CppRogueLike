// file: RoomPickerSheetsTest.cpp
//
// Checks that every sheet the room editor's tile picker offers is one the
// renderer loads. A sheet that is offered but never loaded shows an empty
// picker page.
//
// It needs the real sheets, so it runs in a child process with a hidden window
// (tests/mocks/HiddenRenderer.h) and skips where there is no OpenGL driver.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     cd build/bin/Debug
//     ./test_exe.exe --gtest_filter=RoomPickerSheetsTest.*

#include <gtest/gtest.h>

#include <format>
#include <string>

#include "src/Paths.h"
#include "src/RoomEditor.h"
#include "src/TileRef.h"
#include "tests/mocks/HiddenRenderer.h"

namespace CppRL
{

	namespace
	{
		// The child's body: asks the renderer about each offered sheet.
		[[noreturn]] void look_up_every_picker_sheet()
		{
			HiddenRenderer hidden{};
			hidden.renderer.load_art(
				Paths::resolve(Paths::ASSETS_DIR).string());
			// An empty list would pass the loop without checking anything.
			exit_unless(
				!room_picker_sheets().empty(),
				"the picker offers no sheet");
			for (const TileSheet sheet : room_picker_sheets())
			{
				const std::string refusal = std::format(
					"the picker offers sheet {}, which is not loaded",
					static_cast<int>(sheet));
				exit_unless(hidden.renderer.sheet_is_loaded(sheet), refusal);
			}
			finish_the_child();
		}
	} // namespace

	TEST(RoomPickerSheetsTest, EverySheetThePickerOffersIsLoaded)
	{
		const int childExitCode =
			exit_code_in_child(&look_up_every_picker_sheet);
		if (childExitCode == HIDDEN_RENDERER_NO_OPENGL_DRIVER)
		{
			GTEST_SKIP() << NO_OPENGL_DRIVER_REASON;
		}
		EXPECT_EQ(childExitCode, HIDDEN_RENDERER_PASSED);
	}

} // namespace CppRL
