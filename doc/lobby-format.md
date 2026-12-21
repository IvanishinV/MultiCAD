# MultiCAD lobby notice format

What the library sends about a multiplayer game the player hosts, when, and what
a server can rely on. Companion to [report-format.md](report-format.md), whose
transport it shares.

## 1. Transport

```
POST <LobbyUrl from the game ini>
Content-Type: application/json; charset=utf-8
User-Agent: MultiCAD
```

- The endpoint comes from `[Game] LobbyUrl` in the game's ini. No value, nothing
  sent. It is independent of `StatsUrl`: either can be set without the other.
- `http` and `https` only. No authentication. Redirects are not followed.
- **Each notice is posted once.** There is no spool and no retry, unlike match
  reports: a notice describes a lobby that exists now, so a late one would be
  wrong. A `3xx`, a `5xx` or an unreachable server loses that notice.
- One install posts one notice at a time, in the order they were made, from a
  background thread with 5 s timeouts. While one is in flight, a newer `updated`
  replaces an older unsent one, so a slow server sees fewer `updated`, never
  stale ones.
- A body is about 2 KB.

## 2. When

**Only the host sends.** Players who join a lobby send nothing.

| event | sent when |
|---|---|
| `created` | the host's lobby is up and has loaded the map, in its first frames |
| `updated` | a seat was taken or freed, a player changed nation, team or ready, the host closed or opened a seat, or a setting changed. At most one every 2 s, carrying the latest state. Also every **60 s with nothing changed**, as a heartbeat |
| `closed` | the lobby closed. `reason` is `started` (the host pressed Start and the start went out to every player) or `cancelled` (the host left) |

- **The map is fixed for a lobby's life.** The host picks it before the lobby
  exists; changing it means leaving and creating a new game, which arrives as
  `closed`/`cancelled` and then a new `created` with a new `lobbyId`.
- `started` is sent as the lobby closes for the match. Loading the map can still
  fail after that.
- **No `closed` arrives** when the game crashes, is killed or is closed from the
  lobby, or when the notice is lost. Drop a lobby that has sent nothing for about
  three minutes.

## 3. Example

A `created` for a 2-4 player map, the host alone. `slots` always has 12 entries;
slots 3-11 are left out here.

```json
{
  "formatVersion": 1,
  "event": "created",
  "reason": "",
  "lobbyId": "a7582db3-1340-448d-b829-bafb8487d35c",
  "seq": 0,
  "libraryVersion": "MultiCAD 1.1.1",
  "installId": "962ace95-3cda-4279-a86d-bf6374806b7b",
  "mod": "RWG3.6",
  "date": "2026-11-23T18:29:43.772Z",
  "createdAt": "2026-11-23T18:29:43.758Z",
  "host": "Inductor",
  "map": "(RWG3.45) Katon 2x2 1.0",
  "savedGame": false,
  "connection": "tcpip",
  "minPlayers": 2, "maxPlayers": 4, "minTeams": 2, "maxTeams": 2,
  "players": 1, "observers": 0, "openSlots": 3, "closedSlots": 8,
  "slots": [
    { "slot": 0, "state": "taken", "name": "Inductor", "country": -1, "team": -1,
      "observer": false, "ready": false },
    { "slot": 1, "state": "open", "name": "", "country": -1, "team": -1,
      "observer": false, "ready": false },
    { "slot": 2, "state": "open", "name": "", "country": -1, "team": -1,
      "observer": false, "ready": false }
  ],
  "settings": {
    "speed": 5, "flagActivationTime": 0, "disablementOnStart": 30,
    "noFlagsCountdown": 300, "noUnitsCountdown": 60, "victoryPoints": 0,
    "scorePerPlayer": true, "neverResetTimeCounter": false,
    "alwaysResetTimeCounter": false, "cryptSave": true
  }
}
```

All fields are always present, in every event.

## 4. Fields

