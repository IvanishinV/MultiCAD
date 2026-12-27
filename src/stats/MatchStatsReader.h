#pragma once

#include <array>

#include "GameGlobals.h"
#include "MatchStats.h"
#include "types.h"

// Reads the per-player records the menu dll renders on its end-of-game screen.
// Nothing here draws or patches - the array is live while the screen is up, so a
// hook only has to say when to look.
namespace Stats
{
    // A field the build does not keep.
    inline constexpr uintptr_t kNoField = ~uintptr_t{ 0 };

    struct RecordLayout
    {
        size_t    stride{ 0 };

        // SS2 records keep the team and SS1 records the nation; the lobby
        // snapshot supplies the other.
        uintptr_t team{ kNoField };
        uintptr_t nation{ kNoField };

        uintptr_t destroyed{ 0 };
        uintptr_t lost{ 0 };
        uintptr_t score{ 0 };

        // Dword index of each branch inside a group, in UnitCounts order:
        // infantry, tanks, vehicles, planes, anti-air, artillery, huge, misc.
        // -1 for a branch the game does not have. The results screen's own
        // render switch is the authority: array order reports tanks as infantry.
        std::array<int, 8> branches{};
    };

    // The lobby's client-side roster, which every machine has, the host included.
    struct RosterLayout
    {
        size_t stride{ 0 };
        size_t nation{ 0 };
        size_t team{ 0 };
    };

    inline constexpr RecordLayout kRecordSs2{ 0x7C, 0x30, kNoField, 0x34, 0x54, 0x74, { 2, 0, 4, 3, 6, 1, 5, 7 } };

    // Written by the game dll from its player table: +0x2C is the nation
    // (player +0x23), and the team is not copied at all.
    inline constexpr RecordLayout kRecordSs1{ 0x60, kNoField, 0x2C, 0x30, 0x44, 0x58, { 2, 0, 4, 3, -1, 1, -1, -1 } };

    inline constexpr RosterLayout kRosterSs2{ 0x7B, 0x76, 0x78 };
    inline constexpr RosterLayout kRosterSs1{ 0x25, 0x20, 0x22 };

    struct StatsLayout
    {
        // The multiplayer results screen. The match is read as it closes.
        uintptr_t    resultsVtableRva{ 0 };

        // A finished match has no fixed address; the records live in the session
        // object, which the results screen reaches as:
        //
        //     mov eax, [sessionPtrRva]
        //     lea ebx, [eax + sessionRecordsOffset]
        uintptr_t    sessionPtrRva{ 0 };
        uintptr_t    sessionRecordsOffset{ 0 };
        size_t       slotCount{ 0 };

        // Elapsed seconds, in the dword after the record array.
        uintptr_t    sessionDurationOffset{ 0 };

        // Index of the player at this machine, one-based: subtract one for a slot.
        // 0 where the session keeps none (SS1).
        uintptr_t    sessionLocalIndexOffset{ 0 };

        RecordLayout record;

        // The lobby table is the only source of whichever of nation and team the
        // record lacks. It is not in record order, so the two are matched by name.
        uintptr_t    lobbyFirstRecordRva{ 0 };
        size_t       lobbySlotCount{ 0 };
        RosterLayout roster;
    };

    // Sudden Strike 2 v2.2 - shared by stock v2.2, Hidden Stroke 2, FMRM and
    // Europe 2015 / Black Sea, whose menu is v2.2's with a new network version.
    inline constexpr StatsLayout kLayoutSs2V22{ 0x905DC, 0xB5828, 0x48, 12, 0x618, 0x3C, kRecordSs2, 0xA9B24, 12, kRosterSs2 };

    // Resource War v2.4 - shared by RWG 3.6. Twelve slots, matching the
    // `cmp eax, 0Ch` in the results screen's own loop.
    inline constexpr StatsLayout kLayoutRwV24{ 0x905DC, 0xB3958, 0x48, 12, 0x618, 0x3C, kRecordSs2, 0xA7C44, 12, kRosterSs2 };

    // Resource War v2.3 and Battle for Black Gold: v2.4's results screen, data 0x80 lower.
    inline constexpr StatsLayout kLayoutRwV23{ 0x905DC, 0xB38D8, 0x48, 12, 0x618, 0x3C, kRecordSs2, 0xA7BC4, 12, kRosterSs2 };

    // Sudden Strike Gold EN and DE, and Gold HD v1.2.
    inline constexpr StatsLayout kLayoutGoldEn{ 0x3A644, 0x59500, 0x3C, 12, 0x4BC, 0, kRecordSs1, 0x480DC, 12, kRosterSs1 };
    inline constexpr StatsLayout kLayoutGoldFr{ 0x3A644, 0x59520, 0x3C, 12, 0x4BC, 0, kRecordSs1, 0x480EC, 12, kRosterSs1 };
    inline constexpr StatsLayout kLayoutGoldRu{ 0x3A644, 0x58500, 0x3C, 12, 0x4BC, 0, kRecordSs1, 0x460E4, 12, kRosterSs1 };
    inline constexpr StatsLayout kLayoutSsV12{ 0x33604, 0x4FEB0, 0x38, 12, 0x4B8, 0, kRecordSs1, 0x3DAB4, 12, kRosterSs1 };

    // Sudden Strike 1.0, and HD v1.1.
    inline constexpr StatsLayout kLayoutSsV10{ 0x305DC, 0x4C640, 0x20, 12, 0x4A0, 0, kRecordSs1, 0x3A38C, 12, kRosterSs1 };

    // False, leaving `out` untouched, when no session is mapped or no slot holds
    // a player.
    bool ReadMatch(GameGlobals& globals, const StatsLayout& layout, MatchStats& out);

    // The game fills the slots of a match's players and never empties the others, so
    // the results, and a report, also list players of an earlier match or mission.
    void ClearRecords(GameGlobals& globals, const StatsLayout& layout);

    // The menu dll is unloaded for the whole match, so by report time its lobby
    // table has been reinitialised. This dll stays loaded and keeps the last
    // populated copy. Cheap enough to call on every screen change.
    void CaptureLobby(GameGlobals& globals, const StatsLayout& layout);
}
