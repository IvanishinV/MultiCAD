#include "pch.h"
#include "AutoSave.h"

#include "GameIni.h"
#include "MapFile.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

// One address set per game dll build.
struct AutoSaveLayout
{
    // `mov ecx, netLayer; call turnCallee; call [timeGetTime]`: the end of the net
    // tick's turn branch, reached once per network turn.
    uintptr_t turnCall;
    uintptr_t turnCallee;
    uintptr_t netLayer;         // active-player mask at +0x4BC, own index at +0x4C0
    uintptr_t net;              // index -> seat at +0x04

    // The in-game Save menu's call of queueSave, cdecl (name): queues the save
    // command with a new GUID.
    uintptr_t saveMenuCall;
    uintptr_t queueSave;

    uintptr_t multiplayer;      // 1 in a multiplayer match
    uintptr_t tickCount;        // stops while paused
    uintptr_t tickPeriod;       // ms
    uintptr_t replay;           // 2 while a replay plays; 0 = no replays in this build
    uintptr_t playerTable;      // indexed by seat
};

// Resource War v2.4, shared by RWG 3.6. RW v2.3, Black Sea and Europe 2015 keep
// these addresses.
static constexpr AutoSaveLayout kAutoSaveRwV24
{
    0x0007D9E6, 0x0007E300, 0x00E048F8, 0x00E04870,
    0x000A7FC7, 0x00080950,
    0x010AEA88, 0x010AEA54, 0x010AEA84, 0x00E04F32, 0x008C2248,
};

// Battle for Black Gold, read from an unpacked dump.
static constexpr AutoSaveLayout kAutoSaveBlackGold
{
    0x0007D9B6, 0x0007E2D0, 0x00E04AA8, 0x00E04A20,
    0x000A7F97, 0x00080920,
    0x0109EC38, 0x0109EC04, 0x0109EC34, 0x00E050E2, 0x008C23F8,
};

// Stock v2.2, Hidden Stroke 2 and FMRM 2.1.5.3.
static constexpr AutoSaveLayout kAutoSaveSs2V22
{
    0x0007FAA6, 0x00080540, 0x00DD5580, 0x00DD54F8,
    0x000ABC37, 0x00083360,
    0x0106F6B0, 0x0106F67C, 0x0106F6AC, 0x00DD5BBA, 0x00892FB0,
};

// Sudden Strike Gold EN, and Gold HD v1.2.
static constexpr AutoSaveLayout kAutoSaveGoldEn
{
    0x00059501, 0x00059DA0, 0x00295620, 0x002955A0,
    0x0007B4FD, 0x0005BF20,
    0x00384450, 0x00384420, 0x0038444C, 0, 0x001FB400,
};

static constexpr AutoSaveLayout kAutoSaveGoldDeRu
{
    0x0005BB3B, 0x0005C3D0, 0x002955F0, 0x00295570,
    0x0007DFA9, 0x0005E550,
    0x00384444, 0x00384414, 0x00384440, 0, 0x001FB3C8,
};

static constexpr AutoSaveLayout kAutoSaveGoldFr
{
    0x0005BAEB, 0x0005C390, 0x00299610, 0x00299590,
    0x0007E289, 0x0005E5B0,
    0x00388464, 0x00388434, 0x00388460, 0, 0x001FF3E8,
};

static constexpr AutoSaveLayout kAutoSaveSsV12
{
    0x0005B8A1, 0x0005C140, 0x00295658, 0x002955D8,
    0x0007DF57, 0x0005E320,
    0x003844D4, 0x003844A4, 0x003844D0, 0, 0x001FB430,
};

// Sudden Strike 1.0, and HD v1.1.
static constexpr AutoSaveLayout kAutoSaveSsV10
{
    0x0004D3A1, 0x0004DC40, 0x00282D40, 0x00282CC0,
    0x0006EF17, 0x0004FD30,
    0x00370EB8, 0x00370E8C, 0x00370EB4, 0, 0x001E8C98,
};