| field | type | notes |
|---|---|---|
| `formatVersion` | int | `1`. Reject anything you do not know |
| `event` | enum | `created`, `updated`, `closed` |
| `reason` | enum | `started` or `cancelled` on `closed`, `""` otherwise |
| `lobbyId` | string | random UUID, new for every lobby. Group a lobby's notices by it |
| `seq` | int | `0` on `created`, then rising per notice of the lobby. **It can skip values** (see 1). Ignore a notice whose `seq` is not above the last one seen |
| `libraryVersion` | string | e.g. `"MultiCAD 1.1.1"` |
| `installId` | string | the same opaque id match reports carry - see report-format.md 4 |
| `mod` | string | derived as in match reports - see report-format.md 3 |
| `date` | ISO-8601 UTC | when this notice was made, by the host's clock |
| `createdAt` | ISO-8601 UTC | when `created` was made |
| `host` | string | the host's nickname. Not unique |
| `map` | string | the map's file name without `.smm`, as on disk - the same value a match report sends. Hosting a saved game: the save's name, upper-cased |
| `savedGame` | bool | the host is continuing a saved game |
| `connection` | enum | `tcpip`, `ipx`, `modem`, `dplobby` (started from a DirectPlay lobby), `unknown` |
| `minPlayers`, `maxPlayers` | int | the map's player limits; `0` when the map declares none |
| `minTeams`, `maxTeams` | int | the map's team limits; `0` likewise |
| `players` | int | taken seats that are not observers - what the game's Start check holds against the limits |
| `observers` | int | taken seats with nation Observer |
| `openSlots` | int | seats a new player can take now |
| `closedSlots` | int | seats the host closed. The game closes every seat at or past `maxPlayers` itself |
| `slots[]` | array | always 12, by slot; slot 0 is the host |
| `settings` | object | below |

Inside `slots[i]`:

| field | type | notes |
|---|---|---|
| `slot` | int | `0..11` |
| `state` | enum | `taken`, `open`, `closed` |
| `name` | string | nickname; `""` unless `taken` |
| `country` | int | nation: `-1` not chosen, `10` Observer, otherwise `0..4`, whose meaning is per mod (stock RW: Germany, Japan, UK, USA, USSR) |
| `team` | int | `-1` not chosen, otherwise `0..3` |
| `observer` | bool | `country` is `10` |
| `ready` | bool | the player pressed READY |

`settings`, as the host set them:

| field | notes |
|---|---|
| `speed` | game speed, ini `MultiSpeed`; one tick is `(15 - speed) x 4` ms |
| `flagActivationTime` | seconds |
| `disablementOnStart` | seconds |
| `noFlagsCountdown` | seconds |
| `noUnitsCountdown` | seconds; set in the ini only |
| `victoryPoints` | `0` = off |
| `scorePerPlayer` | score by player rather than by team |
| `neverResetTimeCounter`, `alwaysResetTimeCounter` | set in the ini only |
| `cryptSave` | "Crypt save games" |

Text is converted from the host's ANSI code page to UTF-8. Seats come from the
host's own tables, which hold a change the moment the host accepts it; what the
players see on screen can lag by a moment.

## 5. Suggested server handling

1. Key on `lobbyId`. Insert on `created`, replace on `updated`, remove on
   `closed`; drop a lobby silent for about three minutes.
2. Drop a notice whose `seq` is not above the last one seen for its lobby.
3. An `updated` or `closed` for an unknown `lobbyId` means its `created` was lost:
   every notice is complete, so treat it as the lobby's state.
4. Rate-limit per `installId`.

None of this is a security boundary: anyone can post anything. A notice is a claim
by the host's machine, not proof that a game exists.

**Not sent:** the host's IP or anything else identifying the machine. The
request's source address is the host's public address, so a server that shows it
to others publishes the player's IP.

## 6. Version support

| version | behaviour |
|---|---|
| Sudden Strike: Resource War v2.4, incl. RWG 1.0-3.6, RWG Truth of War and Hidden Stroke 2: Resource War | full |
| Sudden Strike: Resource War v2.3, Confrontation: Battle for Black Gold | full |
| Sudden Strike 2 v2.2, Hidden Stroke 2, FMRM 2.1.5.3, Confrontation: Europe 2015 and Black Sea | full |
| Sudden Strike Gold (EN, DE, FR, RU) and Gold HD v1.2 | full, but the game has no `cryptSave`, `victoryPoints` or `scorePerPlayer` - always `false` / `0` - and no Observer; `country` is `0..3` |
| Sudden Strike 1.0, 1.2 and HD v1.1 | as Gold, and no settings but `speed`: the rest are `0` / `false`. 1.0 is never started from a DirectPlay lobby |
| everything else | nothing sent |
