#pragma once

#include "GameGlobals.h"
#include "types.h"

// How the game dll paces the view. It runs one loop iteration per vertical blank,
// and its scroll handler moves the view a fixed distance per iteration - tuned for
// the refresh rates of its day. The scroll speed therefore follows the refresh
// rate and how long the iteration's drawing takes.
namespace ViewPacing
{
    // Scales each scroll step by the time its iteration took. Off unless
    // [Game] ScrollPacing=1, read at every game dll load. Guarded on the version
    // and on the call instructions it redirects.
    bool Install(GameGlobals& globals, GameVersion version);
}
