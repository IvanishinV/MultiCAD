#include "pch.h"
#include "MatchStatsReader.h"

#include "OutcomeHook.h"
#include "StatsReporter.h"

#include <algorithm>
#include <mutex>
#include <utility>
#include <vector>

namespace
{
    // The name ends where the colour begins. Reading further swallows the
    // colour into the nickname, and the result no longer matches the name the
    // outcome hook stored - so the player reports `unknown`.
    constexpr size_t    kNameCapacity  = 0x20;

    // Same in every build. The roster uses the same free-slot convention as the
    // records: an empty name means the slot is unused.
    constexpr uintptr_t kOffName       = 0x00;
    constexpr uintptr_t kOffNetId      = 0x20;   // lobby colour, RGB565
    constexpr size_t    kLobbyNameCap  = 0x20;

    // Nothing chosen; the setup screen tests both the nation and team bytes
    // for it.
    constexpr U8 kUnset = 0xFF;

    constexpr size_t kMapNameCap = 64;

    UnitCounts ReadCounts(const S32* group, const std::array<int, 8>& branches)
    {
        const auto at = [group, &branches](size_t branch)
            {
                return branches[branch] < 0 ? 0 : group[branches[branch]];
            };

        UnitCounts counts;
        counts.infantry  = at(0);
        counts.tanks     = at(1);
        counts.vehicles  = at(2);
        counts.planes    = at(3);
        counts.antiAirs  = at(4);
        counts.artillery = at(5);
        counts.huges     = at(6);
        counts.miscs     = at(7);

        return counts;
    }

    // A free slot is an empty name, which is how the screen's own list decides
    // whether to draw a row.
    std::string ReadName(const char* name, size_t capacity)
    {
        size_t length = 0;
        while (length < capacity && name[length] != '\0')
            ++length;

        return std::string(name, length);
    }

    struct LobbyEntry
    {
        std::string name;
        S32         country{ -1 };
        S32         team{ -1 };
    };

    std::mutex              g_lobbyMutex;
    std::vector<LobbyEntry> g_lobby;

    bool LobbyCaptured()
    {
        std::lock_guard<std::mutex> lock(g_lobbyMutex);
        return !g_lobby.empty();
    }

    // Leaves both unset rather than guessing when the player was not in the
    // captured lobby.
    bool FindLobbyEntry(const std::string& name, LobbyEntry& found)
    {
        std::lock_guard<std::mutex> lock(g_lobbyMutex);

        for (const LobbyEntry& entry : g_lobby)
        {
            if (entry.name != name)
                continue;

            found = entry;

            return true;
        }

        return false;
    }
}

