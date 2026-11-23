#include "pch.h"
#include "LobbyNotifier.h"

#include "GameIni.h"
#include "StatsReporter.h"
#include "version.h"

#include <array>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

namespace
{
    // Join hands out slots 0..11 only, though the tables have 16 entries.
    constexpr size_t kSlots = 12;

    // Server records use the 2.4 lobby record layout.
    constexpr size_t kRecordStride = 0x7B;
    constexpr size_t kOffName      = 0x00;
    constexpr size_t kNameCap      = 0x20;
    constexpr size_t kOffNation    = 0x76;
    constexpr size_t kOffTeam      = 0x78;
    constexpr size_t kOffReady     = 0x79;

    constexpr size_t kSlotStride   = 0x20;   // DPID at +0
    constexpr size_t kHostMapCap   = 0x100;

    // The lobby's map name label and its text, the same in both builds.
    constexpr size_t kOffNameLabel = 0x55;
    constexpr size_t kOffLabelText = 0x09;

    constexpr U8 kUnset    = 0xFF;
    constexpr S32 kObserver = 10;            // the sixth entry of the nation selector

    // The settings block, by dword.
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

    constexpr S32 kFlagNeverReset     = 1;
    constexpr S32 kFlagAlwaysReset    = 2;
    constexpr S32 kFlagScorePerPlayer = 4;

    // 'created' waits for the map to load; one that never loads goes out this late.
    constexpr ULONGLONG kSettleMs = 3000;

    // At most one notice per lobby this often, however busy the lobby is.
    constexpr ULONGLONG kMinIntervalMs = 2000;

    // An unchanged lobby still says it is there, so a server can drop one whose
    // host crashed or was closed from the lobby - neither sends 'closed'.
    constexpr ULONGLONG kHeartbeatMs = 60000;

    constexpr size_t kMaxQueued = 16;
    constexpr size_t kMaxText   = Stats::kMaxNameLength;

    S32 ReadS32(const void* address)
    {
        S32 value = 0;
        std::memcpy(&value, address, sizeof(value));
        return value;
    }

    std::string ReadText(const char* text, const size_t cap)
    {
        return std::string(text, strnlen(text, cap));
    }

    struct Seat
    {
        bool        taken{ false };
        bool        closed{ false };
        std::string name;               // ANSI
        S32         country{ -1 };      // -1 unchosen, 10 observer
        S32         team{ -1 };         // -1 unchosen
        bool        ready{ false };

        bool operator==(const Seat&) const = default;
    };

    struct Picture
    {
        std::array<Seat, kSlots>       seats{};
        std::array<S32, kSettingCount> settings{};

        // min/max players, min/max teams; zero until the map widget has loaded.
        std::array<S32, 4> limits{};

        bool operator==(const Picture&) const = default;
    };

    Picture TakePicture(GameGlobals& globals, const Lobby::LobbyLayout& layout, const void* lobby)
    {
        Picture picture;

        std::memcpy(picture.settings.data(), globals.getPtr<const U8>(layout.settingsRva),
                    sizeof(picture.settings));

        const auto closedMask = static_cast<uint32_t>(picture.settings[kClosedMask]);

        const U8* const slots   = globals.getPtr<const U8>(layout.serverSlotsRva);
        const U8* const records = globals.getPtr<const U8>(layout.serverRecordsRva);

        for (size_t slot = 0; slot < kSlots; ++slot)
        {
            Seat& seat = picture.seats[slot];

            seat.closed = ((closedMask >> slot) & 1u) != 0;
            seat.taken  = ReadS32(slots + slot * kSlotStride) != 0;

            if (!seat.taken)
                continue;

            const U8* const record = records + slot * kRecordStride;

            seat.name    = ReadText(reinterpret_cast<const char*>(record + kOffName), kNameCap);
            seat.country = record[kOffNation] == kUnset ? -1 : static_cast<S32>(record[kOffNation]);
            seat.team    = record[kOffTeam]   == kUnset ? -1 : static_cast<S32>(record[kOffTeam]);
            seat.ready   = record[kOffReady] != 0;
        }

        if (lobby != nullptr)
        {
            const U8* widget = nullptr;
            std::memcpy(&widget, static_cast<const U8*>(lobby) + layout.mapWidgetOffset, sizeof(widget));

            if (widget != nullptr)
                std::memcpy(picture.limits.data(), widget + layout.mapLimitsOffset, sizeof(picture.limits));
        }

        return picture;
    }