static const AutoSaveLayout* AutoSaveLayoutFor(const GameVersion version)
{
    switch (version)
    {
    case GameVersion::SS_RW_V2_4:
    case GameVersion::SS_RW_V2_3:
    case GameVersion::SS_EUROPE_2015:
    case GameVersion::SS_BLACK_SEA:
        return &kAutoSaveRwV24;

    case GameVersion::SS_BLACK_GOLD:
        return &kAutoSaveBlackGold;

    case GameVersion::SS_2:
    case GameVersion::HS_2:
    case GameVersion::FMRM_2_1_5_3:
        return &kAutoSaveSs2V22;

    case GameVersion::SS_GOLD_EN:
    case GameVersion::SS_GOLD_HD_1_2_INT:
    case GameVersion::SS_GOLD_HD_1_2_RU:
        return &kAutoSaveGoldEn;

    case GameVersion::SS_GOLD_DE:
    case GameVersion::SS_GOLD_RU:
        return &kAutoSaveGoldDeRu;

    case GameVersion::SS_GOLD_FR:
        return &kAutoSaveGoldFr;

    case GameVersion::SS_V1_2:
        return &kAutoSaveSsV12;

    case GameVersion::SS_V1_0:
    case GameVersion::SS_HD_V1_1_RU:
        return &kAutoSaveSsV10;

    default:
        return nullptr;
    }
}

// The save made when a player's link is lost.
struct DropSaveLayout
{
    // `push edi; mov [active mask], ebx; call removePlayer`, once the others have voted the
    // player out. Every machine still in the match gets here in the same stalled turn, before
    // any of that turn's commands.
    uintptr_t removeCall;
    uintptr_t removePlayer;     // cdecl (index, reason): hands the units to a teammate
    // The save command's handler, stdcall (seat, name, id): writes the save, then
    // announces it as that seat's.
    uintptr_t saveGame;
    // The random state every machine shares, first set here from the match's seed. The dword
    // before it is each machine's own.
    uintptr_t seedRandom;
    uintptr_t randomState;
};

// Resource War v2.4, shared by RWG 3.6. Black Sea and Europe 2015 keep these addresses.
static constexpr DropSaveLayout kDropSaveRwV24
{
    0x0007E2D1, 0x0007D650, 0x000B3360, 0x00079F00, 0x00E04288,
};

static constexpr DropSaveLayout kDropSaveRwV23
{
    0x0007E2D1, 0x0007D650, 0x000B3350, 0x00079F00, 0x00E04288,
};

// Battle for Black Gold, read from an unpacked dump.
static constexpr DropSaveLayout kDropSaveBlackGold
{
    0x0007E2A1, 0x0007D620, 0x000B3330, 0x00079ED0, 0x00E04438,
};

// Stock v2.2, Hidden Stroke 2 and FMRM 2.1.5.3.
static constexpr DropSaveLayout kDropSaveSs2V22
{
    0x00080471, 0x0007F6A0, 0x000B7150, 0x0007AC70, 0x00DD4FF0,
};

// Sudden Strike Gold EN, and Gold HD v1.2.
static constexpr DropSaveLayout kDropSaveGoldEn
{
    0x00059CCA, 0x00059290, 0x00083640, 0x00056F80, 0x00295144,
};

static constexpr DropSaveLayout kDropSaveGoldDeRu
{
    0x0005C303, 0x0005B8A0, 0x00086410, 0x000594C0, 0x00295110,
};

static constexpr DropSaveLayout kDropSaveGoldFr
{
    0x0005C2C3, 0x0005B850, 0x00086810, 0x00059470, 0x00299130,
};

static constexpr DropSaveLayout kDropSaveSsV12
{
    0x0005C071, 0x0005B600, 0x00086370, 0x00059220, 0x00295178,
};

// Sudden Strike 1.0, and HD v1.1.
static constexpr DropSaveLayout kDropSaveSsV10
{
    0x0004DC11, 0x0004D100, 0x000761D0, 0x0004AF20, 0x002829E0,
};

static const DropSaveLayout* DropSaveLayoutFor(const GameVersion version)
{
    switch (version)
    {
    case GameVersion::SS_RW_V2_4:
    case GameVersion::SS_EUROPE_2015:
    case GameVersion::SS_BLACK_SEA:
        return &kDropSaveRwV24;

    case GameVersion::SS_RW_V2_3:
        return &kDropSaveRwV23;

    case GameVersion::SS_BLACK_GOLD:
        return &kDropSaveBlackGold;

    case GameVersion::SS_2:
    case GameVersion::HS_2:
    case GameVersion::FMRM_2_1_5_3:
        return &kDropSaveSs2V22;

    case GameVersion::SS_GOLD_EN:
    case GameVersion::SS_GOLD_HD_1_2_INT:
    case GameVersion::SS_GOLD_HD_1_2_RU:
        return &kDropSaveGoldEn;

    case GameVersion::SS_GOLD_DE:
    case GameVersion::SS_GOLD_RU:
        return &kDropSaveGoldDeRu;

    case GameVersion::SS_GOLD_FR:
        return &kDropSaveGoldFr;

    case GameVersion::SS_V1_2:
        return &kDropSaveSsV12;

    case GameVersion::SS_V1_0:
    case GameVersion::SS_HD_V1_1_RU:
        return &kDropSaveSsV10;

    default:
        return nullptr;
    }
}

