#pragma once

#include <string>

#include "MatchStats.h"

// Posts a finished match to [Game] StatsUrl in the game ini. No StatsUrl, no
// reporting - a record carries player names, so it must not leave the machine
// unless someone configured it to.
namespace Stats
{
    // Names arrive over the network from other players, so everything is bounded.
    constexpr size_t kMaxPlayers    = 16;
    constexpr size_t kMaxNameLength = 64;
    constexpr size_t kMaxBodyBytes  = 64 * 1024;

    // The map is named only by the .smm the menu opened last (see MapFile.h), or by
    // the name of the save being resumed, if MultiCAD made it. Taken when the game dll
    // loads, before the next match can open another.
    void CaptureMapName();
    std::string MapName();

    // This machine's clock. Two clients enter one match a second apart even on
    // one machine, so it is for display, never a match identity.
    void MarkMatchStart();
    std::string MatchStartedAt();

    // Kept in [Game] InstallId and nowhere else, which makes it per install
    // rather than per machine - two copies of the game can corroborate each
    // other. Identifies an install, never authenticates one: the player's own
    // machine writes both the id and the body it travels in.
    std::string InstallId();

    bool IsReportingEnabled();

    // Serialises here, posts from a detached thread. Silent by design - a report
    // must never interrupt the game.
    void Submit(const MatchStats& match);

    // Retries `multicad_pending` beside the game ini. A report is dropped only
    // when the server understood the body and rejected it (400, 413, 422), or
    // when it is unreadable. Everything else is kept - including a 404, and a
    // StatsUrl too malformed to parse, both being settings the player can fix.
    void FlushPending();

    std::string ToJson(const MatchStats& match);

    // Submit fills these in when the caller left them empty.
    std::string CurrentUtcTimestamp();
    std::string DetectModName();

    // Shared with the lobby notices (LobbyNotifier.h), which use the same
    // transport but neither the spool nor the retry: a late lobby notice is a
    // wrong one.

    // [Game] `key`, trimmed - WinHttpCrackUrl rejects a trailing space.
    std::string ReadUrlSetting(const char* key);

    // Text out of the game. The menus since 1.2 hold what a player types as UTF-8; 1.0
    // holds it in the local code page, as file names are. Like the menus, this takes
    // text as UTF-8 only if all of it is valid.
    std::wstring WideText(const std::string& text);

    // Quoted JSON strings, cut at `maxLength` bytes of UTF-8 on a character boundary.
    std::string JsonText(const std::string& text, size_t maxLength);
    std::string JsonUtf8(const std::string& utf8, size_t maxLength);

    // A random v4 UUID, empty if the system RNG fails.
    std::string RandomUuid();

    // One attempt, blocking, no spool. True on a 2xx.
    bool PostOnce(const std::string& url, const std::string& body);
}
