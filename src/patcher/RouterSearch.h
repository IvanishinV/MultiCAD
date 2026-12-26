#pragma once

#include <cstdint>

// Each time the game opens a connection, DirectPlay looks for a router that can open ports
// (UPnP) and holds the menu for 2.5 s when none answers. After one such search the later ones
// are skipped until the game restarts; a router that answers is used as before.
namespace RouterSearch
{
    // At every dpwsockx.dll load.
    bool Install(uintptr_t dpwsockx);

    // When it or MultiCAD unloads.
    void Uninstall(uintptr_t dpwsockx);
}
