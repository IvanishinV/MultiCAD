#pragma once

#include "GameGlobals.h"
#include "types.h"

#include <string>

// A multiplayer save travels as an order, and every PC writes the file under the name in it.
// The game checks that name only where it is typed: one the PC cannot create a file with
// (cut short, CON, Russian on a non-Russian Windows) puts up an error box and stops the match.
namespace SaveNames
{
    // Replaces the reader's copy of the name: makes it fit for a file on this PC, or skips
    // the save if the packet holds no name.
    bool Install(GameGlobals& globals, GameVersion version);

    // UTF-8, or the local code page if it is not UTF-8, spelled in Latin letters.
    std::string ToAscii(const std::string& text);
}
