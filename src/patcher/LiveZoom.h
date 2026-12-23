#pragma once

#include "GameGlobals.h"
#include "types.h"

// Mouse wheel zoom during a match. The game draws a smaller or larger map view into a layer
// of its own, which is scaled to the screen under the interface, kept at its size.
namespace LiveZoom
{
    // `globals` must resolve the relocated gaps. False for a version without a zoom layout.
    bool Install(GameGlobals& globals, GameVersion version);
    void Uninstall();

    // From the game's message dispatch, on its thread. The zoom changes as the next frame starts.
    bool OnWheel(int delta);

    // Zoomed: the interface closes no map cells.
    bool IsActive();

    // A screen point to where the zoomed picture shows it in the view. False, unchanged, if not zoomed.
    bool ToView(int& x, int& y);

    // How much of the map the zoomed screen shows. False, unchanged, if not zoomed.
    bool ShownSize(int& width, int& height);

    // Button messages, with the window's mouse position: a drag that starts on the battlefield
    // keeps it mapped to the view until the button is up.
    void OnMouseButton(unsigned message, int x, int y);

    // Right after the window's mouse position changes.
    void OnMouseMove();

    // Around the frame's map copies, with the screen locked. True if they go to the world layer;
    // EndWorld then draws it, scaled, if `copied` or the interface moved.
    bool BeginWorld();
    void EndWorld(bool copied);

    // Each copy between them, in view pixels, right and bottom included.
    void NoteCopy(int left, int top, int right, int bottom);
}