    // The show clears the label and the input sets it just before it loads the map
    // widget and closes the seats past the map's limit (MatchStats_RE.md 11.3).
    bool MapLoaded(const void* lobby)
    {
        const U8* label = nullptr;
        std::memcpy(&label, static_cast<const U8*>(lobby) + kOffNameLabel, sizeof(label));
        if (label == nullptr)
            return false;

        const char* text = nullptr;
        std::memcpy(&text, label + kOffLabelText, sizeof(text));
        return text != nullptr;
    }

    // "(RWG3.45) KATON 2X2 1.0.smm" as the menu keeps it -> the file's own
    // spelling without the extension, which is what the match report sends.
    std::string ReadMapName(GameGlobals& globals, const Lobby::LobbyLayout& layout, const bool savedGame)
    {
        std::string file = ReadText(globals.getPtr<const char>(layout.hostMapRva), kHostMapCap);
        if (file.empty())
            return {};

        // The menu opens a map as MultiPrefix + name, relative to the game
        // folder. A save lives elsewhere and keeps the upper-cased name.
        if (!savedGame)
        {
            const std::string path = GameIni::Read("Game", "MultiPrefix") + file;

            WIN32_FIND_DATAA found{};
            const HANDLE search = FindFirstFileA(path.c_str(), &found);
            if (search != INVALID_HANDLE_VALUE)
            {
                FindClose(search);
                file = found.cFileName;
            }
        }

        const size_t dot = file.rfind('.');
        if (dot != std::string::npos && dot > 0)
            file.resize(dot);

        return Stats::AnsiToUtf8(file);
    }

    const char* ConnectionName(const S32 kind)
    {
        switch (kind)
        {
        case 0:  return "tcpip";
        case 1:  return "ipx";
        case 2:  return "modem";
        case 4:  return "dplobby";
        default: return "unknown";
        }
    }

    // --- delivery ---------------------------------------------------------
    //
    // One worker at a time, so notices leave in the order they were made: a
    // lobby's 'closed' can never overtake its 'created'.

    struct Notice
    {
        std::string url;
        std::string body;
        bool        update{ false };
    };

    std::mutex         g_queueMutex;
    std::deque<Notice> g_queue;
    bool               g_draining{ false };

    void Drain()
    {
        for (;;)
        {
            Notice notice;
            {
                std::lock_guard lock(g_queueMutex);

                if (g_queue.empty())
                {
                    g_draining = false;
                    return;
                }

                notice = std::move(g_queue.front());
                g_queue.pop_front();
            }

            Stats::PostOnce(notice.url, notice.body);
        }
    }

    void Enqueue(Notice notice)
    {
        std::lock_guard lock(g_queueMutex);

        // A newer picture of the lobby makes an unsent one worthless.
        if (notice.update && !g_queue.empty() && g_queue.back().update)
            g_queue.back() = std::move(notice);
        else
            g_queue.push_back(std::move(notice));

        // A server that is down must not grow this without bound.
        while (g_queue.size() > kMaxQueued)
            g_queue.pop_front();

        if (g_draining)
            return;

        try
        {
            std::thread(Drain).detach();
            g_draining = true;
        }
        catch (...)
        {
            // Left queued for the next notice to try again.
        }
    }

    // --- the lobby being announced ----------------------------------------
    //
    // Touched only from the menu thread: the lobby input and the screen hide.

    struct LobbyState
    {
        bool        seen{ false };        // a host frame of this lobby was handled
        bool        announced{ false };   // 'created' went out
        std::string url;                  // read once per lobby; empty = off

        ULONGLONG   firstFrame{ 0 };
        ULONGLONG   lastSent{ 0 };
        bool        dirty{ false };
        unsigned    seq{ 0 };

