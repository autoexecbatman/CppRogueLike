#include <algorithm>
#include <cassert>
#include <cctype>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "Ai.h"
#include "Alignment.h"
#include "Attitude.h"
#include "Colors.h"
#include "CorpseEdibility.h"
#include "CreatureSize.h"
#include "DamageInfo.h"
#include "DataFileText.h"
#include "DiceExpr.h"
#include "EquipmentSlot.h"
#include "IntelligenceRating.h"
#include "MonsterHitDice.h"
#include "MonsterPoison.h"
#include "MonsterRegistry.h"
#include "MonsterStrength.h"
#include "Paths.h"
#include "SafeFile.h"
#include "SpellRegistry.h"
#include "Spellcasting.h"
#include "TileRefJson.h"

namespace CppRL
{

	namespace
	{

		// ---------------------------------------------------------------------
		// Key <-> MonsterId mappings
		// ---------------------------------------------------------------------
		std::string_view monster_key(MonsterId id)
		{
			switch (id)
			{
			case MonsterId::GOBLIN:
			{
				return "goblin";
			}
			case MonsterId::ORC:
			{
				return "orc";
			}
			case MonsterId::TROLL:
			{
				return "troll";
			}
			case MonsterId::DRAGON:
			{
				return "dragon";
			}
			case MonsterId::ARCHER:
			{
				return "archer";
			}
			case MonsterId::MAGE:
			{
				return "mage";
			}
			case MonsterId::WOLF:
			{
				return "wolf";
			}
			case MonsterId::FIRE_WOLF:
			{
				return "fire_wolf";
			}
			case MonsterId::ICE_WOLF:
			{
				return "ice_wolf";
			}
			case MonsterId::BAT:
			{
				return "bat";
			}
			case MonsterId::KOBOLD:
			{
				return "kobold";
			}
			case MonsterId::MIMIC:
			{
				return "mimic";
			}
			case MonsterId::SHOPKEEPER:
			{
				return "shopkeeper";
			}
			case MonsterId::SPIDER_SMALL:
			{
				return "spider_small";
			}
			case MonsterId::SPIDER_GIANT:
			{
				return "spider_giant";
			}
			case MonsterId::SPIDER_WEAVER:
			{
				return "spider_weaver";
			}
			}
			return "unknown";
		}

		// Standard monsters in declaration order (used for load/save
		// iteration).
		constexpr MonsterId STANDARD_IDS[] = {
			MonsterId::GOBLIN,
			MonsterId::ORC,
			MonsterId::TROLL,
			MonsterId::DRAGON,
			MonsterId::ARCHER,
			MonsterId::MAGE,
			MonsterId::WOLF,
			MonsterId::FIRE_WOLF,
			MonsterId::ICE_WOLF,
			MonsterId::BAT,
			MonsterId::KOBOLD,
			MonsterId::MIMIC,
			MonsterId::SHOPKEEPER,
			MonsterId::SPIDER_SMALL,
			MonsterId::SPIDER_GIANT,
			MonsterId::SPIDER_WEAVER,
		};

		// ---------------------------------------------------------------------
		// JSON helpers
		// ---------------------------------------------------------------------
		// The dice are the record; the range is theirs to derive, so a file
		// cannot carry a minimum its dice never roll.
		DamageInfo parse_damage(const nlohmann::json& record)
		{
			return DamageInfo{
				record.at("display").get<std::string>(),
				parse_damage_type(record.at("type").get<std::string>()),
			};
		}

		// A record's hit dice: the die, the bonus added once to the total, and
		// each count with the experience it is worth. Throws on an authoring
		// error: no count, a gap or a fall between counts, a count below 1,
		// negative experience, a die of no sides.
		//
		// Example:
		//   parse_hit_dice({
		//       { "sides", 8 },
		//       { "bonus", 0 },
		//       { "counts", { { { "count", 9 }, { "xp", 2000 } } } } });
		//   // -> { 8, 0, { { 9, 2000 } } }
		//   parse_hit_dice({
		//       { "sides", 8 },
		//       { "bonus", 0 },
		//       { "counts", nlohmann::json::array() } });
		//   // throws std::runtime_error
		MonsterHitDice parse_hit_dice(const nlohmann::json& record)
		{
			MonsterHitDice hitDice{
				record.at("sides").get<int>(),
				record.at("bonus").get<int>(),
				{},
			};
			for (const nlohmann::json& entry : record.at("counts"))
			{
				hitDice.counts.push_back(
					HitDiceCount{
						entry.at("count").get<int>(),
						entry.at("xp").get<int>(),
					});
			}
			if (!is_valid_monster_hit_dice(hitDice))
			{
				throw std::runtime_error(
					"MonsterRegistry -- invalid hit dice: they need a die of at least one side, "
					"and counts from 1 up, each one more than the last, worth no negative experience");
			}
			return hitDice;
		}

