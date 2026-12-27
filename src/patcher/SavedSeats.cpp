#include "pch.h"
#include "SavedSeats.h"

#include "Log.h"

#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <share.h>
#include <string_view>

// Data, and an operand in the code that names it, which vouches for it.
struct DataRef
{
    uintptr_t operand;
    uintptr_t address;
};

// One address set per menu dll build.
struct SavedSeatsLayout
{
    // The host's packet dispatch: a call, or in Gold EN and FR a jump, to join.
    uintptr_t joinCall;
    uintptr_t join;             // cdecl; seats a player where their packet asks

    DataRef savedGame;          // byte, hosting a save
    DataRef slots;              // the lobby's: DPID at +0, 0 = free
    DataRef seatMask;           // the save's: bit n = seat n may be taken again
    DataRef names;              // the save's, by seat
    DataRef colours;            // RGB, by lobby colour index
    DataRef savedGameFile;      // where the menu unpacks the save when the host opens it

    S32  forces;                // in a player's record in the save
    bool joinTakesLength;
};

// Resource War v2.4, shared by RWG 3.6.
static constexpr SavedSeatsLayout kSavedSeatsRwV24
{
    0x0002240E, 0x000218E0,
    { 0x0002192D, 0x000A88F3 }, { 0x000219BD, 0x000B1600 },
    { 0x00013F2A, 0x000A8743 }, { 0x00013F96, 0x000A876F },
    { 0x00019DAA, 0x00097358 }, { 0x000272D9, 0x00099730 },
    5, true,
};

// Resource War v2.3, shared by Battle for Black Gold.
static constexpr SavedSeatsLayout kSavedSeatsRwV23
{
    0x000224DE, 0x000219B0,
    { 0x000219FD, 0x000A8873 }, { 0x00021A8D, 0x000B1580 },
    { 0x0001400A, 0x000A86C3 }, { 0x00014076, 0x000A86EF },
    { 0x00019E7A, 0x00097358 }, { 0x000273A9, 0x00099730 },
    5, true,
};

// Stock v2.2, Hidden Stroke 2, FMRM 2.1.5.3, Europe 2015 and Black Sea.
static constexpr SavedSeatsLayout kSavedSeatsSs2V22
{
    0x00021C4E, 0x00021120,
    { 0x0002116D, 0x000AA7D3 }, { 0x000211FD, 0x000B34E0 },
    { 0x0001383A, 0x000AA623 }, { 0x000138A6, 0x000AA64F },
    { 0x00019675, 0x00097358 }, { 0x000269F9, 0x000996E0 },
    5, true,
};

// Sudden Strike Gold EN and DE, and Gold HD v1.2.
static constexpr SavedSeatsLayout kSavedSeatsGoldEn
{
    0x0001BC48, 0x0001B270,
    { 0x0001B2B7, 0x000487C5 }, { 0x0001B35F, 0x00047428 },
    { 0x0001136C, 0x0004861D }, { 0x000113D8, 0x00048645 },
    { 0x000141A4, 0x0003F3E4 }, { 0x0001868D, 0x0003FFB0 },
    4, true,
};

static constexpr SavedSeatsLayout kSavedSeatsGoldFr
{
    0x0001BD98, 0x0001B3C0,
    { 0x0001B407, 0x000487D5 }, { 0x0001B4AF, 0x00047438 },
    { 0x000113EA, 0x0004862D }, { 0x00011456, 0x00048655 },
    { 0x00014286, 0x0003F3E4 }, { 0x000187DD, 0x0003FFB0 },
    4, true,
};

static constexpr SavedSeatsLayout kSavedSeatsGoldRu
{
    0x0001CA9E, 0x0001C060,
    { 0x0001C0A7, 0x000467CD }, { 0x0001C13A, 0x00045430 },
    { 0x00011B7A, 0x00046625 }, { 0x00011BE6, 0x0004664D },
    { 0x00014AA5, 0x0003F410 }, { 0x0001940D, 0x0003FFD8 },
    4, true,
};

static constexpr SavedSeatsLayout kSavedSeatsSsV12
{
    0x0001638E, 0x00015A20,
    { 0x00015A5D, 0x0003E175 }, { 0x00015AFF, 0x0003CE10 },
    { 0x0000BCD4, 0x0003DFE1 }, { 0x0000BD40, 0x0003DFF5 },
    { 0x0000E932, 0x000373A0 }, { 0x00012E2D, 0x00037AAC },
    4, true,
};

