#include "pch.h"
#include "MenuDllHooks.h"
#include "resource.h"
#include "version.h"
#include "SplashTextRenderer.h"
#include "ScreenConfig.h"
#include "ModInfo.h"
#include "MatchStatsReader.h"
#include "OutcomeHook.h"
#include "StatsReporter.h"
#include "LobbyNotifier.h"

#include <cstdio>
#include <cstring>

struct SplashLayout
{
    int titleX;
    int titleY;

    const char* gameStr1;
    const char* gameStr2;

    SplashVariant variant;

    int flagPtr;
    int resetPtr1;
    int resetPtr2;

    int initFnPtr;
    int selfFnPtr;
    int setColorFnPtr;
    int writeTextFnPtr;

    int surfacePtr;

    // Top-right position of the "WIDTHxHEIGHT" label.
    int resX;
    int resY;
};

void MenuDllHooks::renderGameVersion(void* self, const SplashLayout& layout)
{
    auto* g = globals_;

    if (layout.flagPtr)
    {
        int* flagPtr = g->getPtr<int>(layout.flagPtr);
        const auto initFn = g->getFn<void(__thiscall)()>(layout.initFnPtr);

        if (*flagPtr != 0)
        {
            initFn();
            *flagPtr = 1;

            *g->getPtr<int>(layout.resetPtr1) = 0;
            *g->getPtr<int>(layout.resetPtr2) = 0;
        }
    }

    g->getFn<void(__thiscall)(void*)>(layout.selfFnPtr)(self);

    int* surface = g->getPtr<int>(layout.surfacePtr);
    const auto setColorFn = g->getFn<void(__thiscall)(void*, int, int, int)>(layout.setColorFnPtr);
    const auto writeTextFn = g->getFn<void(__thiscall)(void*, int, int, const char*, int)>(layout.writeTextFnPtr);

    const auto& splashCfg = g_splashTable[(int)layout.variant];
    setColorFn(surface, splashCfg.r, splashCfg.g, splashCfg.b);

    int y = layout.titleY;
    writeTextFn(surface, layout.titleX, y, "Multi HD mod v" MULTICAD_VERSION_STR " for", 1);
    y += 13;
    writeTextFn(surface, layout.titleX, y, layout.gameStr1, 1);

    if (layout.gameStr2)
    {
        y += 13;
        writeTextFn(surface, layout.titleX, y, layout.gameStr2, 1);
    }

    y += 26;
    writeTextFn(surface, layout.titleX, y, SS_HD_MOD_TG_LINK, 1);
    y += 13;
    writeTextFn(surface, layout.titleX, y, SS_HD_MOD_AUTHOR_EMAIL, 1);

    // Show active game resolution
    if (layout.resX != 0 || layout.resY != 0)
    {
        S32 resWidth, resHeight;
        Screen::ResolveTargetResolution(resWidth, resHeight);

        char resBuf[32];
        std::snprintf(resBuf, sizeof(resBuf), "%dx%d", resWidth, resHeight);
        writeTextFn(surface, layout.resX, layout.resY, resBuf, 0);
    }

    const SplashTextRenderer::Params splash =
        SplashTextRenderer::MakeParams(splashCfg, setColorFn, writeTextFn, surface);

    SplashTextRenderer::Instance().render(splash);
}

void __fastcall MenuDllHooks::sub_10014B70(void* self)
{
    static const SplashLayout layout
    {
        605,
        344,
        SS_GOLD_GAME_STR,
        nullptr,
        SplashVariant::SS,
        0,
        0,
        0,
        0,
        0x20A0,
        0x39F0,
        0x3D10,
        0x590F8,
        553,
        125,
    };

    renderGameVersion(self, layout);
}

void __fastcall MenuDllHooks::sub_10014B70_hd(void* self)
{
    static const SplashLayout layout
    {
        617,
        344,
        SS_GOLD_HD_GAME_STR,
        nullptr,
        SplashVariant::SS,
        0,
        0,
        0,
        0,
        0x20A0,
        0x39F0,
        0x3D10,
        0x590F8,
        553,
        125,
    };

    renderGameVersion(self, layout);
}

