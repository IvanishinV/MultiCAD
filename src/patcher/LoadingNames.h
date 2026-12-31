#pragma once

#include "PatchTypes.h"

// The multiplayer loading screen draws each player's name in shades of their lobby colour.
namespace LoadingNames
{
    struct Layout
    {
        // `mov eax, ecx` where the name's RGB565 in cx meets the one of the "LOADING" caption.
        // The shades the game derives from it go to [esp+0x54].
        uintptr_t colourMerge;

        // `lea eax, [esp+0x54]; push 0x20; push eax; push 8; call brighten` after the shade loop.
        uintptr_t brightenCall;
        uintptr_t brighten;

        // loadscr.dat; +0x28 points at the 32-entry template the shades follow.
        uintptr_t loadScreen;

        // [Game] BrightnessScm0 / 100 as a float.
        uintptr_t interfaceBrightness;
    };

    // Builds the shades with one hue-keeping gain instead of the game's three clamped ones,
    // which merged yellow with orange and teal with azure. For SS2 and the Resource War
    // family.
    FeatureSpec Feature(const Layout& layout);
}