		// The inverse of parse_hit_dice.
		//
		// Example:
		//   encode_hit_dice(MonsterHitDice{ 8, 2, { { 2, 270 } } });
		//   // -> { "sides": 8, "bonus": 2,
		//   //      "counts": [ { "count": 2, "xp": 270 } ] }
		nlohmann::json encode_hit_dice(const MonsterHitDice& hitDice)
		{
			nlohmann::json counts = nlohmann::json::array();
			for (const HitDiceCount& entry : hitDice.counts)
			{
				counts.push_back(
					{ { "count", entry.count }, { "xp", entry.xp } });
			}
			return nlohmann::json{
				{ "sides", hitDice.sides },
				{ "bonus", hitDice.bonus },
				{ "counts", counts },
			};
		}

		// A record's Strength: null when it is rolled by size, otherwise the
		// score and percentile. Throws on an authoring error, naming what was
		// wrong: a score with no row in strength.json, or a percentile on
		// anything but an 18.
		//
		// Example:
		//   parse_strength(nullptr); // -> std::nullopt
		//   parse_strength({ { "score", 18 }, { "exceptional", 76 } });
		//   // -> MonsterStrength{ 18, 76 }
		//   parse_strength({ { "score", 17 }, { "exceptional", 50 } });
		//   // throws std::runtime_error
		std::optional<MonsterStrength> parse_strength(
			const nlohmann::json& record)
		{
			if (record.is_null())
			{
				return std::nullopt;
			}
			const MonsterStrength strength{
				record.at("score").get<int>(),
				record.at("exceptional").get<int>(),
			};
			if (!is_valid_monster_strength(strength))
			{
				throw std::runtime_error(
					std::format(
						"MonsterRegistry -- invalid Strength {}/{}: the score runs {} to {}, and a percentile from 1 to {} rides only on an 18",
						strength.score,
						strength.exceptional,
						MONSTER_STRENGTH_SCORE_MINIMUM,
						MONSTER_STRENGTH_SCORE_MAXIMUM,
						MONSTER_STRENGTH_EXCEPTIONAL_MAXIMUM));
			}
			return strength;
		}

		// The inverse of parse_strength: null for none.
		//
		// Example:
		//   encode_strength(std::nullopt); // -> null
		//   encode_strength(MonsterStrength{ 19, 0 });
		//   // -> { "score": 19, "exceptional": 0 }
		nlohmann::json encode_strength(
			const std::optional<MonsterStrength>& strength)
		{
			if (!strength.has_value())
			{
				return nullptr;
			}
			return nlohmann::json{
				{ "score", strength->score },
				{ "exceptional", strength->exceptional },
			};
		}

		// One of a poison's whole numbers. A fraction is refused, since reading
		// it as an int would drop its part after the point.
		//
		// Example:
		//   poison_number({ { "amount", 1 } }, "amount");     // -> 1
		//   poison_number({ { "amount", 1.5 } }, "amount");   // throws
		int poison_number(const nlohmann::json& record, const char* field)
		{
			const nlohmann::json& value = record.at(field);
			if (!value.is_number_integer())
			{
				throw std::runtime_error(
					std::format(
						"MonsterRegistry -- a poison's {} is {}, which is not a whole number",
						field,
						value.dump()));
			}
			return value.get<int>();
		}

		// A poison's penalty: null for one that leaves none.
		//
		// Example:
		//   parse_poison_penalty(nullptr);   // -> std::nullopt
		//   parse_poison_penalty({ { "amount", 1 }, { "rounds", "1d4+1" } });
		//   // -> PoisonPenalty{ 1, { 1, 4, 1 } }
		std::optional<PoisonPenalty> parse_poison_penalty(
			const nlohmann::json& record)
		{
			if (record.is_null())
			{
				return std::nullopt;
			}
			return PoisonPenalty{
				poison_number(record, "amount"),
				parse_dice_expression(record.at("rounds").get<std::string>()),
			};
		}

