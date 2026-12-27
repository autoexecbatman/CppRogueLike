#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "EquipmentSlot.h"

namespace CppRL
{

	// file: BodyPlanRegistry.h
	//
	// The body templates creatures are built on, loaded from
	// data/content/body_plans.json.
	//
	// A body plan is the set of slots a creature has at all, which is a
	// different question from what is currently in them. Templates are shared
	// vocabulary: the player and every monster with a human shape are built on
	// "humanoid", so the composition is written once and named many times.
	//
	// A body has only the slots its shape allows. Living snakes leave no room
	// for a helmet, so "serpent_haired" is a humanoid body without the head
	// slot. A body with a hand slot has hands, which is what opens a door;
	// "beast" has no slots.
	//
	// Usage -- giving a creature a body:
	//
	//   BodyPlanRegistry registry;
	//   registry.load("data/content/body_plans.json");
	//   // throws if the file is missing
	//   creature.set_body_plan(registry.get("humanoid"));
	//   registry.get("beast");
	//   // -> empty, wears nothing
	//   registry.get("humaniod");                      // throws, misspelled
	//   registry.get("");
	//   // throws, every body is named
	class BodyPlanRegistry
	{
	private:
		std::unordered_map<std::string, std::vector<EquipmentSlot>> plans{};

	public:
		// Reads every template in the file, replacing whatever was loaded
		// before. An unknown slot name throws, so a typo fails here rather than
		// leaving a creature quietly missing a limb.
		void load(std::string_view path);

		// The slots a template grants. An unknown name throws, the empty name
		// included: a creature that wears nothing is built on "beast".
		[[nodiscard]] const std::vector<EquipmentSlot>& get(
			std::string_view name) const;
	};

} // namespace CppRL