static constexpr size_t kLayerActiveMask = 0x4BC;
static constexpr size_t kLayerLocalIndex = 0x4C0;
static constexpr size_t kNetIndexToSeat  = 0x04 / 4;

static constexpr S32    kSeats           = 12;
static constexpr size_t kPlayerStride    = 0xB5;
static constexpr size_t kPlayerNameCap   = 0x20;
static constexpr size_t kPlayerStatus    = 0x20;
static constexpr U8     kStatusPlaying   = 1;

static constexpr double kDefaultMinutes  = 5.0;
static constexpr double kMaxMinutes      = 600.0;

// "autosave 2026-12-22 14-35 <match> 4p.sms". The menu cuts a save's name at its
// first '.' and splits it at ':', so neither may appear before the extension.
static constexpr char   kPrefix[]        = "autosave ";
static constexpr size_t kPrefixLength    = sizeof(kPrefix) - 1;
static constexpr char   kStamp[]         = "dddd-dd-dd dd-dd";
static constexpr size_t kStampLength     = sizeof(kStamp) - 1;
static constexpr size_t kMaxMatchName    = 48;

// "dropped Ivan 2026-12-22 14-35 <match> 4p.sms", never trimmed.
static constexpr char   kDropPrefix[]     = "dropped ";
static constexpr size_t kDropPrefixLength = sizeof(kDropPrefix) - 1;

static constexpr size_t   kKeep          = 3;
static constexpr uint64_t kTrimEveryMs   = 30000;

using QueueSaveFn    = void(__cdecl)(const char* name);
using RemovePlayerFn = void(__cdecl)(S32 index, S32 reason);
using SaveGameFn     = void(__stdcall)(S32 seat, const char* name, const void* id);

// Read by the stub by name, so outside any namespace.
static void* g_turnCallee{ nullptr };
static void* g_turnReturn{ nullptr };

static QueueSaveFn* g_queueSave{ nullptr };
static const S32*   g_net{ nullptr };
static U32*         g_activeMask{ nullptr };
static const S32*   g_localIndex{ nullptr };
static const S32*   g_multiplayer{ nullptr };
static const U32*   g_tickCount{ nullptr };
static const U32*   g_tickPeriod{ nullptr };
static const S32*   g_replay{ nullptr };
static const U8*    g_playerTable{ nullptr };

static RemovePlayerFn* g_removePlayer{ nullptr };
static SaveGameFn*     g_saveGame{ nullptr };
static const U32*      g_randomState{ nullptr };

static uint64_t     g_intervalMs{ 0 };
static uint64_t     g_playedMs{ 0 };
static uint64_t     g_sinceTrimMs{ 0 };
static U32          g_lastTickCount{ 0 };
static bool         g_counting{ false };
static int          g_players{ 0 };
static uint64_t     g_matchStart{ 0 };
static std::string  g_matchName;
static std::string  g_saveDir;

// The tick of the last save on a drop. It stands still for as long as the match does.
static bool         g_dropSaved{ false };
static U32          g_dropSavedTick{ 0 };

static S32 SeatOf(const S32 index)
{
    if (index < 0 || index >= kSeats)
        return -1;

    const S32 seat = g_net[kNetIndexToSeat + index];
    return seat < kSeats ? seat : -1;
}

static const U8* PlayerRecord(const S32 seat)
{
    return g_playerTable + static_cast<size_t>(seat) * kPlayerStride;
}

static bool CanSend(const S32 index)
{
    const S32 seat = SeatOf(index);
    if (seat < 0 || (*g_activeMask & (1u << index)) == 0)
        return false;

    // The Save menu's own test.
    return PlayerRecord(seat)[kPlayerStatus] == kStatusPlaying;
}

