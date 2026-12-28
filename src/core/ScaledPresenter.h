#pragma once

#include "types.h"

// Enlarges the 16-bit picture in a window through Direct3D 11. DirectDraw's stretch
// repeats whole game pixels, so at 2.4x some come out 2 pixels wide and others 3.
namespace ScaledPresenter
{
    enum class Filter { Smooth, Sharp };

    // `picture` is in client coordinates; the rest of the window is black. False
    // when Direct3D 11 cannot present here, and false again until Release.
    bool Present(HWND hwnd, const void* pixels, S32 pitch, S32 width, S32 height, const RECT& picture,
                 Filter filter);

    void Release();

    // Still true after Release: DirectDraw's blits may never show in such a window again.
    bool HasPresentedInto(HWND hwnd);
}