        // Fixed for the lobby's life: the map is picked before the session
        // exists, and changing it means cancelling.
        std::string id;
        std::string installId;
        std::string createdAt;
        std::string mod;                  // ANSI
        std::string host;                 // ANSI
        std::string map;                  // UTF-8
        bool        savedGame{ false };
        const char* connection{ "unknown" };

        Picture     last;
    };

    LobbyState g_lobby;

    void AppendInt(std::string& json, const char* key, const S32 value)
    {
        json += ",\"";
        json += key;
        json += "\":";
        json += std::to_string(value);
    }

    void AppendBool(std::string& json, const char* key, const bool value)
    {
        json += ",\"";
        json += key;
        json += "\":";
        json += value ? "true" : "false";
    }

    std::string ToJson(const LobbyState& lobby, const char* event, const char* reason, const Picture& picture)
    {
        S32 players = 0, observers = 0, open = 0, closed = 0;

        for (const Seat& seat : picture.seats)
        {
            if (seat.taken)
                ++(seat.country == kObserver ? observers : players);
            else if (seat.closed)
                ++closed;
            else
                ++open;
        }

        std::string json;
        json.reserve(3072);

        json += "{\"formatVersion\":1";
        json += ",\"event\":\"";
        json += event;
        json += "\",\"reason\":\"";
        json += reason;
        json += "\"";
        json += ",\"lobbyId\":" + Stats::JsonUtf8(lobby.id, kMaxText);
        json += ",\"seq\":" + std::to_string(lobby.seq);
        json += ",\"libraryVersion\":\"MultiCAD " MULTICAD_VERSION_STR "\"";
        json += ",\"installId\":" + Stats::JsonUtf8(lobby.installId, kMaxText);
        json += ",\"mod\":" + Stats::JsonAnsi(lobby.mod, kMaxText);
        json += ",\"date\":" + Stats::JsonUtf8(Stats::CurrentUtcTimestamp(), kMaxText);
        json += ",\"createdAt\":" + Stats::JsonUtf8(lobby.createdAt, kMaxText);
        json += ",\"host\":" + Stats::JsonAnsi(lobby.host, kMaxText);
        json += ",\"map\":" + Stats::JsonUtf8(lobby.map, kMaxText);
        AppendBool(json, "savedGame", lobby.savedGame);
        json += ",\"connection\":\"";
        json += lobby.connection;
        json += "\"";

        AppendInt(json, "minPlayers", picture.limits[0]);
        AppendInt(json, "maxPlayers", picture.limits[1]);
        AppendInt(json, "minTeams", picture.limits[2]);
        AppendInt(json, "maxTeams", picture.limits[3]);

        AppendInt(json, "players", players);
        AppendInt(json, "observers", observers);
        AppendInt(json, "openSlots", open);
        AppendInt(json, "closedSlots", closed);

        json += ",\"slots\":[";

        for (size_t slot = 0; slot < kSlots; ++slot)
        {
            const Seat& seat = picture.seats[slot];

            if (slot != 0)
                json += ',';

            json += "{\"slot\":" + std::to_string(slot);
            json += ",\"state\":\"";
            json += seat.taken ? "taken" : seat.closed ? "closed" : "open";
            json += "\"";
            json += ",\"name\":" + Stats::JsonAnsi(seat.name, kMaxText);
            AppendInt(json, "country", seat.country);
            AppendInt(json, "team", seat.team);
            AppendBool(json, "observer", seat.country == kObserver);
            AppendBool(json, "ready", seat.ready);
            json += "}";
        }

        const auto& s = picture.settings;

        json += "],\"settings\":{\"speed\":" + std::to_string(s[kSpeed]);
        AppendInt(json, "flagActivationTime", s[kFlagActivation]);
        AppendInt(json, "disablementOnStart", s[kDisablement]);
        AppendInt(json, "noFlagsCountdown", s[kNoFlags]);
        AppendInt(json, "noUnitsCountdown", s[kNoUnits]);
        AppendInt(json, "victoryPoints", s[kVictoryPoints]);
        AppendBool(json, "scorePerPlayer", (s[kFlags] & kFlagScorePerPlayer) != 0);
        AppendBool(json, "neverResetTimeCounter", (s[kFlags] & kFlagNeverReset) != 0);
        AppendBool(json, "alwaysResetTimeCounter", (s[kFlags] & kFlagAlwaysReset) != 0);
        AppendBool(json, "cryptSave", s[kCryptSave] != 0);
        json += "}}";

        return json;
    }

