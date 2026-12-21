#pragma once

#include "GameGlobals.h"
#include "types.h"

// Multiplayer autosave: one player queues the Save menu's command, so every
// machine writes the same "autosave <date> <time> <map> <N>p.sms" on the same turn.
namespace AutoSave
{
    // [Game] AutoSaveMinutes: minutes of play between saves, 0 = send none, 5 if absent.
    // Read at every game dll load. Guarded on the version and the code it hooks.
    bool Install(GameGlobals& globals, GameVersion version);
}