// The first player still connected and playing. The game's own dead autosave picks
// the first seat; this one moves on when that player drops. A drop still being
// noticed can cost one save or double it.
static S32 SenderIndex()
{
    for (S32 index = 0; index < kSeats; ++index)
    {
        if (CanSend(index))
            return index;
    }

    return -1;
}

static int CountPlayers()
{
    int players = 0;
    for (S32 index = 0; index < kSeats; ++index)
    {
        if (CanSend(index))
            ++players;
    }

    return players;
}

static uint64_t ToU64(const FILETIME& time)
{
    return (static_cast<uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

static bool IsStampAt(const std::string& stem, const size_t at)
{
    if (stem.size() < at + kStampLength)
        return false;

    for (size_t i = 0; i < kStampLength; ++i)
    {
        const char got = stem[at + i];
        if (kStamp[i] == 'd' ? !std::isdigit(static_cast<unsigned char>(got)) : got != kStamp[i])
            return false;
    }

    return stem.size() == at + kStampLength || stem[at + kStampLength] == ' ';
}

// A name as SaveName makes it, without the extension. A player's own save that
// merely starts with "autosave" does not match.
static bool IsAutosaveStem(const std::string& stem)
{
    return _strnicmp(stem.c_str(), kPrefix, kPrefixLength) == 0 && IsStampAt(stem, kPrefixLength);
}

// Where the date and time end in a name made here, npos in any other.
static size_t StampEnd(const std::string& stem)
{
    if (IsAutosaveStem(stem))
        return kPrefixLength + kStampLength;

    if (_strnicmp(stem.c_str(), kDropPrefix, kDropPrefixLength) == 0)
    {
        for (size_t at = kDropPrefixLength; at + kStampLength <= stem.size(); ++at)
        {
            if (IsStampAt(stem, at))
                return at + kStampLength;
        }
    }

    return std::string::npos;
}

// The games draw text as UTF-8, and most crash on bytes that are not, but open files
// by the same bytes as ANSI. Only ASCII is right for both.
static std::string ToAscii(const std::string& text)
{
    // U+0430 to U+044F
    static constexpr const char* kCyrillic[]
    {
        "a", "b", "v", "g", "d", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p",
        "r", "s", "t", "u", "f", "x", "ts", "ch", "sh", "shch", "", "y", "", "e", "yu", "ya",
    };

    const int size = static_cast<int>(text.size());
    std::wstring wide(text.size(), L'\0');

    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, wide.data(), size);
    if (length <= 0)
        length = MultiByteToWideChar(CP_ACP, 0, text.data(), size, wide.data(), size);

    wide.resize(static_cast<size_t>(std::max(length, 0)));

    std::string ascii;
    for (const wchar_t c : wide)
    {
        const bool    upper = c >= 0x0410 && c < 0x0430;
        const wchar_t lower = upper ? static_cast<wchar_t>(c + 0x20) : c;

        if (lower >= 0x0430 && lower < 0x0450)
        {
            std::string latin = kCyrillic[lower - 0x0430];
            if (upper && !latin.empty())
                latin[0] = static_cast<char>(latin[0] - 'a' + 'A');

            ascii += latin;
        }
        else
        {
            constexpr UINT kUsAscii = 20127;

            char fit = '_';
            if (WideCharToMultiByte(kUsAscii, 0, &c, 1, &fit, 1, "_", nullptr) != 1)
                fit = '_';

            ascii += fit;
        }
    }

    return ascii;
}

// Fit for a file name the menu can show.
static std::string CleanName(std::string name, const size_t maxLength)
{
    name = ToAscii(name);

    for (char& c : name)
    {
        if (static_cast<unsigned char>(c) < 0x20 || std::strchr("\\/:*?\"<>|.%", c) != nullptr)
            c = '_';
    }

    if (name.size() > maxLength)
        name.resize(maxLength);

    const size_t first = name.find_first_not_of(' ');
    const size_t last  = name.find_last_not_of(' ');
    return first == std::string::npos ? std::string{} : name.substr(first, last - first + 1);
}

static std::string Stem(std::string file)
{
    const size_t dot = file.find_last_of('.');
    if (dot != std::string::npos)
        file.resize(dot);

    return file;
}

// The map, or for a resumed match the save it came from: the match name in a save
// made here, any other save's whole name.
static std::string MatchNameFrom(const std::string& file)
{
    std::string name = Stem(file);

    if (const size_t stampEnd = StampEnd(name); stampEnd != std::string::npos)
    {
        name.erase(0, std::min(name.size(), stampEnd + 1));

        const size_t space = name.find_last_of(' ');
        const std::string last = space == std::string::npos ? name : name.substr(space + 1);
        const bool players = last.size() >= 2 && (last.back() == 'p' || last.back() == 'P')
            && std::all_of(last.begin(), last.end() - 1, [](const char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });

        if (players)
            name.resize(space == std::string::npos ? 0 : space);
    }

    return CleanName(std::move(name), kMaxMatchName);
}

// "2026-12-22 14-35 <match> 4p.sms"
static std::string StampedName()
{
    SYSTEMTIME now{};
    GetLocalTime(&now);

    char stamp[kStampLength + 8];
    std::snprintf(stamp, sizeof(stamp), "%04u-%02u-%02u %02u-%02u",
                  now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute);

    std::string name = stamp;
    if (!g_matchName.empty())
        name += ' ' + g_matchName;

    if (g_players > 0)
        name += ' ' + std::to_string(g_players) + 'p';

    return name + ".sms";
}

// Every machine writes the name the sender picked, its clock included.
static std::string SaveName()
{
    return kPrefix + StampedName();
}

// Each machine picks its own: the lobby pairs saves by their ID, not their name.
static std::string DropSaveName(const S32 seat)
{
    const char* const player = reinterpret_cast<const char*>(PlayerRecord(seat));

    std::string name = CleanName(std::string(player, strnlen(player, kPlayerNameCap)), kPlayerNameCap);
    if (!name.empty())
        name += ' ';

    return kDropPrefix + name + StampedName();
}

// This match's autosaves past the newest few, from this machine's folder. Those
// written before the match started are left alone, whichever match they are from.
static void TrimAutosaves()
{
    if (g_saveDir.empty())
        return;

    WIN32_FIND_DATAA found{};
    const HANDLE search = FindFirstFileA((g_saveDir + kPrefix + "*.sms").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE)
        return;

    std::vector<std::pair<uint64_t, std::string>> ours;
    do
    {
        const uint64_t written = ToU64(found.ftLastWriteTime);
        const std::string file = found.cFileName;

        if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 && written >= g_matchStart
            && MapFile::IsMultiplayerSave(file.c_str()) && IsAutosaveStem(Stem(file)))
        {
            ours.emplace_back(written, file);
        }
    }
    while (FindNextFileA(search, &found));

    FindClose(search);

    if (ours.size() <= kKeep)
        return;

    std::sort(ours.begin(), ours.end(), [](const auto& a, const auto& b) { return a.first > b.first; });

    for (size_t i = kKeep; i < ours.size(); ++i)
        DeleteFileA((g_saveDir + ours[i].second).c_str());
}

