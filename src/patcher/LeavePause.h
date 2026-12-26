#pragma once

#include <cstdint>

// Leaving a lobby or a match closes the DirectPlay connection, which first sleeps for 2.5 s to
// let the last messages out. The sleep is cut to half a second.
namespace LeavePause
{
    // At every dplayx.dll load.
    bool Install(uintptr_t dplayx);
}
