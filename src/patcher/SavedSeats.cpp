#include "pch.h"
#include "SavedSeats.h"

#include "CodeEdit.h"

#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <share.h>
#include <string_view>

static constexpr S32    kSeats          = 12;
static constexpr size_t kSlotStride     = 0x20;
static constexpr size_t kNameCap        = 0x20;

// The join packet, past its type byte.
static constexpr size_t kPacketSeat     = 0;        // from the joiner's own save
static constexpr size_t kPacketCountry  = 5;        // these three too, so a copied save brings its owner's
static constexpr size_t kPacketColour   = 6;
static constexpr size_t kPacketTeam     = 7;
static constexpr size_t kPacketNameSize = 9;
static constexpr size_t kPacketName     = 10;

// The save's player table: a record for each seat, name first. The fixed part is followed by
// the forces, each three dwords and a counted list of words, then by two groups: three bytes
// and four flags, a dword behind each one that is set.
static constexpr size_t kRecordFixed    = 0x2F;
static constexpr size_t kForceFixed     = 0x10;
static constexpr size_t kForceCount     = 0x0C;
static constexpr U32    kMaxListed      = 0x10000;
static constexpr S32    kGroups         = 2;
static constexpr size_t kGroupFixed     = 3;
static constexpr S32    kGroupFlags     = 4;
static constexpr size_t kRecordStatus   = 0x20;
static constexpr size_t kRecordColour   = 0x21;     // RGB565
static constexpr size_t kRecordCountry  = 0x23;
static constexpr size_t kRecordTeam     = 0x24;

static constexpr U8     kLastStatus     = 4;
static constexpr U8     kStatusObserver = 3;        // its country is saved as 0
static constexpr S32    kTeams          = 4;
static constexpr S32    kColours        = 12;

using JoinFn    = void(__cdecl)(U32 dpid, U8* packet, S32 length);
using JoinV10Fn = void(__cdecl)(U32 dpid, U8* packet);

static JoinFn*     g_join{ nullptr };
static JoinV10Fn*  g_joinV10{ nullptr };
static const U8*   g_savedGame{ nullptr };
static const U32*  g_seatMask{ nullptr };
static const char* g_names{ nullptr };
static const U8*   g_slots{ nullptr };
static const U8*   g_colours{ nullptr };
static const char* g_savedGameFile{ nullptr };
static S32         g_forces{ 0 };

static bool IsInSave(const S32 seat)
{
    return (*g_seatMask & (1u << seat)) != 0;
}

static U32 SlotPlayer(const S32 seat)
{
    return *reinterpret_cast<const U32*>(g_slots + static_cast<size_t>(seat) * kSlotStride);
}

static std::string_view SavedName(const S32 seat)
{
    const char* const name = g_names + static_cast<size_t>(seat) * kNameCap;
    return { name, strnlen(name, kNameCap) };
}

// -1 for a save that names no seats.
static S32 ChooseSeat(const S32 own, const std::string_view name)
{
    S32 named  = -1;
    S32 free   = -1;
    S32 taken  = -1;
    bool ownFree = false;

    for (S32 seat = 0; seat < kSeats; ++seat)
    {
        if (!IsInSave(seat))
            continue;

        if (SlotPlayer(seat) != 0)
        {
            taken = seat;
            continue;
        }

        if (free < 0)
            free = seat;

        ownFree |= seat == own;

        // Players may share a name; their own save then tells which is whose.
        if (!name.empty() && SavedName(seat) == name && (named < 0 || seat == own))
            named = seat;
    }

    if (named >= 0)
        return named;

    if (ownFree)
        return own;

    // With none free, a taken seat has the game turn the player away.
    return free >= 0 ? free : taken;
}

// The lobby index of a saved colour, or -1.
static S32 ColourIndex(const U8* const record)
{
    U16 saved{};
    std::memcpy(&saved, record + kRecordColour, sizeof(saved));

    for (S32 i = 0; i < kColours; ++i)
    {
        const U8* const rgb = g_colours + i * 3;
        if (saved == (((rgb[0] & 0xF8) << 8) | ((rgb[1] & 0xFC) << 3) | (rgb[2] >> 3)))
            return i;
    }

    return -1;
}

static bool IsRecordOf(const U8* const record, const S32 seat)
{
    const char* const name = reinterpret_cast<const char*>(record);
    return std::string_view{ name, strnlen(name, kNameCap) } == SavedName(seat)
        && record[kRecordStatus] != 0 && record[kRecordStatus] <= kLastStatus
        && record[kRecordTeam] < kTeams && ColourIndex(record) >= 0;
}

// Where the record after the one at `at` starts, npos when it runs off the save.
static size_t RecordEnd(const std::string_view save, size_t at)
{
    at += kRecordFixed;

    for (S32 force = 0; force < g_forces; ++force)
    {
        if (at + kForceFixed > save.size())
            return std::string_view::npos;

        U32 listed{};
        std::memcpy(&listed, save.data() + at + kForceCount, sizeof(listed));
        if (listed > kMaxListed)
            return std::string_view::npos;

        at += kForceFixed + listed * sizeof(U16);
    }

    for (S32 group = 0; group < kGroups; ++group)
    {
        at += kGroupFixed;

        for (S32 flag = 0; flag < kGroupFlags; ++flag)
        {
            if (at >= save.size())
                return std::string_view::npos;

            at += save[at] != 0 ? 1 + sizeof(U32) : 1;
        }
    }

    return at;
}