		// A record's poison: null for a monster whose blow carries none. Throws
		// on one the game cannot inject.
		//
		// Example:
		//   parse_poison(nullptr);   // -> std::nullopt
		//   // the huge spider's: save_bonus 1, deadly false, onset_rounds 15,
		//   // hit_points_lost 15, penalty null
		//   // -> MonsterPoison{ 1, false, 15, 15, std::nullopt }
		//   // the same with onset_rounds 0 -> throws std::runtime_error
		std::optional<MonsterPoison> parse_poison(const nlohmann::json& record)
		{
			if (record.is_null())
			{
				return std::nullopt;
			}
			const MonsterPoison poison{
				.saveBonus = poison_number(record, "save_bonus"),
				.isDeadly = record.at("deadly").get<bool>(),
				.onsetRounds = poison_number(record, "onset_rounds"),
				.hitPointsLost = poison_number(record, "hit_points_lost"),
				.penalty = parse_poison_penalty(record.at("penalty")),
			};
			if (!is_valid_monster_poison(poison))
			{
				throw std::runtime_error(
					std::format(
						"MonsterRegistry -- the poison {} cannot be injected: see MonsterPoison.h for its ranges",
						record.dump()));
			}
			return poison;
		}

		// The inverse of parse_poison: null for none.
		//
		// Example:
		//   encode_poison(std::nullopt);   // -> null
		//   encode_poison(MonsterPoison{ 0, true, 0, 0, std::nullopt });
		//   // -> { "save_bonus": 0, "deadly": true, "onset_rounds": 0,
		//   //      "hit_points_lost": 0, "penalty": null }
		nlohmann::json encode_poison(const std::optional<MonsterPoison>& poison)
		{
			if (!poison.has_value())
			{
				return nullptr;
			}
			nlohmann::json penalty = nullptr;
			if (poison->penalty.has_value())
			{
				penalty = nlohmann::json{
					{ "amount", poison->penalty->amount },
					{ "rounds", to_text(poison->penalty->rounds) },
				};
			}
			return nlohmann::json{
				{ "save_bonus", poison->saveBonus },
				{ "deadly", poison->isDeadly },
				{ "onset_rounds", poison->onsetRounds },
				{ "hit_points_lost", poison->hitPointsLost },
				{ "penalty", penalty },
			};
		}

		nlohmann::json encode_damage(const DamageInfo& damage)
		{
			return nlohmann::json{
				{ "display", damage.displayRoll },
				{ "type", damage_type_name(damage.damageType) },
			};
		}

		// Reads the slots a creature starts filled. An unknown slot name or a
		// missing field throws, so a typo fails at load rather than leaving a
		// monster unarmed.
		std::vector<MonsterParams::StartingItem> parse_equipment(
			const nlohmann::json& entries)
		{
			std::vector<MonsterParams::StartingItem> equipment;
			equipment.reserve(entries.size());

			for (const nlohmann::json& entry : entries)
			{
				MonsterParams::StartingItem carried;
				carried.itemKey = entry.at("item").get<std::string>();
				carried.slot =
					parse_equipment_slot(entry.at("slot").get<std::string>());
				equipment.push_back(std::move(carried));
			}

			return equipment;
		}

		nlohmann::json encode_equipment(
			const std::vector<MonsterParams::StartingItem>& equipment)
		{
			nlohmann::json entries = nlohmann::json::array();

			for (const MonsterParams::StartingItem& carried : equipment)
			{
				entries.push_back(
					nlohmann::json{
						{ "item", carried.itemKey },
						{ "slot", encode_equipment_slot(carried.slot) },
					});
			}

			return entries;
		}

