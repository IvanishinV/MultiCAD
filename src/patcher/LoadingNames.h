#pragma once

#include "GameGlobals.h"
#include "types.h"

// The multiplayer loading screen draws each player's name in shades of their lobby colour.
namespace LoadingNames
{
    // Builds the shades with one hue-keeping gain instead of the game's three clamped ones,
    // which merged yellow with orange and teal with azure. For SS2 and the Resource War
    // family. Guarded on the version and on the instructions it redirects.
    bool Install(GameGlobals& globals, GameVersion version);
}
