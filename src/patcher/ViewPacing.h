#pragma once

#include "PatchTypes.h"

// How the game dll paces the view. It runs one loop iteration per vertical blank,
// and its scroll handler moves the view a fixed distance per iteration - tuned for
// the refresh rates of its day. The scroll speed therefore follows the refresh
// rate and how long the iteration's drawing takes.
namespace ViewPacing
{
    struct Layout
    {
        // `call scrollHandler` in the input routine, once per loop iteration.
        uintptr_t scrollHandlerCall;
        uintptr_t scrollHandler;

        // `push dy; push dx; call addScrollTarget` in the scroll handler, when the mouse is
        // at a screen edge or an arrow key is down.
        uintptr_t scrollStepCall;
        uintptr_t addScrollTarget;
    };

    // Scales each scroll step by the time its iteration took. Off unless
    // [Game] ScrollPacing=1, read at every game dll load.
    FeatureSpec Feature(const Layout& layout);
}
