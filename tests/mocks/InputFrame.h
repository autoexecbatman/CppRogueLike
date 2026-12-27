#pragma once

// file: InputFrame.h
//
// One frame of play for the hero alone: the input is read as the game loop
// reads it, and the hero answers it. No monster acts and nothing is drawn, so a
// test decides what happens between two frames.
//
// Usage, in a test that holds a GameContext with a player:
//
//   play_frame(ctx, GameKey::RIGHT, 0);      // the right arrow
//   play_frame(ctx, GameKey::NONE, 'i');     // the letter i
//   play_frame(ctx, GameKey::NONE, 0);       // no input: a walk takes a step
//
// A click needs a window and the mouse over a tile; see HiddenRenderer.h.

#include <cassert>

#include "src/GameContext.h"
#include "src/InputHandler.h"
#include "src/InputSystem.h"
#include "src/Player.h"
#include "src/PlayerController.h"

namespace CppRL
{

	// Plays one frame with this key or this character, or with neither.
	//
	// Example, a hero with open floor to the right:
	//   play_frame(ctx, GameKey::RIGHT, 0);   // the hero steps right
	inline void play_frame(GameContext& ctx, GameKey key, int character)
	{
		assert(ctx.inputSystem && "play_frame: called without an inputSystem");
		assert(
			ctx.inputHandler && "play_frame: called without an inputHandler");

		if (key != GameKey::NONE || character != 0)
		{
			ctx.inputSystem->queue_key(key, character);
		}
		ctx.inputHandler->reset_key();
		ctx.inputSystem->poll();
		ctx.inputHandler->key_store();
		ctx.inputHandler->key_listen(*ctx.inputSystem);
		ctx.player_concrete().controller->update(ctx);
	}

} // namespace CppRL
