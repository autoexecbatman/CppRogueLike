// file: SafeFileTest.cpp
// A file is replaced whole or left alone. Each failure is made real: a folder
// sits where the temporary file goes, a folder sits where the file goes, the
// file is read-only, or the stream takes only part of the text. The second
// half drives every data writer the same way, so a writer that opens its file
// directly is caught.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=SafeFile*

#include <gtest/gtest.h>

#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
#include <optional>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <streambuf>
#include <string>

#include "src/ContentRegistry.h"
#include "src/ContentRegistryIO.h"
#include "src/ItemRegistry.h"
#include "src/MonsterRegistry.h"
#include "src/Palette.h"
#include "src/Paths.h"
#include "src/PrefabLibrary.h"
#include "src/SafeFile.h"
#include "src/SpellRegistry.h"
#include "tests/mocks/TempTestPath.h"

namespace CppRL
{

	namespace
	{

		// A stream buffer that takes no byte, as a full disk does.
		class FullDisk : public std::streambuf
		{
		};

		// A stream buffer that takes every byte and fails when flushed, as a
		// disk that fills while buffered text is written out does.
		class DiskFullAtFlush : public std::streambuf
		{
		protected:
			int_type overflow(int_type character) override
			{
				return traits_type::not_eof(character);
			}

			int sync() override { return -1; }
		};

		std::string bytes_of(const std::filesystem::path& file)
		{
			std::ifstream in(file, std::ios::binary);
			return std::string{
				std::istreambuf_iterator<char>(in),
				std::istreambuf_iterator<char>(),
			};
		}

	} // namespace

