#include "pch.h"
#include "LoadingPause.h"

#include "Log.h"

#include <cstring>

// One address set per game dll build.
struct LoadingPauseLayout
{
    // `jmp waitForPlayers`, the only way the game reaches that function.
    uintptr_t waitJump;

    // Called on every frame after loading, returns 1 once all players are ready. It marks the
    // local player ready only when more than 1000 ms have passed since the last time.
    uintptr_t waitForPlayers;

    // 1 in a multiplayer match, 0 in single player. Set before loading starts.
    uintptr_t multiplayer;
};

//                                                       waitJump  waitForPlayers multiplayer
static constexpr LoadingPauseLayout kLayoutSsV10       { 0x080840, 0x07D180,      0x0370EB8 };
static constexpr LoadingPauseLayout kLayoutSsV12       { 0x090F50, 0x08D740,      0x03844D4 };
static constexpr LoadingPauseLayout kLayoutGoldEn      { 0x08E350, 0x08ABE0,      0x0384450 };
static constexpr LoadingPauseLayout kLayoutGoldDeRu    { 0x0911D0, 0x08D9D0,      0x0384444 };
static constexpr LoadingPauseLayout kLayoutGoldFr      { 0x091690, 0x08DDB0,      0x0388464 };
static constexpr LoadingPauseLayout kLayoutSs2         { 0x0CA0F0, 0x0C2320,      0x106F6B0 };
static constexpr LoadingPauseLayout kLayoutRwV23       { 0x0C4DC0, 0x0BD260,      0x10AEA88 };
static constexpr LoadingPauseLayout kLayoutRwV24       { 0x0C4DD0, 0x0BD270,      0x10AEA88 };
static constexpr LoadingPauseLayout kLayoutBlackGold   { 0x0C4CF0, 0x0BD240,      0x109EC38 };

static const LoadingPauseLayout* LayoutFor(const GameVersion version)
{
    switch (version)
    {
    case GameVersion::SS_V1_0:
    case GameVersion::SS_HD_V1_1_RU:
    case GameVersion::SS_HD_V1_1_EN:
        return &kLayoutSsV10;

    case GameVersion::SS_V1_2:
        return &kLayoutSsV12;

    case GameVersion::SS_GOLD_EN:
    case GameVersion::SS_GOLD_HD_1_2_RU:
    case GameVersion::SS_GOLD_HD_1_2_INT:
        return &kLayoutGoldEn;

    case GameVersion::SS_GOLD_DE:
    case GameVersion::SS_GOLD_RU:
        return &kLayoutGoldDeRu;

    case GameVersion::SS_GOLD_FR:
        return &kLayoutGoldFr;

    case GameVersion::SS_2:
    case GameVersion::HS_2:
    case GameVersion::FMRM_2_1_5_3:
        return &kLayoutSs2;

    case GameVersion::SS_RW_V2_3:
        return &kLayoutRwV23;

    case GameVersion::SS_RW_V2_4:
    case GameVersion::SS_EUROPE_2015:
    case GameVersion::SS_BLACK_SEA:
        return &kLayoutRwV24;

    case GameVersion::SS_BLACK_GOLD:
        return &kLayoutBlackGold;

    default:
        return nullptr;
    }
}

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

static bool IsJumpTo(const U8* const site, const U8* const target)
{
    return site[0] == 0xE9
        && site + 5 + *reinterpret_cast<const int32_t*>(site + 1) == target;
}

static bool WriteJump(U8* const site, const void* const target)
{
    constexpr size_t kJumpSize = 5;

    DWORD oldProtect{};
    if (!VirtualProtect(site, kJumpSize, PAGE_EXECUTE_READWRITE, &oldProtect))
        return false;

    site[0] = 0xE9;
    *reinterpret_cast<int32_t*>(site + 1) = static_cast<int32_t>(
        reinterpret_cast<intptr_t>(target) - reinterpret_cast<intptr_t>(site) - static_cast<intptr_t>(kJumpSize));

    VirtualProtect(site, kJumpSize, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), site, kJumpSize);

    return true;
}

namespace LoadingPause
{
    bool Install(GameGlobals& globals, const GameVersion version)
    {
        const LoadingPauseLayout* const layout = LayoutFor(version);
        if (layout == nullptr)
        {
            Log::Write("start without a pause: off, not available for this game version");
            return false;
        }

        U8* const waitJump       = globals.getPtr<U8>(layout->waitJump);
        U8* const waitForPlayers = globals.getPtr<U8>(layout->waitForPlayers);

        // `mov edx, [lastReady]; mov edi, eax; sub eax, edx; cmp eax, 1000; jle`
        constexpr size_t kLoadLastReady = 0x0B;
        static constexpr U8 kLoad[]{ 0x8B, 0x15 };
        static constexpr U8 kCompare[]{ 0x8B, 0xF8, 0x2B, 0xC2, 0x3D, 0xE8, 0x03, 0x00, 0x00, 0x7E };

        const U8* const load        = waitForPlayers + kLoadLastReady;
        const U8* const lastReadyAt = load + sizeof(kLoad);

        if (!IsJumpTo(waitJump, waitForPlayers)
            || std::memcmp(load, kLoad, sizeof(kLoad)) != 0
            || std::memcmp(lastReadyAt + sizeof(U32), kCompare, sizeof(kCompare)) != 0)
        {
            Log::Write("start without a pause: off, the game code does not match");
            return false;
        }

        g_waitForPlayers = reinterpret_cast<WaitForPlayersFn*>(waitForPlayers);
        g_multiplayer    = globals.getPtr<const S32>(layout->multiplayer);
        g_lastReady      = *reinterpret_cast<U32* const*>(lastReadyAt);

        return WriteJump(waitJump, reinterpret_cast<const void*>(&WaitForPlayers));
    }
}