void __fastcall MenuDllHooks::sub_10014B70_fr(void* self)
{
    static const SplashLayout layout
    {
        605,
        344,
        SS_GOLD_GAME_STR,
        nullptr,
        SplashVariant::SS,
        0,
        0,
        0,
        0,
        0x20D0,
        0x3A20,
        0x3D40,
        0x59118,
        553,
        125,
    };

    renderGameVersion(self, layout);
}

void __fastcall MenuDllHooks::sub_10014B70_ru(void* self)
{
    static const SplashLayout layout
    {
        640,
        344,
        SS_GOLD_GAME_STR,
        nullptr,
        SplashVariant::SS,
        0,
        0,
        0,
        0,
        0x20D0,
        0x3BA0,
        0x3EC0,
        0x580F8,
        553,
        125,
    };

    renderGameVersion(self, layout);
}

void __fastcall MenuDllHooks::sub_1000E3D0_ru(void* self)
{
    static const SplashLayout layout
    {
        640,
        344,
        SS_GAME_STR,
        nullptr,
        SplashVariant::SS,
        0,
        0,
        0,
        0,
        0x1FE0,
        0x3960,
        0x3CA0,
        0x4C268,
        553,
        125,
    };

    renderGameVersion(self, layout);
}

void __fastcall MenuDllHooks::sub_1000E3D0_hd_ru(void* self)
{
    static const SplashLayout layout
    {
        640,
        344,
        SS_HD_GAME_STR,
        nullptr,
        SplashVariant::SS,
        0,
        0,
        0,
        0,
        0x1FE0,
        0x3960,
        0x3CA0,
        0x4C268,
        553,
        125,
    };

    renderGameVersion(self, layout);
}

void __fastcall MenuDllHooks::sub_1000E3D0_hd_en(void* self)
{
    static const SplashLayout layout
    {
        617,
        344,
        SS_HD_GAME_STR,
        nullptr,
        SplashVariant::SS,
        0,
        0,
        0,
        0,
        0x1FE0,
        0x3960,
        0x3CA0,
        0x4C268,
        553,
        125,
    };

    renderGameVersion(self, layout);
}

void __fastcall MenuDllHooks::sub_1000F2D0_en(void* self)
{
    static const SplashLayout layout
    {
        605,
        344,
        SS_V1_2_GAME_STR,
        nullptr,
        SplashVariant::SS,
        0,
        0,
        0,
        0,
        0x1F80,
        0x39F0,
        0x3D10,
        0x4FAA8,
        553,
        125,
    };

    renderGameVersion(self, layout);
}

void __fastcall MenuDllHooks::sub_1001AC60(void* self)
{
    static const SplashLayout layout
    {
        780,
        498,
        SS_2_V2_2_GAME_STR,
        nullptr,
        SplashVariant::SS_2,
        0xA06A0,
        0xB6F3C,
        0xB6F40,
        0x75F80,
        0xD1B0,
        0x2C00,
        0x2FA0,
        0xB4B48,
        750,
        30,
    };

    renderGameVersion(self, layout);
}

void __fastcall MenuDllHooks::sub_1001AC60_hs(void* self)
{
    static const SplashLayout layout
    {
        780,
        498,
        SS_HS_GAME_STR,
        nullptr,
        SplashVariant::SS_2,
        0xA06A0,
        0xB6F3C,
        0xB6F40,
        0x75F80,
        0xD1B0,
        0x2C00,
        0x2FA0,
        0xB4B48,
        750,
        30,
    };

    renderGameVersion(self, layout);
}

void __fastcall MenuDllHooks::sub_1001AC60_fmrm(void* self)
{
    // FMRM_GAME_STR is whatever version this dll was built against, so prefer
    // what the mod declares about itself.
    static const std::string title = []
        {
            std::string name, version;

            return ModInfo::FromLauncher(name, version) ? name + " v" + version
                                                        : std::string(FMRM_GAME_STR);
        }();

    static const SplashLayout layout
    {
        780,
        498,
        title.c_str(),
        nullptr,
        SplashVariant::SS_2,
        0xA06A0,
        0xB6F3C,
        0xB6F40,
        0x75F80,
        0xD1B0,
        0x2C00,
        0x2FA0,
        0xB4B48,
        750,
        30,
    };

    renderGameVersion(self, layout);
}

