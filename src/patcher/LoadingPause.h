#pragma once

#include "GameGlobals.h"
#include "types.h"

// Once a mission has loaded, the game holds the full loading bar for a second.
namespace LoadingPause
{
    // Starts a single player mission or save right after loading. In multiplayer the second
    // is the interval at which players tell each other they are ready, so it stays. Guarded
    // on the version and on the instructions it relies on.
    bool Install(GameGlobals& globals, GameVersion version);
}