// Sudden Strike 1.0, and HD v1.1.
static constexpr SavedSeatsLayout kSavedSeatsSsV10
{
    0x000150D8, 0x000147B0,
    { 0x000147E4, 0x0003AA4D }, { 0x00014881, 0x000396E8 },
    { 0x0000B224, 0x0003A8B9 }, { 0x0000B290, 0x0003A8CD },
    { 0x0000DAFC, 0x00034390 }, { 0x00011C5D, 0x000349B8 },
    4, false,
};

static const SavedSeatsLayout* SavedSeatsLayoutFor(const GameVersion version)
{
    switch (version)
    {
    case GameVersion::SS_RW_V2_4:
        return &kSavedSeatsRwV24;

    case GameVersion::SS_RW_V2_3:
        return &kSavedSeatsRwV23;

    case GameVersion::SS_2:
    case GameVersion::HS_2:
    case GameVersion::FMRM_2_1_5_3:
    case GameVersion::SS_EUROPE_2015:
        return &kSavedSeatsSs2V22;

    case GameVersion::SS_GOLD_EN:
    case GameVersion::SS_GOLD_HD_1_2_INT:
    case GameVersion::SS_GOLD_HD_1_2_RU:
        return &kSavedSeatsGoldEn;

    case GameVersion::SS_GOLD_FR:
        return &kSavedSeatsGoldFr;

    case GameVersion::SS_GOLD_RU:
        return &kSavedSeatsGoldRu;

    case GameVersion::SS_V1_2:
        return &kSavedSeatsSsV12;

    case GameVersion::SS_V1_0:
    case GameVersion::SS_HD_V1_1_RU:
    case GameVersion::SS_HD_V1_1_EN:
        return &kSavedSeatsSsV10;

    default:
        return nullptr;
    }
}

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

static void*       g_join{ nullptr };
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
    reinterpret_cast<JoinFn*>(g_join)(dpid, packet, length);
}

// v1.0 passes no length, and trusts the packet's own.
static void __cdecl OnJoinV10(const U32 dpid, U8* const packet)
{
    SeatReturningPlayer(dpid, packet, INT_MAX);
    reinterpret_cast<JoinV10Fn*>(g_join)(dpid, packet);
}

static bool IsBranchTo(const U8* const site, const void* const callee)
{
    return (site[0] == 0xE8 || site[0] == 0xE9)
        && site + 5 + *reinterpret_cast<const int32_t*>(site + 1) == callee;
}

// Keeps the opcode, a call or a jump.
static bool Redirect(U8* const site, const void* const callee)
{
    constexpr size_t kCallSize = 5;

    DWORD oldProtect{};
    if (!VirtualProtect(site, kCallSize, PAGE_EXECUTE_READWRITE, &oldProtect))
        return false;

    *reinterpret_cast<int32_t*>(site + 1) = static_cast<int32_t>(
        reinterpret_cast<intptr_t>(callee) - reinterpret_cast<intptr_t>(site) - static_cast<intptr_t>(kCallSize));

    VirtualProtect(site, kCallSize, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), site, kCallSize);

    return true;
}

// Null unless the code names the address.
template <typename T>
static T* Verified(GameGlobals& globals, const DataRef& ref)
{
    T* const data = globals.getPtr<T>(ref.address);
    const U32 named = *globals.getPtr<const U32>(ref.operand);
    return named == reinterpret_cast<uintptr_t>(data) ? data : nullptr;
}

namespace SavedSeats
{
    bool Install(GameGlobals& globals, const GameVersion version)
    {
        const SavedSeatsLayout* const layout = SavedSeatsLayoutFor(version);
        if (layout == nullptr)
        {
            Log::Write("seats from a save: off, not available for this game version");
            return false;
        }

        U8* const joinCall = globals.getPtr<U8>(layout->joinCall);
        U8* const join     = globals.getPtr<U8>(layout->join);

        g_join          = join;
        g_savedGame     = Verified<const U8>(globals, layout->savedGame);
        g_slots         = Verified<const U8>(globals, layout->slots);
        g_seatMask      = Verified<const U32>(globals, layout->seatMask);
        g_names         = Verified<const char>(globals, layout->names);
        g_colours       = Verified<const U8>(globals, layout->colours);
        g_savedGameFile = Verified<const char>(globals, layout->savedGameFile);
        g_forces        = layout->forces;

        if (!IsBranchTo(joinCall, join)
            || g_savedGame == nullptr || g_slots == nullptr || g_seatMask == nullptr
            || g_names == nullptr || g_colours == nullptr || g_savedGameFile == nullptr)
        {
            Log::Write("seats from a save: off, the menu code does not match");
            return false;
        }

        return Redirect(joinCall, layout->joinTakesLength
            ? reinterpret_cast<const void*>(&OnJoin)
            : reinterpret_cast<const void*>(&OnJoinV10));
    }
}
