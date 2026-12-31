#include "pch.h"
#include "LoadingPause.h"

#include "CodeEdit.h"

constexpr U32 kPauseMs = 1000;

using WaitForPlayersFn = S32 __cdecl();

static WaitForPlayersFn* g_waitForPlayers{ nullptr };
static const S32*        g_multiplayer{ nullptr };
static U32*              g_lastReady{ nullptr };    // timeGetTime() when last marked ready

static S32 __cdecl WaitForPlayers()
{
    // Moving the time back lets the game's own check pass, and it sets the time anew after it.
    if (*g_multiplayer == 0)
        *g_lastReady -= kPauseMs + 1;

    return g_waitForPlayers();
}

FeatureSpec LoadingPause::Feature(const Layout& layout)
{
    return { "start without a pause", [a = layout](CodeEdit& code)
    {
        // `mov edx, [lastReady]; mov edi, eax; sub eax, edx; cmp eax, 1000; jle`
        static constexpr U8 kLoad[]{ 0x8B, 0x15 };
        static constexpr U8 kCompare[]{ 0x8B, 0xF8, 0x2B, 0xC2, 0x3D, 0xE8, 0x03, 0x00, 0x00, 0x7E };

        code.bytes(a.waitForPlayers + 0x0B, kLoad);
        code.bytes(a.waitForPlayers + 0x11, kCompare);

        g_waitForPlayers = code.branch(a.waitJump, a.waitForPlayers, &WaitForPlayers);
        g_multiplayer    = code.at<const S32>(a.multiplayer);
        if (code.ok())
            g_lastReady = *code.at<U32*>(a.waitForPlayers + 0x0D);

        return code.apply();
    } };
}
