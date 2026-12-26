// file: MutationPlanTest.cpp
// Every mutation plan in tests/ points at code that exists and at suites that exist.
//
// What it is for. A plan is a JSON file of edits, each naming a fragment of source to
// replace and a gtest filter to run afterwards. Both halves fail silently.
// `mutate.py` skips a mutation whose fragment it cannot find, so a plan whose
// anchors drifted tests nothing until somebody runs it. GoogleTest accepts a
// filter naming a suite that does not exist, matching no tests and saying so to nobody.
// `room_shape_mutations.json` named `TreasureRoomTest`, which has never existed - the
// fixture is `TreasureRoomFixture` - so a third of that plan's intended coverage never
// ran.
//
// A third check holds every plan to one way of running the suite: a call to
// tests/run_suite.ps1, which builds test_exe and runs it from build/bin/<configuration>,
// the directory CI uses.
//
// A fourth check reads the predictions. A mutation can name the one test that
// sees it, and that test has to exist under exactly that name.
//
// This is the census that used to be done by hand before every commit. Doing it here
// means a plan edited out from under itself fails on the next suite run instead of on
// the next time somebody remembers.
//
// What it does not check: whether a mutation is worth making, or whether the suite it
// names would actually catch it. Only `mutate.py` answers that, by running it.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=MutationPlanTest.*

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <ranges>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "src/Paths.h"

namespace CppRL
{

	namespace
	{

		// Every plan under tests/, found rather than listed, so a new one is
		// covered by being written.
		std::vector<std::filesystem::path> every_plan()
		{
			std::vector<std::filesystem::path> plans;
			const std::filesystem::path root = Paths::resolve("tests");
			if (!std::filesystem::is_directory(root))
			{
				return plans;
			}
			for (
				const auto& entry :
				std::filesystem::recursive_directory_iterator(root))
			{
				const std::string name = entry.path().filename().string();
				if (entry.is_regular_file() && name.contains("mutations") &&
					entry.path().extension() == ".json")
				{
					plans.push_back(entry.path());
				}
			}
			return plans;
		}

		// The file as mutate.py reads it: carriage returns folded away, so an
		// anchor written with plain newlines matches a file the working tree
		// keeps in CRLF.
		std::string source_as_the_tool_reads_it(
			const std::filesystem::path& path)
		{
			std::ifstream file(path, std::ios::binary);
			const std::string raw{
				std::istreambuf_iterator<char>(file),
				std::istreambuf_iterator<char>(),
			};
			std::string folded;
			folded.reserve(raw.size());
			for (size_t index = 0; index < raw.size(); ++index)
			{
				if (raw[index] == '\r' && index + 1 < raw.size() &&
					raw[index + 1] == '\n')
				{
					continue;
				}
				folded += raw[index];
			}
			return folded;
		}

		// The suite names this binary actually registers.
		std::set<std::string> registered_suites()
		{
			std::set<std::string> names;
			const ::testing::UnitTest& unitTest =
				*::testing::UnitTest::GetInstance();
			for (
				int index = 0; index < unitTest.total_test_suite_count();
				++index)
			{
				names.insert(unitTest.GetTestSuite(index)->name());
			}
			return names;
		}

		// Every test this binary registers, named as a gtest filter names it.
		std::set<std::string> registered_tests()
		{
			std::set<std::string> names;
			const ::testing::UnitTest& unitTest =
				*::testing::UnitTest::GetInstance();
			for (
				int suite = 0; suite < unitTest.total_test_suite_count();
				++suite)
			{
				const ::testing::TestSuite& testSuite =
					*unitTest.GetTestSuite(suite);
				for (int test = 0; test < testSuite.total_test_count(); ++test)
				{
					names.insert(
						std::format(
							"{}.{}",
							testSuite.name(),
							testSuite.GetTestInfo(test)->name()));
				}
			}
			return names;
		}

		// The test a registered suite name passes when it begins with suite, so
		// a pattern naming a fixture's prefix still finds its suites.
		//
		// Example, with suite holding "DoorForcing":
		//   naming_a_prefix_of(suite)("DoorForcingTest"); // -> true
		auto naming_a_prefix_of(const std::string& suite)
		{
			return [&suite](const std::string& registered)
			{
				return registered.starts_with(suite);
			};
		}

	} // namespace

	// A fragment that is no longer in its file is a mutation that never runs.
	TEST(MutationPlanTest, EveryAnchorAppearsExactlyOnceInItsFile)
	{
		const std::vector<std::filesystem::path> plans = every_plan();
		ASSERT_FALSE(plans.empty())
			<< "no plans found; the case measures nothing";

		for (const std::filesystem::path& planPath : plans)
		{
			std::ifstream planFile(planPath);
			ASSERT_TRUE(planFile.is_open()) << planPath.string();
			nlohmann::json plan;
			planFile >> plan;

			for (const auto& mutation : plan.at("mutations"))
			{
				const std::string file = mutation.at("file").get<std::string>();
				const std::string anchor =
					mutation.at("original").get<std::string>();
				const std::string source =
					source_as_the_tool_reads_it(Paths::resolve(file));

				size_t occurrences = 0;
				for (
					size_t at = source.find(anchor); at != std::string::npos;
					at = source.find(anchor, at + 1))
				{
					++occurrences;
				}
				EXPECT_EQ(occurrences, 1u)
					<< planPath.filename().string() << " -> " << file
					<< ": the fragment starting \"" << anchor.substr(0, 60)
					<< "\" appears " << occurrences << " times";
			}
		}
	}