static __declspec(noinline) void __cdecl OnNetTurn()
{
    if (*g_multiplayer != 1 || (g_replay != nullptr && *g_replay == 2))
        return;

    const U32 ticks = *g_tickCount;

    uint64_t played = 0;
    if (!g_counting)
        g_players = CountPlayers();
    else if (ticks > g_lastTickCount)
        played = static_cast<uint64_t>(ticks - g_lastTickCount) * *g_tickPeriod;

    g_lastTickCount = ticks;
    g_counting      = true;

    // On every machine, whoever sends: the saves land in every player's folder.
    g_sinceTrimMs += played;
    if (g_sinceTrimMs >= kTrimEveryMs)
    {
        g_sinceTrimMs = 0;
        TrimAutosaves();
    }

    if (g_intervalMs == 0)
        return;

    g_playedMs += played;
    if (g_playedMs < g_intervalMs)
        return;

    // Every machine restarts the count, so whoever takes over from a dropped
    // sender keeps the cadence.
    g_playedMs = 0;

    if (SenderIndex() != *g_localIndex)
        return;

    g_queueSave(SaveName().c_str());
}

// Saves the match while the player's units are still theirs. Written by each machine
// for itself: nothing can be sent to the others mid-stall.
static void SaveBeforeDrop(const S32 index)
{
    if (g_intervalMs == 0 || *g_multiplayer != 1)
        return;

    // Others dropped in the same stall are in its first save. A later one would have
    // the first player's units given away.
    const U32 tick = *g_tickCount;
    if (g_dropSaved && tick == g_dropSavedTick)
        return;

    // A player already out of the match has nothing to come back to.
    const S32 seat  = SeatOf(index);
    const S32 local = SeatOf(*g_localIndex);
    if (seat < 0 || local < 0 || PlayerRecord(seat)[kPlayerStatus] != kStatusPlaying)
        return;

    g_dropSaved     = true;
    g_dropSavedTick = tick;

    // The player's own bit is already cleared. The mask is saved as the seats that may
    // be taken again.
    const U32 mask      = *g_activeMask;
    const U32 connected = mask | (1u << index);

    // The lobby takes two saves with one ID for the same save. These are equal on the
    // machines whose match is, so they agree without sending it.
    const U32 id[4]{ 0x4441434D, connected, *g_randomState, tick };     // "MCAD"

    const std::string name = DropSaveName(seat);

    *g_activeMask = connected;
    g_saveGame(local, name.c_str(), id);
    *g_activeMask = mask;
}

