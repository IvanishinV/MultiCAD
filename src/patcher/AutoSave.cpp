#include "pch.h"
#include "AutoSave.h"

#include "CodeEdit.h"
#include "GameIni.h"
#include "MapFile.h"
#include "SaveNames.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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

using TurnFn         = void(__fastcall)(void* netLayer);     // __thiscall in the game
using QueueSaveFn    = void(__cdecl)(const char* name);
using RemovePlayerFn = void(__cdecl)(S32 index, S32 reason);
using SaveGameFn     = void(__stdcall)(S32 seat, const char* name, const void* id);

// Empty while the autosave is off.
static std::optional<AutoSave::Layout> g_layout;

static TurnFn*      g_turn{ nullptr };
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

// Fit for a file name the menu can show.
static std::string CleanName(std::string name, const size_t maxLength)
{
    name = SaveNames::ToAscii(name);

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

static void OnNetTurn()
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

static void __fastcall Turn(void* const netLayer)
{
    g_turn(netLayer);
    OnNetTurn();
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

std::string AutoSave::MapOf(const std::string& save)
{
    if (StampEnd(Stem(save)) == std::string::npos)
        return {};

    const std::string wanted = MatchNameFrom(save);
    if (wanted.empty())
        return {};

    // SS2 based games have the first key, SS1 based the second.
    std::string dir = GameIni::Read("Game", "MultiPrefix");
    if (dir.empty())
        dir = GameIni::Read("Game", "MultiMapDir");

    WIN32_FIND_DATAA found{};
    const HANDLE search = FindFirstFileA((dir + "*.smm").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE)
        return {};

    std::string map;
    int fits = 0;
    do
    {
        // Spelled as the save spells it, which can make two maps look the same.
        const std::string name = MapFile::MapName(found.cFileName);
        if (!name.empty() && _stricmp(CleanName(name, kMaxMatchName).c_str(), wanted.c_str()) == 0)
        {
            map = name;
            ++fits;
        }
    }
    while (FindNextFileA(search, &found));

    FindClose(search);

    return fits == 1 ? map : std::string{};
}

FeatureSpec AutoSave::Feature(const Layout& layout)
{
    return { "autosave", [a = layout](CodeEdit& code)
    {
        // Taken whatever happens next, so a later match cannot inherit it.
        const std::string gameFile = MapFile::TakeLastGameFile();

        FILETIME now{};
        GetSystemTimeAsFileTime(&now);

        g_intervalMs    = ReadIntervalMs();
        g_playedMs      = 0;
        g_sinceTrimMs   = 0;
        g_lastTickCount = 0;
        g_counting      = false;
        g_players       = 0;
        g_matchStart    = ToU64(now);
        g_matchName     = MatchNameFrom(gameFile);
        g_saveDir       = ReadSaveDir();

        U8* const netLayer = code.operand<U8>(a.turnCall - 4, a.netLayer);

        g_turn        = code.branch(a.turnCall, a.turn, &Turn);
        g_queueSave   = code.branch<QueueSaveFn>(a.saveMenuCall, a.queueSave);
        g_net         = code.at<const S32>(a.net);
        g_activeMask  = reinterpret_cast<U32*>(netLayer + kLayerActiveMask);
        g_localIndex  = reinterpret_cast<const S32*>(netLayer + kLayerLocalIndex);
        g_multiplayer = code.at<const S32>(a.multiplayer);
        g_tickCount   = code.at<const U32>(a.tickCount);
        g_tickPeriod  = code.at<const U32>(a.tickPeriod);
        g_replay      = a.replay != 0 ? code.at<const S32>(a.replay) : nullptr;
        g_playerTable = code.at<const U8>(a.playerTable);

        // Hooked even at 0: this machine then sends none, but still trims what
        // others send.
        const char* const state = code.apply();
        g_layout = code.ok() ? std::optional(a) : std::nullopt;
        return g_layout && g_intervalMs == 0 ? "off in the ini, still deletes old autosaves" : state;
    } };
}

FeatureSpec AutoSave::DropFeature(const DropLayout& layout)
{
    return { "save when a player drops", [a = layout](CodeEdit& code)
    {
        g_dropSaved = false;

        if (!g_layout || g_intervalMs == 0)
            return "off, as the autosave is";

        code.operand<U32>(a.removeCall - 4, g_layout->netLayer + kLayerActiveMask);
        code.operand<U8>(a.saveGame + 0x0D, g_layout->playerTable);

        g_removePlayer = code.branch(a.removeCall, a.removePlayer, &OnPlayerDropped);
        g_saveGame     = code.at<SaveGameFn>(a.saveGame);
        g_randomState  = code.operand<U32>(a.seedRandom + 0x0D, a.randomState);

        return code.apply();
    } };
}