// The wanted seat's record, if the one at `at` is the first seat's and every later seat of the
// save follows it.
static const U8* WalkTable(const std::string_view save, size_t at, const S32 first, const S32 wanted)
{
    const U8* found = nullptr;

    for (S32 seat = first; seat < kSeats; ++seat)
    {
        if (at > save.size() || save.size() - at < kRecordFixed)
            return nullptr;

        const U8* const record = reinterpret_cast<const U8*>(save.data() + at);
        if (IsInSave(seat) && !IsRecordOf(record, seat))
            return nullptr;

        if (seat == wanted)
            found = record;

        at = RecordEnd(save, at);
    }

    return found;
}

static const U8* FindRecord(const std::string_view save, const S32 wanted)
{
    S32 first = 0;
    while (first < kSeats && !IsInSave(first))
        ++first;

    const std::string_view name = first < kSeats ? SavedName(first) : std::string_view{};
    if (name.empty())
        return nullptr;

    // The table has no fixed place.
    for (size_t at = save.find(name); at != std::string_view::npos; at = save.find(name, at + 1))
    {
        if (const U8* const record = WalkTable(save, at, first, wanted))
            return record;
    }

    return nullptr;
}

// The lobby and the loading screen show the packet's; the match itself goes by the save.
static void RestoreLook(U8* const packet, const S32 seat)
{
    const std::unique_ptr<FILE, decltype(&std::fclose)> file{ _fsopen(g_savedGameFile, "rb", _SH_DENYNO), &std::fclose };
    if (file == nullptr || std::fseek(file.get(), 0, SEEK_END) != 0)
        return;

    const long size = std::ftell(file.get());
    if (size <= 0 || std::fseek(file.get(), 0, SEEK_SET) != 0)
        return;

    const std::unique_ptr<char[]> data{ new (std::nothrow) char[size] };
    if (data == nullptr || std::fread(data.get(), 1, size, file.get()) != static_cast<size_t>(size))
        return;

    const U8* const record = FindRecord({ data.get(), static_cast<size_t>(size) }, seat);
    if (record == nullptr)
        return;

    packet[kPacketColour] = static_cast<U8>(ColourIndex(record));
    packet[kPacketTeam]   = record[kRecordTeam];
    if (record[kRecordStatus] != kStatusObserver)
        packet[kPacketCountry] = record[kRecordCountry];
}

static void SeatReturningPlayer(const U32 dpid, U8* const packet, const S32 length)
{
    if (*g_savedGame == 0 || length < static_cast<S32>(kPacketName))
        return;

    const size_t nameSize = packet[kPacketNameSize];
    if (static_cast<size_t>(length) < kPacketName + nameSize)
        return;

    // A repeated request; the game answers it with the seat already given.
    for (S32 seat = 0; seat < kSeats; ++seat)
    {
        if (SlotPlayer(seat) == dpid)
            return;
    }

    const std::string_view name{ reinterpret_cast<const char*>(packet + kPacketName), nameSize };

    const S32 seat = ChooseSeat(packet[kPacketSeat], name);
    if (seat < 0)
        return;

    packet[kPacketSeat] = static_cast<U8>(seat);
    if (SlotPlayer(seat) == 0)
        RestoreLook(packet, seat);
}

static void __cdecl OnJoin(const U32 dpid, U8* const packet, const S32 length)
{
    SeatReturningPlayer(dpid, packet, length);
    g_join(dpid, packet, length);
}

// v1.0 passes no length, and trusts the packet's own.
static void __cdecl OnJoinV10(const U32 dpid, U8* const packet)
{
    SeatReturningPlayer(dpid, packet, INT_MAX);
    g_joinV10(dpid, packet);
}

FeatureSpec SavedSeats::Feature(const Layout& layout)
{
    return { "seats from a save", [a = layout](CodeEdit& code)
    {
        g_savedGame     = code.operand<const U8>(a.savedGame.operand, a.savedGame.address);
        g_slots         = code.operand<const U8>(a.slots.operand, a.slots.address);
        g_seatMask      = code.operand<const U32>(a.seatMask.operand, a.seatMask.address);
        g_names         = code.operand<const char>(a.names.operand, a.names.address);
        g_colours       = code.operand<const U8>(a.colours.operand, a.colours.address);
        g_savedGameFile = code.operand<const char>(a.savedGameFile.operand, a.savedGameFile.address);
        g_forces        = a.forces;

        if (a.joinTakesLength)
            g_join = code.branch(a.joinCall, a.join, &OnJoin);
        else
            g_joinV10 = code.branch(a.joinCall, a.join, &OnJoinV10);

        return code.apply();
    } };
}
