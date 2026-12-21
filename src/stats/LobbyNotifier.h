#pragma once

#include "GameGlobals.h"
#include "types.h"

#include <array>

// Announces a multiplayer game this machine hosts to [Game] LobbyUrl: when its
// lobby opens, when the seats or settings change, and when it closes. Off unless
// LobbyUrl is set. Host only - every joiner sees the same lobby, and a joiner's
// copy trails the host's by a message round trip.
//
// Addresses and their derivation: doc/MatchStats_RE.md, sections 11 and 12. What
// is sent: doc/lobby-format.md.
namespace Lobby
{
    // The settings sent, in the RW2.4 block's order.
    enum Setting : size_t
    {
        kClosedMask,        // bit n = slot n closed
        kSpeed,             // MultiSpeed
        kCryptSave,         // CryptSaveMulti
        kFlags,
        kFlagActivation,    // seconds
        kDisablement,       // seconds
        kNoFlags,           // seconds
        kNoUnits,           // seconds, ini only
        kVictoryPoints,     // 0 = off
        kSettingCount
    };

    struct LobbyLayout
    {
        // The lobby screen. Its input runs every frame and is reached only through
        // the vtable, which is how it is hooked (see the menu patch arrays).
        uintptr_t vtableRva{ 0 };
        uintptr_t inputRva{ 0 };

        uintptr_t hostFlagRva{ 0 };       // dword, 1 from session create to disconnect
        uintptr_t localNameRva{ 0 };      // the profile name, ANSI
        uintptr_t hostMapRva{ 0 };        // "NAME.smm", ".sms" for a save
        uintptr_t savedGameRva{ 0 };      // byte, hosting a save
        uintptr_t connectionRva{ 0 };     // dword: 0 TCP/IP, 1 IPX, 2 modem, 4 DirectPlay lobby
        const char* mapDirKey{ nullptr }; // [Game] key of the multiplayer map folder

        // The server's own tables, which the Start check reads. The client copy
        // the lobby draws from trails them on the host.
        uintptr_t serverRecordsRva{ 0 };
        uintptr_t serverSlotsRva{ 0 };    // stride 0x20, DPID at +0, non-zero = taken

        // Server record: the name at +0, then these.
        size_t recordStride{ 0 };
        size_t recordNation{ 0 };
        size_t recordTeam{ 0 };
        size_t recordReady{ 0 };

        // The settings block, and the dword each setting is at; -1 = not in this build.
        uintptr_t settingsRva{ 0 };
        std::array<int, kSettingCount> settingDwords{};

        // Lobby object -> map name label -> its text, null until the map loads.
        size_t nameLabelOffset{ 0 };
        size_t labelTextOffset{ 0 };

        // Lobby object -> map widget -> I-LIMITS (min/max players, min/max teams).
        // The v2.2 widget lacks a block the RW2.4 one starts with.
        uintptr_t mapWidgetOffset{ 0 };
        uintptr_t mapLimitsOffset{ 0 };
    };

    // Resource War v2.4, shared by RWG 3.6.
    inline constexpr LobbyLayout kLobbyRwV24
    {
        0x00090564, 0x00012F80,
        0x000B0D1F, 0x000B0990, 0x000B0A1F, 0x000A88F3, 0x00097DD4, "MultiPrefix",
        0x000B0E50, 0x000B1600,
        0x7B, 0x76, 0x78, 0x79,
        0x000B2180, { 0, 1, 2, 3, 4, 5, 6, 7, 8 },
        0x55, 0x09,
        0x91, 0xE3,
    };

    // Resource War v2.3, shared by Black Gold: the v2.4 lobby, its data 0x80 lower and
    // the map widget's limits 0x10 earlier.
    inline constexpr LobbyLayout kLobbyRwV23
    {
        0x00090564, 0x00013060,
        0x000B0C9F, 0x000B0910, 0x000B099F, 0x000A8873, 0x00097DD4, "MultiPrefix",
        0x000B0DD0, 0x000B1580,
        0x7B, 0x76, 0x78, 0x79,
        0x000B2100, { 0, 1, 2, 3, 4, 5, 6, 7, 8 },
        0x55, 0x09,
        0x91, 0xD3,
    };