		// A record's training: null for a monster that memorizes nothing,
		// otherwise the caster class and level it memorizes at. A level below 1
		// is an authoring error and throws.
		//
		// Example:
		//   parse_training(nullptr);
		//   // -> std::nullopt
		//   parse_training(
		//       { { "caster_class", "wizard" }, { "caster_level", 18 } });
		//   // -> { WIZARD, 18 }
		//   parse_training(
		//       { { "caster_class", "none" }, { "caster_level", 1 } });
		//   // throws std::runtime_error
		std::optional<SpellcasterTraining> parse_training(
			const nlohmann::json& record)
		{
			if (record.is_null())
			{
				return std::nullopt;
			}
			const SpellcasterTraining training{
				parse_caster_class(
					record.at("caster_class").get<std::string>()),
				record.at("caster_level").get<int>()
			};
			if (training.casterLevel < 1)
			{
				throw std::runtime_error(
					std::format(
						"MonsterRegistry -- a caster level of {}; a caster is at least 1st level",
						training.casterLevel));
			}
			return training;
		}

		// The inverse of parse_training: null for none.
		//
		// Example:
		//   encode_training(SpellcasterTraining{ CasterClass::WIZARD, 1 });
		//   // -> { "caster_class": "wizard", "caster_level": 1 }
		nlohmann::json encode_training(
			const std::optional<SpellcasterTraining>& training)
		{
			if (!training.has_value())
			{
				return nullptr;
			}
			nlohmann::json record;
			record["caster_class"] = encode_caster_class(training->casterClass);
			record["caster_level"] = training->casterLevel;
			return record;
		}

		// A record's innate powers, each a spell key and its frequency, ready
		// at spawn. An unknown frequency throws; the spell keys are checked by
		// refuse_unknown_spells, once spells load.
		//
		// Example:
		//   parse_innate_powers(
		//       { { { "spell", "fireball" }, { "frequency", "at_will" } } });
		//   // -> { { "fireball", AT_WILL, 0 } }
		std::vector<InnatePower> parse_innate_powers(
			const nlohmann::json& entries)
		{
			std::vector<InnatePower> powers;
			for (const nlohmann::json& entry : entries)
			{
				powers.push_back(
					InnatePower{
						entry.at("spell").get<std::string>(),
						parse_power_frequency(
							entry.at("frequency").get<std::string>()),
						0,
					});
			}
			return powers;
		}

		// The inverse of parse_innate_powers. A record holds no clock, so
		// readyAgainAt is not written.
		nlohmann::json encode_innate_powers(
			const std::vector<InnatePower>& powers)
		{
			nlohmann::json entries = nlohmann::json::array();
			for (const InnatePower& power : powers)
			{
				entries.push_back(
					nlohmann::json{
						{ "spell", power.spell },
						{
							"frequency",
							encode_power_frequency(power.frequency),
						},
					});
			}
			return entries;
		}

		// The name messages and menus show. A record without one is refused,
		// and the refusal says whose is missing.
		//
		// Example, the fire wolf's record and an empty one:
		//   parse_name("fire_wolf", record);   // -> "fire wolf"
		//   parse_name("fire_wolf", nlohmann::json::object());
		//   // throws: MonsterRegistry::load -- the monster 'fire_wolf' has no
		//   // name
		std::string parse_name(
			std::string_view key,
			const nlohmann::json& entry)
		{
			if (!entry.contains("name") ||
				entry.at("name").get<std::string>().empty())
			{
				throw std::runtime_error(
					std::format(
						"MonsterRegistry::load -- the monster '{}' has no name",
						key));
			}
			return entry.at("name").get<std::string>();
		}

