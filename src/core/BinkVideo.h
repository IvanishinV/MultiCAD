#pragma once

#include "renderer.h"
#include "ImportHooks.h"

// The menus copy each video frame into directX.surface and unlock it themselves, so
// windowed and borderless never present it. They ask Bink for the next frame right
// after the unlock: present there. Redirecting the import covers every version.
namespace BinkVideo
{
    inline void(WINAPI* g_originalNextFrame)(void*) = nullptr;

    inline void WINAPI BinkNextFrameHook(void* bink)
    {
        presentExternalFrame();
        g_originalNextFrame(bink);
    }

    inline void Install(const uintptr_t moduleBase)
    {
        // Capture once: a table already patched would chain the hook to itself.
        if (void* const previous = ImportHooks::Redirect(moduleBase, "binkw32.dll", "_BinkNextFrame@4", &BinkNextFrameHook))
        {
            if (g_originalNextFrame == nullptr)
                g_originalNextFrame = reinterpret_cast<void(WINAPI*)(void*)>(previous);
        }
    }
}
