#pragma once

#include <algorithm>

#include "types.h"

// The game brightens the interface palette by [Game] BrightnessScm0 and caps each channel, which
// merged player colours such as yellow and orange. convertNotMagentaColors runs right after and puts them back.
namespace PlayerColours
{
    constexpr S32 kFirstSlot = 0x40;
    constexpr S32 kCount = 13;

    inline Pixel* g_palette = nullptr;
    inline Pixel g_colours[kCount]{};

    inline void keep(Pixel* const palette)
    {
        std::copy_n(palette + kFirstSlot, kCount, g_colours);
        g_palette = palette;
    }

    inline void restore(Pixel* const palette, const S32 count)
    {
        if (palette != g_palette || count < kFirstSlot + kCount)
            return;

        std::copy_n(g_colours, kCount, palette + kFirstSlot);
        g_palette = nullptr;
    }
}