		// The monster a record describes. Throws when a field is missing or
		// holds what no monster can have.
		//
		// Example, the goblin's record from monsters.json:
		//   parse_full_params("goblin", record).thaco;   // -> 20
		MonsterParams parse_full_params(
			std::string_view key,
			const nlohmann::json& entry)
		{
			MonsterParams params;
			params.name = parse_name(key, entry);
			params.symbol = TileRefJson::parse_tile(entry.at("tile"));
			params.color =
				parse_color_pair(entry.at("color").get<std::string>());
			params.corpseName = entry.at("corpse").get<std::string>();
			params.hitDice = parse_hit_dice(entry.at("hit_dice"));
			params.thaco = entry.at("thaco").get<int>();
			params.ac = entry.at("ac").get<int>();
			params.dr = entry.at("dr").get<int>();
			params.morale = entry.at("morale").get<int>();
			// Optional by design: entries authored before turning existed are
			// living.
			params.undead = entry.value("undead", false);
			// Required: a missing alignment is an unfinished record rather than
			// a monster with no side.
			params.ethics =
				Alignment::parse_ethics(entry.at("ethics").get<std::string>());
			params.morality = Alignment::parse_morality(
				entry.at("morality").get<std::string>());
			params.corpseWeight = entry.at("corpse_weight").get<int>();
			params.corpseNutrition = entry.at("corpse_nutrition").get<int>();
			params.corpseTaste = entry.at("corpse_taste").get<std::string>();
			params.corpseEdibility = corpse_edibility_from_record(
				entry.at("corpse_edible").get<bool>());
			// Required: the ability scores are read by the monster's size.
			params.size =
				parse_creature_size(entry.at("size").get<std::string>());
			// Required for the same reason: Intelligence, Wisdom and Charisma
			// are read by it.
			params.intelligence = parse_intelligence_rating(
				entry.at("intelligence").get<std::string>());
			// Required: null is a monster whose Strength is rolled by size,
			// which a missing key is not.
			params.strength = parse_strength(entry.at("strength"));
			params.naturalAttack =
				entry.at("natural_attack").get<std::string>();
			params.equipment = parse_equipment(entry.at("equipment"));
			// Required and named: the body decides the slots and whether the
			// creature has hands, so an empty one is an unfinished record
			// rather than a creature with no body.
			params.bodyPlanName = entry.at("body").get<std::string>();
			if (params.bodyPlanName.empty())
			{
				throw std::runtime_error(
					"MonsterRegistry -- a monster names no body; use \"beast\" for one that wears nothing");
			}
			params.damage = parse_damage(entry.at("damage"));
			params.poison = parse_poison(entry.at("poison"));
			// Named by the Ai's save name; a Confused Ai wraps another and is
			// never authored.
			params.aiType = parse_ai_type(entry.at("ai").get<std::string>());
			if (!is_authorable_ai_type(params.aiType))
			{
				throw std::runtime_error(
					std::format(
						"MonsterRegistry -- a monster's ai '{}' is not one a record may name",
						encode_ai_type(params.aiType)));
			}
			params.canSwim = entry.at("can_swim").get<bool>();
			params.canFly = entry.at("can_fly").get<bool>();
			params.walksWebs = entry.at("walks_webs").get<bool>();
			params.attitude =
				parse_attitude(entry.at("attitude").get<std::string>());
			params.displaceable = entry.at("displaceable").get<bool>();
			// Required: null and an empty list are a monster that casts
			// nothing, which a missing key is not.
			params.spellcasterTraining =
				parse_training(entry.at("spellcasting"));
			params.innatePowers =
				parse_innate_powers(entry.at("innate_powers"));
			params.baseWeight = entry.at("weight").get<int>();
			params.levelMinimum = entry.at("depth_min").get<int>();
			params.levelMaximum = entry.at("depth_max").get<int>();
			params.levelScaling = entry.at("depth_scale").get<float>();
			return params;
		}

		nlohmann::json encode_full_params(const MonsterParams& params)
		{
			return nlohmann::json{
				{ "tile", TileRefJson::encode_tile(params.symbol) },
				{ "color", color_pair_name(params.color) },
				{ "name", params.name },
				{ "corpse", params.corpseName },
				{ "hit_dice", encode_hit_dice(params.hitDice) },
				{ "thaco", params.thaco },
				{ "ac", params.ac },
				{ "dr", params.dr },
				{ "morale", params.morale },
				{ "undead", params.undead },
				{ "ethics", encode_ethics(params.ethics) },
				{ "morality", encode_morality(params.morality) },
				{ "corpse_weight", params.corpseWeight },
				{ "corpse_nutrition", params.corpseNutrition },
				{ "corpse_taste", params.corpseTaste },
				{ "corpse_edible", is_corpse_edible(params.corpseEdibility) },
				{ "size", encode_creature_size(params.size) },
				{
					"intelligence",
					encode_intelligence_rating(params.intelligence),
				},
				{ "strength", encode_strength(params.strength) },
				{ "natural_attack", params.naturalAttack },
				{ "equipment", encode_equipment(params.equipment) },
				{ "body", params.bodyPlanName },
				{ "damage", encode_damage(params.damage) },
				{ "poison", encode_poison(params.poison) },
				{ "ai", encode_ai_type(params.aiType) },
				{ "can_swim", params.canSwim },
				{ "can_fly", params.canFly },
				{ "walks_webs", params.walksWebs },
				{ "attitude", encode_attitude(params.attitude) },
				{ "displaceable", params.displaceable },
				{ "spellcasting", encode_training(params.spellcasterTraining) },
				{ "innate_powers", encode_innate_powers(params.innatePowers) },
				{ "weight", params.baseWeight },
				{ "depth_min", params.levelMinimum },
				{ "depth_max", params.levelMaximum },
				{ "depth_scale", params.levelScaling },
			};
		}

