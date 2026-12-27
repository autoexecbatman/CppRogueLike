#include <algorithm>
#include <cassert>
#include <string>

#include "Actor.h"
#include "Colors.h"
#include "Creature.h"
#include "GameContext.h"
#include "MagicalItemEffects.h"
#include "Map.h"
#include "MessageSystem.h"
#include "TileConfig.h" // for TileConfig type used in ctor
#include "TileFeature.h"
#include "Vector2D.h"
#include "Web.h"
#include "Wording.h"

namespace CppRL
{

	namespace
	{
		// Says one line about a creature entering a web, and only when isSeen
		// is true: playerLine when the creature is the player, watcherLine
		// otherwise.
		//
		// Example, the player watching a rat walk in:
		//   narrate(
		//       isSeen,
		//       rat,
		//       ctx,
		//       color,
		//       "You are caught!",
		//       "The rat is caught!");
		//   // says "The rat is caught!"
		void narrate(
			bool isSeen,
			const Creature& creature,
			GameContext& ctx,
			ColorPairId color,
			const std::string& playerLine,
			const std::string& watcherLine)
		{
			if (isSeen)
			{
				ctx.messageSystem->message(
					color,
					creature.is_player() ? playerLine : watcherLine,
					MessageCompletion::FINISHED);
			}
		}
	} // namespace

	Web::Web(Vector2D position, int strength, const TileConfig& tileConfig) :
		SpellTile(
			position,
			ActorData{
				tileConfig.get("TILE_WEB"),
				"spider web",
				ColorPairId::WHITE_BLACK,
			}),
		webStrength(strength)
	{
		// Webs don't block movement but do have their effect when passed
		// through Note that webs don't have the BLOCKS state
	}

	// Apply web effect when a creature tries to pass through
	EntryResult Web::on_creature_enter(Creature& creature, GameContext& ctx)
	{
		assert(ctx.map && "Web::on_creature_enter: called without a map");
		assert(ctx.dice && "Web::on_creature_enter: called without dice");

		// Spiders and their kin move across webs freely.
		if (creature.has_state(ActorState::CAN_WALK_WEBS))
		{
			return EntryResult::UNAFFECTED;
		}

		// Said to the player about the player, about a monster only when the
		// player sees it.
		const bool isSeen =
			creature.is_player() || ctx.map->is_in_fov(creature.position);
		const std::string subject =
			Wording::creature_name(creature, NamePlace::SENTENCE_START);

		// No web holds the wearer of a ring of free action.
		if (creature.wears_ring_of(MagicalEffect::FREE_ACTION))
		{
			narrate(
				isSeen,
				creature,
				ctx,
				ColorPairId::CYAN_BLACK,
				"Your ring of free action protects you from the web!",
				"The web cannot hold " +
					Wording::creature_name(creature, NamePlace::MID_SENTENCE) +
					".");
			destroy();
			return EntryResult::AFFECTED;
		}

		// Calculate chance to get caught based on dexterity and web strength
		int catchChance =
			40 + (webStrength * 10) - ((creature.get_dexterity() - 10) * 3);
		// Cap between 10-90%
		catchChance = std::min(90, std::max(10, catchChance));

		if (ctx.dice->d100() <= catchChance)
		{
			// Calculate number of turns stuck based on web strength
			int stuckTurns = webStrength + ctx.dice->roll(1, 2);

			// It is held where it stands; the web is on its own square
			creature.apply_web_effect(stuckTurns, webStrength, position);

			narrate(
				isSeen,
				creature,
				ctx,
				ColorPairId::WHITE_BLACK,
				"You're caught in a sticky web!",
				subject + " is caught in a sticky web!");

			// Refused and not charged here: look_to_move charges the player
			// for the step.
			return EntryResult::BLOCKED;
		}
		else
		{
			narrate(
				isSeen,
				creature,
				ctx,
				ColorPairId::WHITE_BLACK,
				"You carefully navigate through the web.",
				subject + " pushes through the web.");

			// 50% chance to destroy the web
			if (ctx.dice->d2() == 1)
			{
				destroy();
				narrate(
					isSeen,
					creature,
					ctx,
					ColorPairId::WHITE_BLACK,
					"You tear through the web, clearing a path.",
					subject + " tears the web apart.");
			}

			return EntryResult::AFFECTED;
		}
	}

	// Destroy this web
	void Web::destroy()
	{
		mark_destroyed();
	}

} // namespace CppRL