// Vtable of the multiplayer results screen, the same RVA in both menu builds.
constexpr uintptr_t kMultiplayerResultsVtableRva = 0x000905DC;

// No-op unless StatsUrl is set.
static void TryReportMatch(GameGlobals& globals, const Stats::StatsLayout& layout)
{
    if (!Stats::IsReportingEnabled())
        return;

    MatchStats match;
    if (Stats::ReadMatch(globals, layout, match))
        Stats::Submit(match);
}

// Stands in for the generic "hide" composite screens use, transcribed from the
// original (0xD190 v2.2, 0xD390 RW2.4, 0x2080 Gold): base teardown, then fan
// slot 2 to each child. The additions are the lobby snapshot and the match
// report, where the build has them, and the lobby notice's close.
void MenuDllHooks::hideAndReport(void* self, const uintptr_t baseTeardownRva,
                                 const Stats::StatsLayout* stats,
                                 const Lobby::LobbyLayout& lobby)
{
    auto* g = globals_;

    g->getFn<void(__fastcall)(void*)>(baseTeardownRva)(self);

    const auto moduleBase = reinterpret_cast<uintptr_t>(g->getPtr<const void>(0));
    const auto screen = *reinterpret_cast<uintptr_t*>(self) - moduleBase;

    if (stats != nullptr)
    {
        // Leaving a screen is the last chance to read the lobby before the match
        // unloads this dll and takes the table with it.
        Stats::CaptureLobby(*g, *stats);

        // The results screen closes through here. Its own slot 2 is a shared thunk
        // that cannot be hooked without catching other screens, hence the vtable
        // test. The session outlives the base teardown above; the read only has
        // to come before the children are hidden below.
        if (screen == kMultiplayerResultsVtableRva)
            TryReportMatch(*g, *stats);
    }

    // The lobby's own hide calls this directly, on a start and on a cancel alike.
    Lobby::OnScreenHidden(*g, lobby, screen);

    // The original's own work: walk the child list and fan slot 2 to each child.
    // Unaligned by design - the list head is at +5, each node's successor at +4.
    auto* node = *reinterpret_cast<U8**>(static_cast<U8*>(self) + 5);

    for (; node != nullptr; node = *reinterpret_cast<U8**>(node + 4))
    {
        void* child = *reinterpret_cast<void**>(node);
        if (child == nullptr)
            continue;

        const auto vtable = *reinterpret_cast<uintptr_t*>(child);

        (*reinterpret_cast<void(__fastcall**)(void*)>(vtable + 8))(child);
    }
}

void __fastcall MenuDllHooks::sub_1000D190(void* self)
{
    hideAndReport(self, 0x0000BC20, &Stats::kLayoutSs2V22, Lobby::kLobbySs2V22);
}

void __fastcall MenuDllHooks::sub_1000D390(void* self)
{
    hideAndReport(self, 0x0000BDF0, &Stats::kLayoutRwV24, Lobby::kLobbyRwV24);
}

void __fastcall MenuDllHooks::sub_10002080(void* self)
{
    hideAndReport(self, 0x00001A10, nullptr, Lobby::kLobbyGoldEn);
}

void __fastcall MenuDllHooks::sub_100020B0_fr(void* self)
{
    hideAndReport(self, 0x00001A10, nullptr, Lobby::kLobbyGoldFr);
}

void __fastcall MenuDllHooks::sub_100020B0_ru(void* self)
{
    hideAndReport(self, 0x00001A10, nullptr, Lobby::kLobbyGoldRu);
}

void __fastcall MenuDllHooks::sub_10001F60(void* self)
{
    hideAndReport(self, 0x00001A30, nullptr, Lobby::kLobbySsV12);
}