		// ---------------------------------------------------------------------
		// String-key helpers
		// ---------------------------------------------------------------------
		std::optional<MonsterId> key_to_standard_id(std::string_view key)
		{
			for (MonsterId id : STANDARD_IDS)
			{
				if (monster_key(id) == key)
				{
					return id;
				}
			}

			return std::nullopt;
		}

		std::string normalize_key(std::string_view name)
		{
			std::string key;
			key.reserve(name.size());
			for (const char character : name)
			{
				if (std::isspace(static_cast<unsigned char>(character)))
				{
					key += '_';
				}
				else
				{
					key += static_cast<char>(
						std::tolower(static_cast<unsigned char>(character)));
				}
			}

			return key;
		}

	} // anonymous namespace

	// -------------------------------------------------------------------------

	void MonsterRegistry::load(std::string_view path)
	{
		const auto resolved = Paths::resolve(path);
		std::ifstream file(resolved);
		if (!file.is_open())
		{
			throw std::runtime_error(
				std::format(
					"MonsterRegistry::load -- cannot open '{}'",
					resolved.string()));
		}

		const nlohmann::json root = nlohmann::json::parse(file);

		standardMonsters.clear();
		customMonsters.clear();

		// Collect known builtin keys for custom detection
		std::set<std::string> knownKeys;
		for (MonsterId id : STANDARD_IDS)
		{
			knownKeys.insert(std::string{ monster_key(id) });
		}

		// Standard monsters: entry has "hit_dice" field.
		for (MonsterId id : STANDARD_IDS)
		{
			const std::string key{ monster_key(id) };
			if (!root.contains(key))
			{
				throw std::runtime_error(
					std::format(
						"MonsterRegistry::load -- missing entry '{}'",
						key));
			}
			standardMonsters[id] = parse_full_params(key, root.at(key));
		}

		// Custom monsters: any remaining JSON entry with a "hit_dice" field
		for (const auto& [key, entry] : root.items())
		{
			if (knownKeys.contains(key))
			{
				continue;
			}

			if (!entry.contains("hit_dice"))
			{
				continue;
			}

			customMonsters[key] = parse_full_params(key, entry);
		}
	}

	void MonsterRegistry::refuse_unknown_spells(
		const SpellRegistry& spells) const
	{
		const std::vector<std::string> spellKeys = spells.get_all_keys();
		for (const std::string& key : get_all_keys())
		{
			for (const InnatePower& power : get_params(key).innatePowers)
			{
				if (std::ranges::find(spellKeys, power.spell) ==
					spellKeys.end())
				{
					throw std::runtime_error(
						std::format(
							"MonsterRegistry -- {} has an innate power naming the unknown spell '{}'",
							key,
							power.spell));
				}
			}
		}
	}

	std::optional<std::string> MonsterRegistry::monster_naming_spell(
		std::string_view spell) const
	{
		for (const std::string& key : get_all_keys())
		{
			if (std::ranges::contains(
					get_params(key).innatePowers,
					spell,
					&InnatePower::spell))
			{
				return key;
			}
		}
		return std::nullopt;
	}

	void MonsterRegistry::save(std::string_view path) const
	{
		const auto resolved = Paths::resolve(path);
		std::filesystem::create_directories(resolved.parent_path());

		nlohmann::json root = nlohmann::json::object();

		for (MonsterId id : STANDARD_IDS)
		{
			if (standardMonsters.contains(id))
			{
				root[std::string{ monster_key(id) }] =
					encode_full_params(standardMonsters.at(id));
			}
		}

		for (const auto& [key, params] : customMonsters)
		{
			root[key] = encode_full_params(params);
		}

		replace_file(
			resolved,
			data_file_text(root, 2),
			"MonsterRegistry::save");
	}

