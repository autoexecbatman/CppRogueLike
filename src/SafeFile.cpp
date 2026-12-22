// file: SafeFile.cpp
// Whole-file replacement. Usage is in SafeFile.h.

#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iostream>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "SafeFile.h"

namespace CppRL
{

	std::filesystem::path temporary_beside(const std::filesystem::path& file)
	{
		std::filesystem::path temporary = file;
		temporary += ".tmp";
		return temporary;
	}

	bool write_whole(std::ostream& out, std::string_view text)
	{
		out << text;
		out.flush();
		return out.good();
	}

	void replace_file(
		const std::filesystem::path& file,
		std::string_view text,
		std::string_view writer)
	{
		const std::filesystem::path temporary = temporary_beside(file);
		const auto refuse = [&file, writer](std::string_view cause)
		{
			throw std::runtime_error(
				std::format(
					"{} -- cannot write '{}': {}",
					writer,
					file.string(),
					cause));
		};

		std::ofstream out(temporary);
		if (!out.is_open())
		{
			refuse("its temporary file does not open");
		}
		const bool isWhole = write_whole(out, text);
		out.close();

		// The first failure's cause is the one worth reporting, so a failed
		// clean-up is ignored.
		std::error_code ignored;
		if (!isWhole || out.fail())
		{
			std::filesystem::remove(temporary, ignored);
			refuse("the disk did not take all of it");
		}

		std::error_code swapError;
		std::filesystem::rename(temporary, file, swapError);
		if (swapError)
		{
			std::filesystem::remove(temporary, ignored);
			refuse(swapError.message());
		}
	}

	std::optional<std::string> save_refusal(const std::function<void()>& save)
	{
		try
		{
			save();
		}
		catch (const std::exception& refusal)
		{
			std::clog << std::format("Save refused: {}\n", refusal.what());
			return refusal.what();
		}
		return std::nullopt;
	}

} // namespace CppRL