    void Send(const char* event, const char* reason, const Picture& picture, const ULONGLONG now)
    {
        LobbyState& lobby = g_lobby;

        std::string body = ToJson(lobby, event, reason, picture);

        ++lobby.seq;
        lobby.lastSent = now;
        lobby.dirty    = false;

        if (body.size() > Stats::kMaxBodyBytes)
            return;

        Enqueue(Notice{ lobby.url, std::move(body), std::strcmp(event, "updated") == 0 });
    }

    bool IsHosting(GameGlobals& globals, const Lobby::LobbyLayout& layout)
    {
        return ReadS32(globals.getPtr<const U8>(layout.hostFlagRva)) != 0;
    }
}

namespace Lobby
{
    void OnLobbyFrame(GameGlobals& globals, const LobbyLayout& layout, void* lobby)
    {
        // A joiner runs the same screen.
        if (!IsHosting(globals, layout))
            return;

        LobbyState& state = g_lobby;
        const ULONGLONG now = GetTickCount64();

        if (!state.seen)
        {
            state = LobbyState{};
            state.seen       = true;
            state.firstFrame = now;

            // Once per lobby: an ini read every frame is not free.
            state.url = Stats::ReadUrlSetting("LobbyUrl");
        }

        if (state.url.empty())
            return;

        if (!state.announced)
        {
            // The lobby object outlives a lobby: until this one's map loads, its
            // widget holds the last lobby's limits and every seat past slot 0 is open.
            if (!MapLoaded(lobby) && now - state.firstFrame < kSettleMs)
                return;

            state.announced  = true;
            state.id         = Stats::RandomUuid();
            state.installId  = Stats::InstallId();
            state.createdAt  = Stats::CurrentUtcTimestamp();
            state.mod        = Stats::DetectModName();
            state.host       = ReadText(globals.getPtr<const char>(layout.localNameRva), kNameCap);
            state.savedGame  = *globals.getPtr<const U8>(layout.savedGameRva) != 0;
            state.map        = ReadMapName(globals, layout, state.savedGame);
            state.connection = ConnectionName(ReadS32(globals.getPtr<const U8>(layout.connectionRva)));
            state.last       = TakePicture(globals, layout, lobby);

            Send("created", "", state.last, now);
            return;
        }

        Picture picture = TakePicture(globals, layout, lobby);

        if (!(picture == state.last))
        {
            state.last  = std::move(picture);
            state.dirty = true;
        }

        const ULONGLONG since = now - state.lastSent;

        if ((state.dirty && since >= kMinIntervalMs) || since >= kHeartbeatMs)
            Send("updated", "", state.last, now);
    }

    void OnScreenHidden(GameGlobals& globals, const LobbyLayout& layout, const uintptr_t screenVtableRva)
    {
        if (screenVtableRva != layout.vtableRva)
            return;

        LobbyState& state = g_lobby;

        if (state.announced)
        {
            // Leaving disconnects before the hide, starting does not, so the host
            // flag still tells the two apart here (MatchStats_RE.md 11.1).
            const bool started = IsHosting(globals, layout);

            // A start still holds the final seats; a cancel has emptied them, so
            // it reports the last picture taken. The map widget may already be
            // torn down, so the limits are always the last ones read.
            Picture last = started ? TakePicture(globals, layout, nullptr) : state.last;
            last.limits = state.last.limits;

            Send("closed", started ? "started" : "cancelled", last, GetTickCount64());
        }

        // The next lobby starts over, including one that was never announced.
        state = LobbyState{};
    }
}
