#pragma once

#include "GameGlobals.h"
#include "types.h"

// Multiplayer autosave: one player queues the Save menu's command, so every
// machine writes the same "autosave <date> <time> <map> <N>p.sms" on the same turn.
// When a player's link is lost, each machine also saves for itself before that player's
// units are given away: "dropped <player> <date> <time> <map> <N>p.sms".
namespace AutoSave
{
    // [Game] AutoSaveMinutes: minutes of play between saves, 5 if absent. 0 = send none,
    // nor save on a drop.
    // Read at every game dll load. Guarded on the version and the code it hooks.
    bool Install(GameGlobals& globals, GameVersion version);
}
