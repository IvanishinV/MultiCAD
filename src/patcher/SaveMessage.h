#pragma once

#include "GameGlobals.h"
#include "types.h"

// The Russian 1.0 and HD v1.1 announce a multiplayer save as "<player> finished the game with
// a score of <save name>".
namespace SaveMessage
{
    // Shows the wording of the later Russian versions instead. German and English players
    // share these dlls, so only that exact text is replaced.
    bool Install(GameGlobals& globals, GameVersion version);
}
