#pragma once

// file: SafeFile.h
// Replaces a file on disk so that it is always whole: the new text goes to a
// temporary file beside it, and only a complete temporary takes its place.
// The save game and every data file an editor writes go through here.
//
// Usage:
//   const std::string text = data_file_text(root, 4); // may throw, so first
//   replace_file(resolved, text, "ItemRegistry::save");
//   // the file holds text, and no temporary is left
//   // disk full, file read-only, folder missing:
//   // -> throws std::runtime_error "ItemRegistry::save -- cannot write
//   //    '...items.json': ...", and the file is as it was
//
//   saveError = save_refusal(write_items); // the throw as a reason to show
//   // written -> nullopt

#include <filesystem>
#include <functional>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>

namespace CppRL
{

	// Where replace_file builds the new text: the file's own name with ".tmp"
	// after it, in the same folder, since a rename cannot cross drives.
	//
	// Example:
	//   temporary_beside("saves/game.sav");   // -> "saves/game.sav.tmp"
	[[nodiscard]] std::filesystem::path temporary_beside(
		const std::filesystem::path& file);

	// Writes the text and flushes it, and reports whether all of it arrived.
	//
	// Example:
	//   write_whole(out, "abc");   // -> true, out holds "abc"
	//   write_whole(out, "abc");   // -> false when the disk is full
	[[nodiscard]] bool write_whole(std::ostream& out, std::string_view text);

	// Gives the file this text, creating it when there is none. A failure
	// throws std::runtime_error naming the writer, the file and the cause, and
	// leaves the file as it was with no temporary beside it. The file's folder
	// must exist. Line endings are the platform's.
	//
	// Example:
	//   replace_file("data/content/items.json", text, "ItemRegistry::save");
	//   // file read-only -> throws "ItemRegistry::save -- cannot write
	//   // 'data/content/items.json': ..."
	void replace_file(
		const std::filesystem::path& file,
		std::string_view text,
		std::string_view writer);

	// Runs the save and returns why it was refused, or nothing when it was
	// written. The reason also goes to the log.
	//
	// Example:
	//   save_refusal(write_items);   // -> nullopt
	//   // file read-only -> "ItemRegistry::save -- cannot write ..."
	[[nodiscard]] std::optional<std::string> save_refusal(
		const std::function<void()>& save);

} // namespace CppRL
