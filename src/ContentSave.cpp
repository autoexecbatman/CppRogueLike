// file: ContentSave.cpp
// The checked monster and spell saves. Usage is in ContentSave.h.

#include "ContentSave.h"
#include "MonsterRegistry.h"
#include "Paths.h"
#include "SpellRegistry.h"

namespace CppRL
{

	void save_monsters(const MonsterRegistry& monsters)
	{
		// Checked against the file, which is what the next start reads.
		SpellRegistry savedSpells{};
		savedSpells.load(Paths::SPELLS);
		monsters.refuse_unknown_spells(savedSpells);
		monsters.save(Paths::MONSTERS);
	}

	void save_spells(const SpellRegistry& spells)
	{
		// Checked against the file, which is what the next start reads.
		MonsterRegistry savedMonsters{};
		savedMonsters.load(Paths::MONSTERS);
		savedMonsters.refuse_unknown_spells(spells);
		spells.save(Paths::SPELLS);
	}

} // namespace CppRL
