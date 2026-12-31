#pragma once

#include "PatchTypes.h"

// Once a mission has loaded, the game holds the full loading bar for a second.
namespace LoadingPause
{
    struct Layout
    {
        // `jmp waitForPlayers`, the only way the game reaches that function.
        uintptr_t waitJump;

        // Called on every frame after loading, returns 1 once all players are ready. It marks the
        // local player ready only when more than 1000 ms have passed since the last time.
        uintptr_t waitForPlayers;

        // 1 in a multiplayer match, 0 in single player. Set before loading starts.
        uintptr_t multiplayer;
    };

    // Starts a single player mission or save right after loading. In multiplayer the second
    // is the interval at which players tell each other they are ready, so it stays.
    FeatureSpec Feature(const Layout& layout);
}