	// A filter naming a suite that does not exist runs nothing and says
	// nothing.
	TEST(MutationPlanTest, EveryFilterNamesASuiteThatExists)
	{
		const std::set<std::string> suites = registered_suites();
		ASSERT_FALSE(suites.empty());

		for (const std::filesystem::path& planPath : every_plan())
		{
			std::ifstream planFile(planPath);
			ASSERT_TRUE(planFile.is_open()) << planPath.string();
			nlohmann::json plan;
			planFile >> plan;

			const std::string command =
				plan.at("test_command").back().get<std::string>();
			const std::string flag = "--gtest_filter=";
			const size_t at = command.find(flag);
			if (at == std::string::npos)
			{
				continue;
			}

			std::string filter = command.substr(at + flag.size());
			filter = filter.substr(0, filter.find_first_of(" \t"));

			size_t start = 0;
			while (start <= filter.size())
			{
				const size_t stop = filter.find(':', start);
				const std::string pattern = filter.substr(
					start,
					stop == std::string::npos ? std::string::npos :
												stop - start);
				start =
					stop == std::string::npos ? filter.size() + 1 : stop + 1;

				if (pattern.empty() || pattern.front() == '-')
				{
					continue;
				}
				std::string suite = pattern.substr(0, pattern.find('.'));
				while (!suite.empty() && suite.back() == '*')
				{
					suite.pop_back();
				}
				if (suite.empty())
				{
					continue;
				}

				// A pattern may name a fixture's prefix rather than the whole
				// suite.
				const auto names_this_suite = naming_a_prefix_of(suite);
				const bool known = suites.contains(suite) ||
					std::ranges::any_of(suites, names_this_suite);
				EXPECT_TRUE(known)
					<< planPath.filename().string() << ": the filter names '"
					<< pattern
					<< "', which matches no test suite in this binary";
			}
		}
	}

	// A filter naming no test runs none and passes, so a mutation whose test
	// was renamed would read as one that no test sees.
	TEST(MutationPlanTest, EveryTestAMutationNamesExists)
	{
		const std::set<std::string> tests = registered_tests();
		size_t namedTests = 0;

		for (const std::filesystem::path& planPath : every_plan())
		{
			std::ifstream planFile(planPath);
			ASSERT_TRUE(planFile.is_open()) << planPath.string();
			nlohmann::json plan;
			planFile >> plan;

			for (const auto& mutation : plan.at("mutations"))
			{
				if (!mutation.contains("test"))
				{
					continue;
				}
				++namedTests;
				const std::string test = mutation.at("test").get<std::string>();
				EXPECT_TRUE(tests.contains(test))
					<< planPath.filename().string() << ": no test is called '"
					<< test << "'";
			}
		}
		EXPECT_GT(namedTests, 0u) << "no plan names a test";
	}

	// tests/run_suite.ps1 is the one definition of how a plan builds and runs
	// the suite, so every plan calls it, naming only a configuration and a
	// filter. The filter is passed by name: given by position,
	// "--gtest_filter=..." is read as a parameter name, the call fails before
	// the build, so mutate.py's baseline fails and every sweep is refused.
	// Falsified 2026-10-21: with fov_map_mutations.json put back to its old
	// -Command string, this names that plan.
	TEST(MutationPlanTest, EveryPlanRunsTheSuiteThroughRunSuite)
	{
		const std::vector<std::filesystem::path> plans = every_plan();
		ASSERT_FALSE(plans.empty())
			<< "no plans found; the case measures nothing";

		const std::vector<std::string> prefix{
			"powershell",
			"-NoProfile",
			"-ExecutionPolicy",
			"Bypass",
			"-File",
			"tests/run_suite.ps1",
			"-Configuration",
		};
		for (const std::filesystem::path& planPath : plans)
		{
			std::ifstream planFile(planPath);
			ASSERT_TRUE(planFile.is_open()) << planPath.string();
			nlohmann::json plan;
			planFile >> plan;

			const std::vector<std::string> command =
				plan.at("test_command").get<std::vector<std::string>>();
			const bool isCall = command.size() == prefix.size() + 3 &&
				std::ranges::equal(
					command | std::views::take(prefix.size()),
					prefix) &&
				(command.at(prefix.size()) == "Debug" ||
					command.at(prefix.size()) == "Release") &&
				command.at(prefix.size() + 1) == "-Filter" &&
				command.back().starts_with("--gtest_filter=");
			EXPECT_TRUE(isCall)
				<< planPath.filename().string()
				<< ": the test_command is not a call to tests/run_suite.ps1 "
				<< "with -Configuration Debug or Release and -Filter --gtest_filter=...";
		}
	}

} // namespace CppRL