	const std::unordered_map<MonsterId, MonsterParams>& MonsterRegistry::
		get_standard_monsters() const
	{
		return standardMonsters;
	}

	std::string_view MonsterRegistry::key_of(MonsterId id)
	{
		return monster_key(id);
	}

	TileRef MonsterRegistry::get_tile(MonsterId id) const
	{
		if (standardMonsters.contains(id))
		{
			return standardMonsters.at(id).symbol;
		}

		return TileRef{};
	}

	void MonsterRegistry::set_tile(MonsterId id, TileRef tile)
	{
		if (standardMonsters.contains(id))
		{
			standardMonsters.at(id).symbol = tile;
		}
	}

	std::vector<std::string> MonsterRegistry::get_all_keys() const
	{
		std::vector<std::string> keys;
		keys.reserve(std::size(STANDARD_IDS) + customMonsters.size());
		for (MonsterId id : STANDARD_IDS)
		{
			keys.push_back(std::string{ monster_key(id) });
		}
		for (const auto& [key, _] : customMonsters)
		{
			keys.push_back(key);
		}

		return keys;
	}

	const MonsterParams& MonsterRegistry::get_params(std::string_view key) const
	{
		if (const std::optional<MonsterId> id = key_to_standard_id(key))
		{
			if (!standardMonsters.contains(*id))
			{
				throw std::out_of_range(
					std::format(
						"MonsterRegistry::get_params -- '{}' not in registry",
						key));
			}

			return standardMonsters.at(*id);
		}

		if (customMonsters.contains(key))
		{
			return customMonsters.at(std::string{ key });
		}

		throw std::out_of_range(
			std::format(
				"MonsterRegistry::get_params -- unknown key '{}'",
				key));
	}

	void MonsterRegistry::set_params(
		std::string_view key,
		const MonsterParams& params)
	{
		if (const std::optional<MonsterId> id = key_to_standard_id(key))
		{
			standardMonsters[*id] = params;
			return;
		}

		if (customMonsters.contains(key))
		{
			customMonsters.at(std::string{ key }) = params;
			return;
		}

		throw std::out_of_range(
			std::format(
				"MonsterRegistry::set_params -- unknown key '{}'",
				key));
	}

	TileRef MonsterRegistry::get_tile(std::string_view key) const
	{
		if (const std::optional<MonsterId> id = key_to_standard_id(key))
		{
			return get_tile(*id);
		}

		if (customMonsters.contains(key))
		{
			return customMonsters.at(std::string{ key }).symbol;
		}

		return TileRef{};
	}

	void MonsterRegistry::set_tile(std::string_view key, TileRef tile)
	{
		if (const std::optional<MonsterId> id = key_to_standard_id(key))
		{
			set_tile(*id, tile);
			return;
		}

		if (customMonsters.contains(key))
		{
			customMonsters.at(std::string{ key }).symbol = tile;
			return;
		}

		throw std::out_of_range(
			std::format("MonsterRegistry::set_tile -- unknown key '{}'", key));
	}

	std::string MonsterRegistry::add_custom(MonsterParams params)
	{
		assert(
			!params.name.empty() &&
			"MonsterRegistry::add_custom: a monster without a name");

		auto is_taken = [this](std::string_view key) -> bool
		{
			return key_to_standard_id(key).has_value() ||
				customMonsters.contains(key);
		};

		const std::string base = normalize_key(params.name);
		std::string key = base;
		if (is_taken(key))
		{
			for (int suffix = 2;; ++suffix)
			{
				key = std::format("{}_{}", base, suffix);
				if (!is_taken(key))
				{
					break;
				}
			}
		}
		customMonsters[key] = std::move(params);

		return key;
	}

	void MonsterRegistry::remove_custom(std::string_view key)
	{
		if (key_to_standard_id(key))
		{
			throw std::invalid_argument(
				std::format(
					"MonsterRegistry::remove_custom -- '{}' is a built-in monster and cannot be removed",
					key));
		}

		if (!customMonsters.erase(std::string{ key }))
		{
			throw std::out_of_range(
				std::format(
					"MonsterRegistry::remove_custom -- unknown key '{}'",
					key));
		}
	}

	bool MonsterRegistry::is_builtin(std::string_view key) const
	{
		return key_to_standard_id(key).has_value();
	}

} // namespace CppRL