void __fastcall MenuDllHooks::sub_10001FC0(void* self)
{
    hideAndReport(self, 0x00001A90, nullptr, Lobby::kLobbySsV10);
}

void __fastcall MenuDllHooks::sub_1000D440(void* self)
{
    hideAndReport(self, 0x0000BEB0, nullptr, Lobby::kLobbyRwV23);
}

// The v2.2 menu with a new network version. Its game dll is RW2.4's, which the
// report has not been checked against.
void __fastcall MenuDllHooks::sub_1000D190_eu(void* self)
{
    hideAndReport(self, 0x0000BC20, nullptr, Lobby::kLobbySs2V22);
}

// The original is __thiscall with no stack arguments and a plain ret, which is a
// one-argument __fastcall. It returns the screen to change to: 0x33 start,
// 0x34 leave (Gold 0x420, 0x421; 1.2 0x41C, 0x41D; 1.0 0x41B, 0x41C), zero to stay.
int MenuDllHooks::lobbyInput(void* self, const Lobby::LobbyLayout& lobby)
{
    auto* g = globals_;

    const int next = g->getFn<int(__fastcall)(void*)>(lobby.inputRva)(self);

    // After the original, so the frame that loads the map widget is read with it.
    Lobby::OnLobbyFrame(*g, lobby, self);

    return next;
}

int __fastcall MenuDllHooks::sub_100128D0(void* self)
{
    return lobbyInput(self, Lobby::kLobbySs2V22);
}

int __fastcall MenuDllHooks::sub_10012F80(void* self)
{
    return lobbyInput(self, Lobby::kLobbyRwV24);
}

int __fastcall MenuDllHooks::sub_100107B0(void* self)
{
    return lobbyInput(self, Lobby::kLobbyGoldEn);
}

int __fastcall MenuDllHooks::sub_100107F0(void* self)
{
    return lobbyInput(self, Lobby::kLobbyGoldFr);
}

int __fastcall MenuDllHooks::sub_10010F90(void* self)
{
    return lobbyInput(self, Lobby::kLobbyGoldRu);
}

int __fastcall MenuDllHooks::sub_1000B260(void* self)
{
    return lobbyInput(self, Lobby::kLobbySsV12);
}

int __fastcall MenuDllHooks::sub_1000A800(void* self)
{
    return lobbyInput(self, Lobby::kLobbySsV10);
}

int __fastcall MenuDllHooks::sub_10013060(void* self)
{
    return lobbyInput(self, Lobby::kLobbyRwV23);
}

void __fastcall MenuDllHooks::sub_1001AC60_bs_eu_2015(void* self)
{
    static const SplashLayout layout
    {
        780,
        485,
        SS_EUROPE_2015_V1_0_GAME_STR,
        SS_BLACK_SEA_V1_2_GAME_STR,
        SplashVariant::SS_BS,
        0xA06A0,
        0xB6F3C,
        0xB6F40,
        0x75F80,
        0xD1B0,
        0x2C00,
        0x2FA0,
        0xB4B48,
        750,
        30,
    };

    renderGameVersion(self, layout);
}

void __fastcall MenuDllHooks::sub_1001B470(void* self)
{
    static const SplashLayout layout
    {
        780,
        498,
        SS_RW_V2_3_GAME_STR,
        nullptr,
        SplashVariant::SS_2,
        0x9E740,
        0xB4FFC,
        0xB5000,
        0x76F60,
        0xD460,
        0x2BD0,
        0x2F70,
        0xB2BE8,
        750,
        30,
    };

    renderGameVersion(self, layout);
}

void __fastcall MenuDllHooks::sub_1001B380(void* self)
{
    static const SplashLayout layout
    {
        780,
        498,
        SS_RW_V2_4_GAME_STR,
        nullptr,
        SplashVariant::SS_2,
        0x9E7C0,
        0xB507C,
        0xB5080,
        0x76E90,
        0xD3B0,
        0x2BC0,
        0x2F60,
        0xB2C68,
        750,
        30,
    };

    renderGameVersion(self, layout);
}