static void __cdecl OnPlayerDropped(const S32 index, const S32 reason)
{
    SaveBeforeDrop(index);
    g_removePlayer(index, reason);
}

// In place of `call turnCallee`. What follows reads the clock, so nothing it
// returns is needed.
static __declspec(naked) void TurnStub()
{
    __asm
    {
        call    dword ptr [g_turnCallee]
        call    OnNetTurn
        jmp     dword ptr [g_turnReturn]
    }
}

// Minutes, fractions allowed. from_chars, unlike strtod, reads '.' whatever the
// locale.
static uint64_t ReadIntervalMs()
{
    const std::string value = GameIni::Read("Game", "AutoSaveMinutes");

    double minutes = kDefaultMinutes;
    if (!value.empty())
    {
        minutes = 0.0;
        std::from_chars(value.data(), value.data() + value.size(), minutes);
    }

    if (!(minutes > 0.0))
        return 0;

    return static_cast<uint64_t>(std::min(minutes, kMaxMinutes) * 60000.0);
}

// [Game] Saves, as the exe left it for the current profile: relative to the game.
static std::string ReadSaveDir()
{
    std::string dir = GameIni::Read("Game", "Saves");
    if (dir.empty())
        return dir;

    const bool absolute = dir.size() > 1 && (dir[1] == ':' || (dir[0] == '\\' && dir[1] == '\\'));
    if (!absolute)
        dir = GameIni::Dir() + "\\" + dir;

    if (dir.back() != '\\' && dir.back() != '/')
        dir += '\\';

    return dir;
}

static constexpr U8 kCall = 0xE8;
static constexpr U8 kJump = 0xE9;

static bool IsCallTo(const U8* const site, const void* const callee)
{
    return site[0] == kCall
        && site + 5 + *reinterpret_cast<const int32_t*>(site + 1) == callee;
}

static bool WriteBranch(U8* const site, const U8 opcode, const void* const stub)
{
    constexpr size_t kJumpSize = 5;

    DWORD oldProtect{};
    if (!VirtualProtect(site, kJumpSize, PAGE_EXECUTE_READWRITE, &oldProtect))
        return false;

    site[0] = opcode;
    *reinterpret_cast<int32_t*>(site + 1) = static_cast<int32_t>(
        reinterpret_cast<intptr_t>(stub) - reinterpret_cast<intptr_t>(site) - static_cast<intptr_t>(kJumpSize));

    VirtualProtect(site, kJumpSize, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), site, kJumpSize);

    return true;
}

static void Trace(const char* const message)
{
#ifdef _DEBUG
    OutputDebugStringA(message);
#else
    (void)message;
#endif
}

static U32 ImmediateAt(const U8* const code)
{
    return *reinterpret_cast<const U32*>(code);
}