	// A folder of the test's own, with one file in it.
	class SafeFileTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			folder = temp_test_path("folder");
			file = folder / "data.json";
			std::filesystem::create_directories(folder);
			std::ofstream out(file, std::ios::binary);
			out << "before";
		}

		void TearDown() override
		{
			if (std::filesystem::exists(file))
			{
				std::filesystem::permissions(
					file,
					std::filesystem::perms::owner_write,
					std::filesystem::perm_options::add);
			}
			std::filesystem::remove_all(folder);
		}

		// Puts a folder where the temporary file goes, so no writer can make
		// one.
		void block_the_temporary() const
		{
			std::filesystem::create_directories(temporary_beside(file));
		}

		// What the call threw, or a failure if it threw nothing.
		static std::string refusal_of(const std::function<void()>& call)
		{
			try
			{
				call();
			}
			catch (const std::exception& refusal)
			{
				return refusal.what();
			}
			ADD_FAILURE() << "the write was not refused";
			return {};
		}

		// Saves over a copy of a shipped file while the temporary is blocked:
		// the save is refused by the file's name and the copy keeps its bytes.
		void expect_refused_and_untouched(
			std::string_view shipped,
			const std::function<void()>& save) const
		{
			std::filesystem::copy_file(
				Paths::resolve(shipped),
				file,
				std::filesystem::copy_options::overwrite_existing);
			// One more line break than any writer leaves, so a rewrite with
			// the same records still shows.
			{
				std::ofstream out(file, std::ios::binary | std::ios::app);
				out << '\n';
			}
			const std::string before = bytes_of(file);
			block_the_temporary();

			const std::string refusal = refusal_of(save);

			EXPECT_NE(refusal.find("data.json"), std::string::npos) << refusal;
			EXPECT_TRUE(bytes_of(file) == before)
				<< shipped << " was changed by a refused save";
		}

		std::filesystem::path folder{};
		std::filesystem::path file{};
	};

	TEST_F(SafeFileTest, AWrittenFileHoldsTheNewTextAndLeavesNoTemporary)
	{
		replace_file(file, "after", "SafeFileTest");

		EXPECT_EQ(bytes_of(file), "after");
		EXPECT_FALSE(std::filesystem::exists(temporary_beside(file)));
	}

	TEST_F(SafeFileTest, AFileThatIsNotThereIsCreated)
	{
		const std::filesystem::path fresh = folder / "fresh.json";

		replace_file(fresh, "first", "SafeFileTest");

		EXPECT_EQ(bytes_of(fresh), "first");
	}

	TEST_F(SafeFileTest, ATemporaryThatCannotBeMadeLeavesTheFile)
	{
		block_the_temporary();

		const auto write = [this]()
		{
			replace_file(file, "after", "SafeFileTest");
		};
		const std::string refusal = refusal_of(write);

		EXPECT_NE(refusal.find("SafeFileTest"), std::string::npos) << refusal;
		EXPECT_NE(refusal.find("data.json"), std::string::npos) << refusal;
		EXPECT_NE(refusal.find("does not open"), std::string::npos) << refusal;
		EXPECT_EQ(bytes_of(file), "before");
	}

	// A folder with something in it cannot be replaced by a file anywhere.
	TEST_F(SafeFileTest, AFailedSwapRemovesTheTemporary)
	{
		const std::filesystem::path target = folder / "target";
		std::filesystem::create_directories(target / "inside");

		const auto write = [&target]()
		{
			replace_file(target, "after", "SafeFileTest");
		};
		const std::string refusal = refusal_of(write);

		EXPECT_NE(refusal.find("target"), std::string::npos) << refusal;
		EXPECT_TRUE(std::filesystem::is_directory(target / "inside"));
		EXPECT_FALSE(std::filesystem::exists(temporary_beside(target)));
	}

	TEST_F(SafeFileTest, AWriteThatStopsShortIsReported)
	{
		std::ostringstream whole{};
		EXPECT_TRUE(write_whole(whole, "abc"));
		EXPECT_EQ(whole.str(), "abc");

		FullDisk fullDisk{};
		std::ostream full(&fullDisk);
		EXPECT_FALSE(write_whole(full, "abc"));

		DiskFullAtFlush fullAtFlush{};
		std::ostream late(&fullAtFlush);
		EXPECT_FALSE(write_whole(late, "abc"));
	}

	TEST_F(SafeFileTest, ARefusedSaveIsAReasonAndAWrittenOneIsNothing)
	{
		const auto written = []() {};
		EXPECT_FALSE(save_refusal(written).has_value());

		const auto refused = []()
		{
			throw std::runtime_error("the disk is full");
		};
		std::optional<std::string> reason{};
		ASSERT_NO_THROW(reason = save_refusal(refused));
		ASSERT_TRUE(reason.has_value());
		EXPECT_EQ(*reason, "the disk is full");
	}

	TEST_F(SafeFileTest, ARefusedItemSaveLeavesItsFile)
	{
		ItemRegistry items{};
		items.load(Paths::ITEMS);
		const auto save = [&]()
		{
			items.save(file.string());
		};
		expect_refused_and_untouched(Paths::ITEMS, save);
	}

	TEST_F(SafeFileTest, ARefusedMonsterSaveLeavesItsFile)
	{
		MonsterRegistry monsters{};
		monsters.load(Paths::MONSTERS);
		const auto save = [&]()
		{
			monsters.save(file.string());
		};
		expect_refused_and_untouched(Paths::MONSTERS, save);
	}

	TEST_F(SafeFileTest, ARefusedSpellSaveLeavesItsFile)
	{
		SpellRegistry spells{};
		spells.load(Paths::SPELLS);
		const auto save = [&]()
		{
			spells.save(file.string());
		};
		expect_refused_and_untouched(Paths::SPELLS, save);
	}

	TEST_F(SafeFileTest, ARefusedTileSaveLeavesItsFile)
	{
		ContentRegistry tiles{};
		ContentRegistryIO::load(tiles, Paths::CONTENT_TILES);
		const auto save = [&]()
		{
			ContentRegistryIO::save(tiles, file.string());
		};
		expect_refused_and_untouched(Paths::CONTENT_TILES, save);
	}

	TEST_F(SafeFileTest, ARefusedRoomSaveLeavesItsFile)
	{
		PrefabLibrary rooms{};
		rooms.load(Paths::PREFABS);
		const auto save = [&]()
		{
			rooms.save(file.string());
		};
		expect_refused_and_untouched(Paths::PREFABS, save);
	}

	// The palette saves to the file it was loaded from, so it loads the copy.
	TEST_F(SafeFileTest, ARefusedPaletteSaveLeavesItsFile)
	{
		std::filesystem::copy_file(
			Paths::resolve(Paths::TILE_CONFIG),
			file,
			std::filesystem::copy_options::overwrite_existing);
		Palette palette{};
		palette.load(file.string());
		const auto save = [&]()
		{
			palette.save();
		};
		expect_refused_and_untouched(Paths::TILE_CONFIG, save);
	}

} // namespace CppRL