namespace Stats
{
    bool ReadMatch(GameGlobals& globals, const StatsLayout& layout, MatchStats& out)
    {
        if (layout.sessionPtrRva == 0 || layout.slotCount == 0)
            return false;

        const auto* session = *globals.getPtr<const U8*>(layout.sessionPtrRva);
        if (session == nullptr)
            return false;

        const auto* records = session + layout.sessionRecordsOffset;
        const RecordLayout& shape = layout.record;

        MatchStats match;
        S32 longestSeconds = 0;
        S32 localIndex     = -1;   // reported only if the sender cannot be named

        const bool haveLobby = LobbyCaptured();

        for (size_t slot = 0; slot < layout.slotCount && match.players.size() < kMaxPlayers; ++slot)
        {
            const auto* record = records + slot * shape.stride;

            std::string name = ReadName(reinterpret_cast<const char*>(record + kOffName), kNameCapacity);
            if (name.empty())
                continue;   // unused slot

            const auto readS32 = [record](uintptr_t offset)
                {
                    return *reinterpret_cast<const S32*>(record + offset);
                };

            PlayerStats player;
            player.name      = std::move(name);
            player.score     = readS32(shape.score);
            player.destroyed = ReadCounts(reinterpret_cast<const S32*>(record + shape.destroyed), shape.branches);
            player.lost      = ReadCounts(reinterpret_cast<const S32*>(record + shape.lost), shape.branches);

            // 2 bytes by the notes; the upper half has been zero in every record
            // dumped, so this is the conservative reading.
            player.netId     = *reinterpret_cast<const U16*>(record + kOffNetId);

            // Not in the record: the field the results screen tests is always
            // zero, which is why multi.log always says "YOU LOST". See OutcomeHook.
            player.outcome   = OutcomeFor(player.netId, player.name);
            player.left      = LeftEarly(player.netId, player.name);

            // The lobby lists humans and nothing else, so it decides who belongs
            // here: AI and neutral factions hold record slots too, and on the
            // host only, which made the two clients disagree. Without a snapshot
            // everything is kept rather than dropping the match.
            LobbyEntry entry;
            if (!FindLobbyEntry(player.name, entry) && haveLobby)
            {
                continue;
            }

            // Nation from the lobby, as lobby notices send it; the SS1 record's
            // own copy only stands in when no lobby was captured.
            player.team    = shape.team != kNoField ? readS32(shape.team) : entry.team;
            player.country = entry.country;

            if (player.country < 0 && shape.nation != kNoField)
                player.country = readS32(shape.nation);

            match.players.push_back(std::move(player));
        }

        if (match.players.empty())
            return false;

        // All three were captured while the match ran; nothing here survives it.
        match.map       = MapName();
        match.mapScheme = MapScheme();
        match.startedAt = MatchStartedAt();

        // Elapsed seconds and the local player both live in the session; the
        // per-record time field stays zero for a multiplayer match.
        if (layout.sessionDurationOffset != 0)
        {
            const S32 seconds = *reinterpret_cast<const S32*>(session + layout.sessionDurationOffset);
            if (seconds > 0)
                longestSeconds = seconds;
        }

        // One-based: the two clients of a two-player match read 1 and 2, never
        // 0. As a subscript it names the wrong record on one client and runs off
        // the roster on the other.
        if (layout.sessionLocalIndexOffset != 0)
        {
            const S32 local = *reinterpret_cast<const S32*>(session + layout.sessionLocalIndexOffset);
            const S32 slot  = local - 1;

            localIndex = local;

            if (slot >= 0 && static_cast<size_t>(slot) < layout.slotCount)
            {
                const auto* self = records + static_cast<size_t>(slot) * shape.stride;
                if (self[kOffName] != 0)
                    match.reporterNetId = *reinterpret_cast<const U16*>(self + kOffNetId);
            }
        }

        match.durationSeconds = longestSeconds > 0 ? static_cast<U32>(longestSeconds) : 0;

        // Preferred over the session index: it names a record by id rather than
        // by slot arithmetic.
        if (const S32 selfNetId = LocalPlayerNetId(); selfNetId >= 0)
        {
            for (const PlayerStats& player : match.players)
            {
                if (player.netId == selfNetId)
                {
                    match.reporterNetId = player.netId;
                    break;
                }
            }
        }

        if (match.reporterNetId < 0)
        {
#ifdef _DEBUG
            OutputDebugStringA(("[MultiCAD] reporter unresolved, session local index "
                                + std::to_string(localIndex) + "\n").c_str());
#else
            (void)localIndex;
#endif
        }

        out = std::move(match);

        return true;
    }

    void CaptureLobby(GameGlobals& globals, const StatsLayout& layout)
    {
        if (layout.lobbyFirstRecordRva == 0 || layout.lobbySlotCount == 0)
            return;

        std::vector<LobbyEntry> captured;

        for (size_t slot = 0; slot < layout.lobbySlotCount; ++slot)
        {
            const auto* record =
                globals.getPtr<const U8>(layout.lobbyFirstRecordRva + slot * layout.roster.stride);

            LobbyEntry entry;
            entry.name = ReadName(reinterpret_cast<const char*>(record + kOffName), kLobbyNameCap);
            if (entry.name.empty())
                continue;

            const U8 nation = record[layout.roster.nation];
            const U8 side   = record[layout.roster.team];

            entry.country = nation == kUnset ? -1 : static_cast<S32>(nation);
            entry.team    = side   == kUnset ? -1 : static_cast<S32>(side);

            captured.push_back(std::move(entry));
        }

        // An empty table is the post-reload state, not a lobby anyone sat in.
        if (captured.empty())
            return;

        std::lock_guard<std::mutex> lock(g_lobbyMutex);
        g_lobby = std::move(captured);
    }
}
