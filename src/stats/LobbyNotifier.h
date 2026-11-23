#pragma once

#include "GameGlobals.h"
#include "types.h"

// Announces a multiplayer game this machine hosts to [Game] LobbyUrl: when its
// lobby opens, when the seats or settings change, and when it closes. Off unless
// LobbyUrl is set. Host only - every joiner sees the same lobby, and a joiner's
// copy trails the host's by a message round trip.
//
// Addresses and their derivation: doc/MatchStats_RE.md, section 11. What is sent:
// doc/lobby-format.md.
namespace Lobby
{
    struct LobbyLayout
    {
        // The lobby screen. Its input runs every frame and is reached only through
        // the vtable, which is how it is hooked (see the menu patch arrays).
        uintptr_t vtableRva{ 0 };
        uintptr_t inputRva{ 0 };

        uintptr_t hostFlagRva{ 0 };       // dword, 1 from session create to disconnect
        uintptr_t localNameRva{ 0 };      // the profile name, ANSI
        uintptr_t hostMapRva{ 0 };        // "NAME.smm" (".sms" for a save), upper-cased
        uintptr_t savedGameRva{ 0 };      // byte, hosting a save
        uintptr_t connectionRva{ 0 };     // dword: 0 TCP/IP, 1 IPX, 2 modem, 4 DirectPlay lobby

        // The server's own tables, which the Start check reads. The client copy
        // the lobby draws from trails them on the host.
        uintptr_t serverRecordsRva{ 0 };  // stride 0x7B, the 2.4 record layout
        uintptr_t serverSlotsRva{ 0 };    // stride 0x20, DPID at +0, non-zero = taken

        uintptr_t settingsRva{ 0 };       // 0x24 bytes, the closed-slot mask first

        // Lobby object -> map widget -> I-LIMITS (min/max players, min/max teams).
        // The v2.2 widget lacks a block the RW2.4 one starts with.
        uintptr_t mapWidgetOffset{ 0 };
        uintptr_t mapLimitsOffset{ 0 };
    };

    // Resource War v2.4, shared by RWG 3.6.
    inline constexpr LobbyLayout kLobbyRwV24
    {
        0x00090564, 0x00012F80,
        0x000B0D1F, 0x000B0990, 0x000B0A1F, 0x000A88F3, 0x00097DD4,
        0x000B0E50, 0x000B1600,
        0x000B2180,
        0x91, 0xE3,
    };

    // Sudden Strike 2 v2.2, shared by Hidden Stroke 2 and FMRM.
    inline constexpr LobbyLayout kLobbySs2V22
    {
        0x00090564, 0x000128D0,
        0x000B2BFF, 0x000B2870, 0x000B28FF, 0x000AA7D3, 0x00097DB4,
        0x000B2D30, 0x000B34E0,
        0x000B4060,
        0x91, 0x2D,
    };

    // From the lobby input, after the original ran, on the menu thread.
    void OnLobbyFrame(GameGlobals& globals, const LobbyLayout& layout, void* lobby);

    // From the generic hide, for every composite screen. Acts on the lobby's only.
    void OnScreenHidden(GameGlobals& globals, const LobbyLayout& layout, uintptr_t screenVtableRva);
}
