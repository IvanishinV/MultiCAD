#pragma once

#include "PatchTypes.h"

#include <string>

// Multiplayer autosave: one player queues the Save menu's command, so every
// machine writes the same "autosave <date> <time> <map> <N>p.sms" on the same turn.
// When a player's link is lost, each machine also saves for itself before that player's
// units are given away: "dropped <player> <date> <time> <map> <N>p.sms".
namespace AutoSave
{
    struct Layout
    {
        // `mov ecx, netLayer; call turn; call [timeGetTime]`: the end of the net tick's
        // turn branch, reached once per network turn.
        uintptr_t turnCall;
        uintptr_t turn;
        uintptr_t netLayer;         // active-player mask at +0x4BC, own index at +0x4C0
        uintptr_t net;              // index -> seat at +0x04

        // The in-game Save menu's call of queueSave, cdecl (name): queues the save
        // command with a new GUID.
        uintptr_t saveMenuCall;
        uintptr_t queueSave;

        uintptr_t multiplayer;      // 1 in a multiplayer match
        uintptr_t tickCount;        // stops while paused
        uintptr_t tickPeriod;       // ms
        uintptr_t replay;           // 2 while a replay plays; 0 = no replays in this build
        uintptr_t playerTable;      // indexed by seat
    };

    struct DropLayout
    {
        // `push edi; mov [active mask], ebx; call removePlayer`, once the others have voted the
        // player out. Every machine still in the match gets here in the same stalled turn, before
        // any of that turn's commands.
        uintptr_t removeCall;
        uintptr_t removePlayer;     // cdecl (index, reason): hands the units to a teammate
        // The save command's handler, stdcall (seat, name, id): writes the save, then
        // announces it as that seat's.
        uintptr_t saveGame;
        // The random state every machine shares, first set here from the match's seed. The dword
        // before it is each machine's own.
        uintptr_t seedRandom;
        uintptr_t randomState;
    };

    // [Game] AutoSaveMinutes: minutes of play between saves, 5 if absent. 0 = send none,
    // nor save on a drop. Read at every game dll load.
    FeatureSpec Feature(const Layout& layout);

    // After it in the list.
    FeatureSpec DropFeature(const DropLayout& layout);

    // The map a save made here was played on, as its file is named, without the extension:
    // the one in the game's map folder whose name the save carries. Empty for a player's own
    // save, and if no map or more than one fits.
    std::string MapOf(const std::string& save);
}