// After Install's own addresses are set. The addresses in the code must be those
// expected, which vouches for the data too.
static bool InstallDropSave(GameGlobals& globals, const GameVersion version)
{
    g_dropSaved = false;

    const DropSaveLayout* layout = DropSaveLayoutFor(version);
    if (layout == nullptr)
        return false;

    U8* const  removeCall   = globals.getPtr<U8>(layout->removeCall);
    U8* const  removePlayer = globals.getPtr<U8>(layout->removePlayer);
    U8* const  saveGame     = globals.getPtr<U8>(layout->saveGame);
    const U8* const  seedRandom  = globals.getPtr<const U8>(layout->seedRandom);
    const U32* const randomState = globals.getPtr<const U32>(layout->randomState);

    // Where the operands below are, whatever the build.
    constexpr size_t kTableInSaveGame   = 0x0D;
    constexpr size_t kStateInSeedRandom = 0x0D;

    if (removeCall[-7] != 0x57 || removeCall[-6] != 0x89 || removeCall[-5] != 0x1D
        || ImmediateAt(removeCall - 4) != reinterpret_cast<uintptr_t>(g_activeMask)
        || !IsCallTo(removeCall, removePlayer)
        || saveGame[0] != 0x8B || saveGame[2] != 0x24 || saveGame[3] != 0x04
        || ImmediateAt(saveGame + kTableInSaveGame) != reinterpret_cast<uintptr_t>(g_playerTable)
        || seedRandom[kStateInSeedRandom - 1] != 0xA3
        || ImmediateAt(seedRandom + kStateInSeedRandom) != reinterpret_cast<uintptr_t>(randomState))
    {
        Trace("[MultiCAD] save on drop: the patched code does not match\n");
        return false;
    }

    g_removePlayer = reinterpret_cast<RemovePlayerFn*>(removePlayer);
    g_saveGame     = reinterpret_cast<SaveGameFn*>(saveGame);
    g_randomState  = randomState;

    return WriteBranch(removeCall, kCall, reinterpret_cast<const void*>(&OnPlayerDropped));
}

namespace AutoSave
{
    bool Install(GameGlobals& globals, const GameVersion version)
    {
        // Taken whatever happens next, so a later match cannot inherit it.
        const std::string gameFile = MapFile::TakeLastGameFile();

        // Hooked even at 0: this machine then sends none, but still trims what
        // others send.
        const uint64_t intervalMs = ReadIntervalMs();

        const AutoSaveLayout* layout = AutoSaveLayoutFor(version);
        if (layout == nullptr)
            return false;

        U8* const   turnCall     = globals.getPtr<U8>(layout->turnCall);
        U8* const   turnCallee   = globals.getPtr<U8>(layout->turnCallee);
        U8* const   netLayer     = globals.getPtr<U8>(layout->netLayer);
        U8* const   saveMenuCall = globals.getPtr<U8>(layout->saveMenuCall);
        U8* const   queueSave    = globals.getPtr<U8>(layout->queueSave);

        // The layer's address is relocated into the `mov ecx` before the call, so a
        // match also vouches for the data addresses.
        const bool layerMatches = turnCall[-5] == 0xB9
            && *reinterpret_cast<const U32*>(turnCall - 4) == reinterpret_cast<uintptr_t>(netLayer);

        if (!layerMatches
            || !IsCallTo(turnCall, turnCallee)
            || turnCall[5] != 0xFF || turnCall[6] != 0x15
            || !IsCallTo(saveMenuCall, queueSave))
        {
            Trace("[MultiCAD] autosave: the patched code does not match\n");
            return false;
        }

        g_turnCallee  = turnCallee;
        g_turnReturn  = turnCall + 5;
        g_queueSave   = reinterpret_cast<QueueSaveFn*>(queueSave);
        g_net         = globals.getPtr<const S32>(layout->net);
        g_activeMask  = reinterpret_cast<U32*>(netLayer + kLayerActiveMask);
        g_localIndex  = reinterpret_cast<const S32*>(netLayer + kLayerLocalIndex);
        g_multiplayer = globals.getPtr<const S32>(layout->multiplayer);
        g_tickCount   = globals.getPtr<const U32>(layout->tickCount);
        g_tickPeriod  = globals.getPtr<const U32>(layout->tickPeriod);
        g_replay      = layout->replay != 0 ? globals.getPtr<const S32>(layout->replay) : nullptr;
        g_playerTable = globals.getPtr<const U8>(layout->playerTable);

        FILETIME now{};
        GetSystemTimeAsFileTime(&now);

        g_intervalMs    = intervalMs;
        g_playedMs      = 0;
        g_sinceTrimMs   = 0;
        g_lastTickCount = 0;
        g_counting      = false;
        g_players       = 0;
        g_matchStart    = ToU64(now);
        g_matchName     = MatchNameFrom(gameFile);
        g_saveDir       = ReadSaveDir();

        InstallDropSave(globals, version);

        return WriteBranch(turnCall, kJump, reinterpret_cast<const void*>(&TurnStub));
    }
}