    // Sudden Strike 2 v2.2, shared by Hidden Stroke 2, FMRM, Europe 2015 and Black Sea.
    inline constexpr LobbyLayout kLobbySs2V22
    {
        0x00090564, 0x000128D0,
        0x000B2BFF, 0x000B2870, 0x000B28FF, 0x000AA7D3, 0x00097DB4, "MultiPrefix",
        0x000B2D30, 0x000B34E0,
        0x7B, 0x76, 0x78, 0x79,
        0x000B4060, { 0, 1, 2, 3, 4, 5, 6, 7, 8 },
        0x55, 0x09,
        0x91, 0x2D,
    };

    // Sudden Strike Gold EN and DE, one menu dll, which Gold HD v1.2 patches only
    // outside the lobby. No crypt save or victory points.
    inline constexpr LobbyLayout kLobbyGoldEn
    {
        0x0003A5CC, 0x000107B0,
        0x00048B8C, 0x00048860, 0x0004888C, 0x000487C5, 0x0003FBA4, "MultiMapDir",
        0x000471D8, 0x00047428,
        0x25, 0x20, 0x22, 0x23,
        0x00047FA8, { 0, 1, -1, 2, 3, 4, 5, 6, -1 },
        0x35, 0x1D,
        0x75, 0x15,
    };

    // Sudden Strike Gold FR and RU: the EN code, built apart.
    inline constexpr LobbyLayout kLobbyGoldFr
    {
        0x0003A5CC, 0x000107F0,
        0x00048B9C, 0x00048870, 0x0004889C, 0x000487D5, 0x0003FBA4, "MultiMapDir",
        0x000471E8, 0x00047438,
        0x25, 0x20, 0x22, 0x23,
        0x00047FB8, { 0, 1, -1, 2, 3, 4, 5, 6, -1 },
        0x35, 0x1D,
        0x75, 0x15,
    };

    inline constexpr LobbyLayout kLobbyGoldRu
    {
        0x0003A5CC, 0x00010F90,
        0x00046B94, 0x00046868, 0x00046894, 0x000467CD, 0x0003FBCC, "MultiMapDir",
        0x000451E0, 0x00045430,
        0x25, 0x20, 0x22, 0x23,
        0x00045FB0, { 0, 1, -1, 2, 3, 4, 5, 6, -1 },
        0x35, 0x1D,
        0x75, 0x15,
    };

    // Sudden Strike 1.2. Before Gold the speed is the only setting.
    inline constexpr LobbyLayout kLobbySsV12
    {
        0x0003358C, 0x0000B260,
        0x0003E540, 0x0003E214, 0x0003E240, 0x0003E175, 0x000376BC, "MultiMapDir",
        0x0003CBC0, 0x0003CE10,
        0x25, 0x20, 0x22, 0x23,
        0x0003D990, { 0, 1, -1, -1, -1, -1, -1, -1, -1 },
        0x25, 0x1D,
        0x65, 0x15,
    };

    // Sudden Strike 1.0, which HD v1.1 patches only outside the lobby. As 1.2, and
    // it is never started from a DirectPlay lobby.
    inline constexpr LobbyLayout kLobbySsV10
    {
        0x00030564, 0x0000A800,
        0x0003AE18, 0x0003AAEC, 0x0003AB18, 0x0003AA4D, 0x00034658, "MultiMapDir",
        0x00039498, 0x000396E8,
        0x25, 0x20, 0x22, 0x23,
        0x0003A268, { 0, 1, -1, -1, -1, -1, -1, -1, -1 },
        0x25, 0x1D,
        0x65, 0x15,
    };

    // From the lobby input, after the original ran, on the menu thread.
    void OnLobbyFrame(GameGlobals& globals, const LobbyLayout& layout, void* lobby);

    // From the generic hide, for every composite screen. Acts on the lobby's only.
    void OnScreenHidden(GameGlobals& globals, const LobbyLayout& layout, uintptr_t screenVtableRva);
}
