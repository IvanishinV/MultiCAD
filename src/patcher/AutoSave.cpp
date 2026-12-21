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

static constexpr size_t kLayerActiveMask = 0x4BC;
static constexpr size_t kLayerLocalIndex = 0x4C0;
static constexpr size_t kNetIndexToSeat  = 0x04 / 4;

static constexpr S32    kSeats           = 12;
static constexpr size_t kPlayerStride    = 0xB5;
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

static constexpr size_t   kKeep          = 3;
static constexpr uint64_t kTrimEveryMs   = 30000;

using QueueSaveFn = void(__cdecl)(const char* name);

// Read by the stub by name, so outside any namespace.
static void* g_turnCallee{ nullptr };
static void* g_turnReturn{ nullptr };

static QueueSaveFn* g_queueSave{ nullptr };
static const S32*   g_net{ nullptr };
static const U32*   g_activeMask{ nullptr };
static const S32*   g_localIndex{ nullptr };
static const S32*   g_multiplayer{ nullptr };
static const U32*   g_tickCount{ nullptr };
static const U32*   g_tickPeriod{ nullptr };
static const S32*   g_replay{ nullptr };
static const U8*    g_playerTable{ nullptr };

static uint64_t     g_intervalMs{ 0 };
static uint64_t     g_playedMs{ 0 };
static uint64_t     g_sinceTrimMs{ 0 };
static U32          g_lastTickCount{ 0 };
static bool         g_counting{ false };
static int          g_players{ 0 };
static uint64_t     g_matchStart{ 0 };
static std::string  g_matchName;
static std::string  g_saveDir;

static bool CanSend(const S32 index)
{
    if (index < 0 || index >= kSeats || (*g_activeMask & (1u << index)) == 0)
        return false;

    const S32 seat = g_net[kNetIndexToSeat + index];
    if (seat < 0 || seat >= kSeats)
        return false;

    // The Save menu's own test.
    return g_playerTable[static_cast<size_t>(seat) * kPlayerStride + kPlayerStatus] == kStatusPlaying;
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

// A name as SaveName makes it, without the extension. A player's own save that
// merely starts with "autosave" does not match.
static bool IsAutosaveStem(const std::string& stem)
{
    if (stem.size() < kPrefixLength + kStampLength || _strnicmp(stem.c_str(), kPrefix, kPrefixLength) != 0)
        return false;

    for (size_t i = 0; i < kStampLength; ++i)
    {
        const char got = stem[kPrefixLength + i];
        if (kStamp[i] == 'd' ? !std::isdigit(static_cast<unsigned char>(got)) : got != kStamp[i])
            return false;
    }

    return stem.size() == kPrefixLength + kStampLength || stem[kPrefixLength + kStampLength] == ' ';
}

static std::string Stem(std::string file)
{
    const size_t dot = file.find_last_of('.');
    if (dot != std::string::npos)
        file.resize(dot);

    return file;
}

// The map, or for a resumed match the save it came from: an autosave's own match
// name, any other save's whole name.
static std::string MatchNameFrom(const std::string& file)
{
    std::string name = Stem(file);

    if (IsAutosaveStem(name))
    {
        name.erase(0, std::min(name.size(), kPrefixLength + kStampLength + 1));

        const size_t space = name.find_last_of(' ');
        const std::string last = space == std::string::npos ? name : name.substr(space + 1);
        const bool players = last.size() >= 2 && (last.back() == 'p' || last.back() == 'P')
            && std::all_of(last.begin(), last.end() - 1, [](const char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });

        if (players)
            name.resize(space == std::string::npos ? 0 : space);
    }

    for (char& c : name)
    {
        if (static_cast<unsigned char>(c) < 0x20 || std::strchr("\\/:*?\"<>|.%", c) != nullptr)
            c = '_';
    }

    if (name.size() > kMaxMatchName)
        name.resize(kMaxMatchName);

    const size_t first = name.find_first_not_of(' ');
    const size_t last  = name.find_last_not_of(' ');
    return first == std::string::npos ? std::string{} : name.substr(first, last - first + 1);
}

// Every machine writes the name the sender picked, its clock included.
static std::string SaveName()
{
    SYSTEMTIME now{};
    GetLocalTime(&now);

    char stamp[kStampLength + 8];
    std::snprintf(stamp, sizeof(stamp), "%04u-%02u-%02u %02u-%02u",
                  now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute);

    std::string name = kPrefix;
    name += stamp;

    if (!g_matchName.empty())
        name += ' ' + g_matchName;

    if (g_players > 0)
        name += ' ' + std::to_string(g_players) + 'p';

    return name + ".sms";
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

static bool IsCallTo(const U8* const site, const void* const callee)
{
    return site[0] == 0xE8
        && site + 5 + *reinterpret_cast<const int32_t*>(site + 1) == callee;
}

static bool WriteJump(U8* const site, const void* const stub)
{
    constexpr size_t kJumpSize = 5;

    DWORD oldProtect{};
    if (!VirtualProtect(site, kJumpSize, PAGE_EXECUTE_READWRITE, &oldProtect))
        return false;

    site[0] = 0xE9;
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
        g_activeMask  = reinterpret_cast<const U32*>(netLayer + kLayerActiveMask);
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

        return WriteJump(turnCall, reinterpret_cast<const void*>(&TurnStub));
    }
}
