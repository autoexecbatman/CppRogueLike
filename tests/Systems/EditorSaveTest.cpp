// file: EditorSaveTest.cpp
// The editors never end the program over a save, and never write files the
// next start would refuse. Each test moves into a folder of its own holding a
// copy of the shipped data, so every save lands there and never in data/.
//
// Run it:
//
//     cmake --build build --config Debug --target test_exe
//     build\bin\Debug\test_exe.exe --gtest_filter=EditorSave*

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/ContentEditor.h"
#include "src/ContentSave.h"
#include "src/EditorInput.h"
#include "src/GameContext.h"
#include "src/ItemEditor.h"
#include "src/MonsterEditor.h"
#include "src/MonsterRegistry.h"
#include "src/Paths.h"
#include "src/RecordEditor.h"
#include "src/SafeFile.h"
#include "src/SpellEditor.h"
#include "src/SpellRegistry.h"
#include "src/Spellcasting.h"
#include "tests/mocks/MockGameContext.h"
#include "tests/mocks/TempTestPath.h"

namespace CppRL
{

	namespace
	{

		// A stand-in font: every character is 8 pixels wide.
		int eight_per_character(std::string_view text)
		{
			return static_cast<int>(text.size()) * 8;
		}

		// One frame's input with these keys pressed and these held.
		EditorInput frame(std::set<EditorKey> pressed, std::set<EditorKey> held)
		{
			EditorInput input{};
			input.pressed = std::move(pressed);
			input.held = std::move(held);
			input.screenWidth = 1280;
			input.screenHeight = 2000;
			input.measure = &eight_per_character;
			input.lineHeight = 16;
			return input;
		}

		EditorInput ctrl_s()
		{
			return frame({ EditorKey::SAVE }, { EditorKey::CONTROL });
		}

	} // namespace

