#pragma once

// file: ContentSave.h
// Saves the monsters and the spells so that the next start accepts them. A
// monster's innate power names a spell by key, the two sit in separate files,
// and the start refuses a name that spells.json does not hold.
//
// Usage, in an editor:
//   save_monsters(monsters);
//   // monsters.json is written, or a std::runtime_error says which monster
//   // names which missing spell and the file is as it was
//   save_spells(spells);   // the spell editor's half, refused the same way

namespace CppRL
{

	class MonsterRegistry;
	class SpellRegistry;

	// Writes monsters.json. Throws std::runtime_error, writing nothing, when a
	// monster names a spell that spells.json does not hold, because the start
	// reads both files and refuses that.
	//
	// Example:
	//   save_monsters(monsters);
	//   // a goblin names a spell not saved yet -> throws
	//   // "... goblin has an innate power naming the unknown spell '...'"
	void save_monsters(const MonsterRegistry& monsters);

	// Writes spells.json. Throws std::runtime_error, writing nothing, when a
	// monster in monsters.json names a spell these no longer hold.
	//
	// Example:
	//   save_spells(spells);
	//   // monsters.json names a spell deleted here -> throws, as above
	void save_spells(const SpellRegistry& spells);

} // namespace CppRL