	class EditorSaveTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			ctx = mock.to_game_context();
			folderBefore = std::filesystem::current_path();
			const std::filesystem::path shipped =
				Paths::resolve(Paths::ITEMS).parent_path();
			probe = temp_test_path("probe");
			std::filesystem::create_directories(probe / "data" / "content");
			std::filesystem::copy(
				shipped,
				probe / "data" / "content",
				std::filesystem::copy_options::recursive);
			std::filesystem::current_path(probe);
			// Stops before any save unless it would land in the probe.
			ASSERT_TRUE(
				std::filesystem::equivalent(
					Paths::resolve(Paths::ITEMS),
					probe / "data" / "content" / "items.json"));
		}

		void TearDown() override
		{
			std::filesystem::current_path(folderBefore);
			std::filesystem::remove_all(probe);
		}

		// Puts a folder where the file's temporary goes, so it cannot be saved.
		static void block(std::string_view file)
		{
			std::filesystem::create_directories(
				temporary_beside(Paths::resolve(file)));
		}

		static void unblock(std::string_view file)
		{
			std::filesystem::remove(temporary_beside(Paths::resolve(file)));
		}

		// Moves the editor's list to a key.
		template <typename Model>
		void select_record(RecordEditor<Model>& editor, std::string_view key)
		{
			const size_t rows = editor.record_model().keys(ctx).size();
			for (
				size_t step = 0; step < rows && editor.current_key() != key;
				++step)
			{
				editor.handle_input(frame({ EditorKey::DOWN }, {}), ctx);
			}
			ASSERT_EQ(editor.current_key(), key);
		}

		// Moves the field cursor to a field; the list must have the focus.
		template <typename Model>
		void select_field(
			RecordEditor<Model>& editor,
			typename Model::FieldId field)
		{
			editor.handle_input(frame({ EditorKey::TAB }, {}), ctx);
			for (
				size_t step = 0;
				step < Model::FIELDS.size() && editor.current_field() != field;
				++step)
			{
				editor.handle_input(frame({ EditorKey::DOWN }, {}), ctx);
			}
			ASSERT_EQ(editor.current_field(), field);
		}

		// Types text into the selected field and confirms it.
		template <typename Model>
		void type_and_confirm(RecordEditor<Model>& editor, std::string text)
		{
			EditorInput typing = frame({}, {});
			typing.typed = std::move(text);
			editor.handle_input(typing, ctx);
			editor.handle_input(frame({ EditorKey::ENTER }, {}), ctx);
		}

		// Ctrl+S while the file is blocked keeps the editor open with the
		// reason; once it is clear, the next Ctrl+S clears the reason.
		template <typename Model>
		void expect_refused_save_is_shown(std::string_view file)
		{
			RecordEditor<Model> editor{};
			editor.enter(ctx);
			block(file);

			ASSERT_NO_THROW(editor.handle_input(ctrl_s(), ctx));
			EXPECT_TRUE(editor.is_active());
			ASSERT_TRUE(editor.save_error().has_value());
			EXPECT_NE(
				editor.save_error()->find(
					std::filesystem::path(file).filename().string()),
				std::string::npos)
				<< *editor.save_error();

			editor.handle_input(frame({ EditorKey::DOWN }, {}), ctx);
			EXPECT_TRUE(editor.save_error().has_value())
				<< "a key hid a reason that is still true";

			unblock(file);
			editor.handle_input(ctrl_s(), ctx);
			EXPECT_FALSE(editor.save_error().has_value());
		}

		// The two files as the next start reads them.
		static void expect_the_next_start_accepts_the_files()
		{
			SpellRegistry spells{};
			spells.load(Paths::SPELLS);
			MonsterRegistry monsters{};
			monsters.load(Paths::MONSTERS);
			EXPECT_NO_THROW(monsters.refuse_unknown_spells(spells));
		}

		// Gives the goblin an innate power naming this spell.
		void give_the_goblin(std::string spell)
		{
			MonsterParams goblin = ctx.monsterRegistry->get_params("goblin");
			goblin.innatePowers = {
				InnatePower{ std::move(spell), PowerFrequency::AT_WILL, 0 },
			};
			ctx.monsterRegistry->set_params("goblin", goblin);
		}

		std::string add_a_spell()
		{
			SpellDefinition definition{};
			definition.name = "Test Spell";
			definition.level = 1;
			return ctx.spellRegistry->add_custom(std::move(definition));
		}

		[[nodiscard]] bool is_spell_known(std::string_view key) const
		{
			const std::vector<std::string> keys =
				ctx.spellRegistry->get_all_keys();
			return std::ranges::find(keys, key) != keys.end();
		}

		MockGameContext mock{};
		GameContext ctx{};
		std::filesystem::path probe{};
		std::filesystem::path folderBefore{};
	};

	TEST_F(EditorSaveTest, ARefusedItemSaveIsShown)
	{
		expect_refused_save_is_shown<ItemEditorModel>(Paths::ITEMS);
	}

	TEST_F(EditorSaveTest, ARefusedMonsterSaveIsShown)
	{
		expect_refused_save_is_shown<MonsterEditorModel>(Paths::MONSTERS);
	}

	TEST_F(EditorSaveTest, ARefusedSpellSaveIsShown)
	{
		expect_refused_save_is_shown<SpellEditorModel>(Paths::SPELLS);
	}

	// A misspelled innate spell stays open for correction and the goblin keeps
	// its powers; the corrected one is taken, and the saved files start.
	TEST_F(EditorSaveTest, AMisspelledInnateSpellIsRefusedAsItIsTyped)
	{
		using Field = MonsterEditorModel::FieldId;
		MonsterEditor editor{};
		editor.enter(ctx);
		select_record(editor, "goblin");
		select_field(editor, Field::INNATE_SPELL);
		const std::string before =
			editor.record_model().field_value(Field::INNATE_SPELL);

		editor.handle_input(frame({ EditorKey::ENTER }, {}), ctx);
		// The field opens holding what it shows; clear it first.
		for (size_t letter = 0; letter < before.size(); ++letter)
		{
			editor.handle_input(frame({ EditorKey::BACKSPACE }, {}), ctx);
		}
		type_and_confirm(editor, "magic_misile");

		EXPECT_EQ(editor.editor_mode(), EditorMode::EDIT_STRING);
		ASSERT_TRUE(editor.edit_refusal().has_value());
		EXPECT_NE(
			editor.edit_refusal()->find("magic_misile"),
			std::string::npos)
			<< *editor.edit_refusal();
		EXPECT_EQ(
			editor.record_model().field_value(Field::INNATE_SPELL),
			before);

		for (size_t letter = 0; letter < 4; ++letter)
		{
			editor.handle_input(frame({ EditorKey::BACKSPACE }, {}), ctx);
		}
		EXPECT_FALSE(editor.edit_refusal().has_value());
		type_and_confirm(editor, "sile");
		EXPECT_TRUE(editor.edit_refusal().has_value());
		for (size_t letter = 0; letter < 4; ++letter)
		{
			editor.handle_input(frame({ EditorKey::BACKSPACE }, {}), ctx);
		}
		type_and_confirm(editor, "ssile");

		EXPECT_EQ(editor.editor_mode(), EditorMode::NORMAL);
		EXPECT_FALSE(editor.edit_refusal().has_value());
		EXPECT_EQ(
			editor.record_model().field_value(Field::INNATE_SPELL),
			"magic_missile");
		editor.handle_input(ctrl_s(), ctx);
		ASSERT_FALSE(editor.save_error().has_value()) << *editor.save_error();
		expect_the_next_start_accepts_the_files();
	}

	// The goblin is a monster the code knows, and its new name still holds
	// after a restart. An empty name stays open for correction.
	TEST_F(EditorSaveTest, AMonsterKeepsTheNameItIsGiven)
	{
		using Field = MonsterEditorModel::FieldId;
		MonsterEditor editor{};
		editor.enter(ctx);
		select_record(editor, "goblin");
		select_field(editor, Field::NAME);

		editor.handle_input(frame({ EditorKey::ENTER }, {}), ctx);
		// The field opens holding what it shows; clear it first.
		for (
			size_t letter = 0; letter < std::string{ "goblin" }.size();
			++letter)
		{
			editor.handle_input(frame({ EditorKey::BACKSPACE }, {}), ctx);
		}
		editor.handle_input(frame({ EditorKey::ENTER }, {}), ctx);

		ASSERT_EQ(editor.editor_mode(), EditorMode::EDIT_STRING);
		EXPECT_TRUE(editor.edit_refusal().has_value());
		EXPECT_EQ(editor.record_model().field_value(Field::NAME), "goblin");

		type_and_confirm(editor, "cave goblin");
		EXPECT_EQ(editor.editor_mode(), EditorMode::NORMAL);
		editor.handle_input(ctrl_s(), ctx);
		ASSERT_FALSE(editor.save_error().has_value()) << *editor.save_error();

		MonsterRegistry nextStart{};
		nextStart.load(Paths::MONSTERS);
		EXPECT_EQ(nextStart.get_params("goblin").name, "cave goblin");
	}

	// Any name but an empty one is taken, and an empty spell removes the power.
	TEST_F(EditorSaveTest, OtherTextAndAnEmptySpellAreTaken)
	{
		using Field = MonsterEditorModel::FieldId;
		const MonsterEditorModel model{};
		EXPECT_FALSE(
			model.text_refusal(ctx, Field::NAME, "Grubnak").has_value());
		EXPECT_FALSE(
			model.text_refusal(ctx, Field::INNATE_SPELL, "").has_value());
		EXPECT_TRUE(model.text_refusal(ctx, Field::INNATE_SPELL, "Grubnak")
				.has_value());
	}

	TEST_F(EditorSaveTest, ASpellAMonsterUsesCannotBeDeleted)
	{
		const std::string spell = add_a_spell();
		give_the_goblin(spell);
		SpellEditor editor{};
		editor.enter(ctx);
		select_record(editor, spell);

		editor.handle_input(frame({ EditorKey::REMOVE }, {}), ctx);

		EXPECT_TRUE(is_spell_known(spell));
		ASSERT_TRUE(editor.edit_refusal().has_value());
		EXPECT_NE(editor.edit_refusal()->find("goblin"), std::string::npos)
			<< *editor.edit_refusal();

		give_the_goblin("magic_missile");
		editor.handle_input(frame({ EditorKey::REMOVE }, {}), ctx);
		EXPECT_FALSE(is_spell_known(spell));
		EXPECT_FALSE(editor.edit_refusal().has_value());
	}

	// The spell exists in the running game and not yet in spells.json.
	TEST_F(EditorSaveTest, AMonsterNamingAnUnsavedSpellWaitsForTheSpell)
	{
		const std::string spell = add_a_spell();
		give_the_goblin(spell);

		EXPECT_THROW(save_monsters(*ctx.monsterRegistry), std::runtime_error);
		expect_the_next_start_accepts_the_files();

		save_spells(*ctx.spellRegistry);
		EXPECT_NO_THROW(save_monsters(*ctx.monsterRegistry));
		expect_the_next_start_accepts_the_files();
	}

	// The goblin no longer names the spell in the running game, and still does
	// in monsters.json.
	TEST_F(EditorSaveTest, ASpellASavedMonsterNamesStaysInTheFile)
	{
		const std::string spell = add_a_spell();
		give_the_goblin(spell);
		save_spells(*ctx.spellRegistry);
		save_monsters(*ctx.monsterRegistry);
		give_the_goblin("magic_missile");
		ctx.spellRegistry->remove_custom(spell);

		EXPECT_THROW(save_spells(*ctx.spellRegistry), std::runtime_error);
		expect_the_next_start_accepts_the_files();

		save_monsters(*ctx.monsterRegistry);
		EXPECT_NO_THROW(save_spells(*ctx.spellRegistry));
		expect_the_next_start_accepts_the_files();
	}

	// Closing the content editor saves. A refused save holds it open once, so
	// the reason is read, and never traps the user in it.
	TEST_F(EditorSaveTest, TheContentEditorStaysOpenOnceWithTheReason)
	{
		ContentEditor editor{};
		const auto toggle = [&]()
		{
			editor.toggle(
				*ctx.contentRegistry,
				*ctx.monsterRegistry,
				*ctx.itemRegistry);
		};
		toggle();
		ASSERT_TRUE(editor.is_active());
		block(Paths::MONSTERS);

		ASSERT_NO_THROW(toggle());
		EXPECT_TRUE(editor.is_active());
		ASSERT_TRUE(editor.save_error().has_value());
		EXPECT_NE(editor.save_error()->find("monsters.json"), std::string::npos)
			<< *editor.save_error();

		toggle();
		EXPECT_FALSE(editor.is_active());
		EXPECT_FALSE(editor.save_error().has_value());

		unblock(Paths::MONSTERS);
		toggle();
		toggle();
		EXPECT_FALSE(editor.is_active()) << "a save that worked held it open";
	}

} // namespace CppRL
