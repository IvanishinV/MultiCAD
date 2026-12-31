# MultiCAD match report format

What the library sends after a multiplayer match, what each field is worth, and
what a server can rely on. Lobbies are announced separately, see
[lobby-format.md](lobby-format.md).

## 1. Transport

```
POST <StatsUrl from the game ini>
Content-Type: application/json; charset=utf-8
User-Agent: MultiCAD
```

- The endpoint comes from `[Game] StatsUrl` in the game's ini. No value, no
  reporting - opting in is the act of configuring it.
- `http` and `https` only. No authentication; reports are anonymous.
- Sent when a client closes the multiplayer results screen. A match with N
  players produces at least N reports - see *Duplicates*.
- Bodies over 64 KB are **dropped, never truncated**, so you will never receive a
  half-written JSON document. A 2-player report is about 900 bytes.
- Posted from a detached thread with 5 s timeouts, so the game never waits.

### Retry

The body is written to `multicad_pending\` beside the game ini **before** the
request and deleted once accepted, so a report survives the process being closed
mid-post. Queued reports are retried at the start of the **next match**, and after
any later successful send.

The rule, exactly:

| server answer | client does |
|---|---|
| **2xx** | delivered; queue entry deleted |
| **400, 413, 422** | discarded - the body was refused, resending cannot help |
| **everything else** | kept and retried **indefinitely** |

"Everything else" includes `401`, `403`, `429`, `5xx`, timeouts, DNS failure, an
unparseable `StatsUrl` — **and 3xx**. Redirects are refused rather than followed,
so a `301`/`302` surfaces as the status and is retried forever. If your endpoint
redirects (http→https, or a trailing-slash rewrite), every client will retry that
report for good and never drain its queue. **A 2xx is the only thing that makes a
client stop.**

Queue limits worth planning around:

- It holds 64. When full, the newest report is posted once **unspooled** and lost
  if that fails — so a long outage loses the *newest* matches, not the oldest, and
  a client with a full queue never records new ones.
- A flush stops at the first report that is still undeliverable, so delivery order
  is not chronological.
- **Nothing on the wire distinguishes a retried report from a fresh one.** A
  retried report carries the *original* match's `date`, `startedAt` and
  `durationSeconds` — verified: reports queued at 19:29 and delivered at 19:31
  still carried their 19:28 start time.

### Duplicates

Expect them; deduplicate on `(fingerprint, reporter.netId)`.

- Only a 2xx counts as delivered, so if your response is lost after you committed
  the report, the client still holds the body and resends it.
- The queue entry is deleted *after* the POST returns, so a process killed between
  your 200 and that delete will resend.
- Nothing prevents a second submission: reopening and closing the results screen
  re-reads the session and sends an identical report with a fresh `date`.

## 2. Example

```json
{
  "formatVersion": 1,
  "libraryVersion": "MultiCAD 1.0.0",
  "installId": "550e8400-e29b-41d4-a716-446655440000",
  "mod": "RWG3.6",
  "date": "2026-09-19T16:32:16.332Z",
  "startedAt": "2026-09-19T16:31:19.263Z",
  "map": "(RWG3.43b) Granica 1x1 (tren) 1.0",
  "mapScheme": 0,
  "durationSeconds": 45,
  "reporter": { "netId": 49249 },
  "players": [
    {
      "name": "Player3-4",
      "netId": 49249,
      "country": 1,
      "team": 1,
      "score": 1205,
      "destroyed": { "infantry": 73, "tanks": 0, "vehicles": 3, "planes": 0,
                     "antiAirs": 0, "artillery": 1, "huges": 0, "miscs": 0 },
      "lost":      { "infantry": 45, "tanks": 0, "vehicles": 1, "planes": 0,
                     "antiAirs": 0, "artillery": 0, "huges": 0, "miscs": 0 },
      "outcome": "won",
      "left": false
    },
    {
      "name": "Player3-5",
      "netId": 6356,
      "country": 0,
      "team": 0,
      "score": 0,
      "destroyed": { "infantry": 45, "tanks": 0, "vehicles": 4, "planes": 0,
                     "antiAirs": 0, "artillery": 0, "huges": 0, "miscs": 0 },
      "lost":      { "infantry": 73, "tanks": 0, "vehicles": 2, "planes": 0,
                     "antiAirs": 0, "artillery": 1, "huges": 0, "miscs": 0 },
      "outcome": "lost",
      "left": false
    }
  ]
}
```

All fields are always present. "Empty" below means the key is there with `""`,
`0` or `-1` — never `null`, never absent.

## 3. Fields

"Agrees" says whether two clients reporting one match should produce the same
value. Read it together with section 7.

| field | type | empty value | agrees | notes |
|---|---|---|---|---|
| `formatVersion` | int | — | yes | `1`. Reject anything you do not know |
| `libraryVersion` | string | — | no | e.g. `"MultiCAD 1.0.0"` |
| `installId` | string | `""` | no | opaque, see 4 |
| `mod` | string | `""` | **usually** | free text, see below |
| `date` | ISO-8601 UTC | `""` | **no** | when *this client* sent it |
| `startedAt` | ISO-8601 UTC | `""` | **no** | match start on *this machine*, see 5 |
| `map` | string | `""` | yes when set | map file name without `.smm`, UTF-8, ≤64 bytes; after a saved game was continued see 6 |
| `mapScheme` | int | `-1` | yes when set | `0` summer, `1` winter, `2` sea, `3` desert; mods add more, see below |
| `durationSeconds` | int | `0` | **no** | `0` means unread, not a zero-length match |
| `reporter.netId` | int | `-1` | no - by design | which player sent this, see 8 |
| `players[]` | array | — | **mostly** | 1-12 rows, unordered, see below |

Inside `players[i]`:

| field | type | empty value | agrees | notes |
|---|---|---|---|---|
| `name` | string | `""` | yes | nickname, **not unique**, see 6 |
| `netId` | int | — | **yes** | the player's lobby colour as RGB565, `0..65535`; unique within a match, see 7 |
| `country` | int | `-1` | **usually** | nation number `0..254`, meaning is per-`mod`; SS1 see 10 |
| `team` | int | `-1` | yes; SS1 **usually** | opaque grouping key; SS1 see 10 |
| `score` | int | — | yes | matches the game's own results screen |
| `destroyed` | object | — | yes | 8 branches, all always present |
| `lost` | object | — | yes | same 8 branches |
| `outcome` | enum | `"unknown"` | yes | `won`/`lost`/`draw`/`unknown`, see 8 |
| `left` | bool | — | yes | this player left before the end |

`destroyed` and `lost` always carry all eight of `infantry`, `tanks`, `vehicles`,
`planes`, `antiAirs`, `artillery`, `huges`, `miscs`. Column totals are not sent —
sum them yourself.

**`mod` is not the raw ini value.** It is the text after the last `": "` in
`[StartUp] ProcessName`, or the whole value when there is no separator — so
`"SS2: FMRM 2.1"` arrives as `"FMRM 2.1"`, and `"RWG3.6"` arrives unchanged. It is
free text set by whoever packaged the mod, and can differ between two installs of
the same mod. Treat it as a label, and see the warning in 8 about fingerprinting
on it.

**`mapScheme` is the map's landscape**, `Scheme<mapScheme + 1>` in the ini of an
SS2 based game. A mod can replace the first four and add its own: in RWG 3.6 `6`
is a second desert, and FMRM goes up to `28`. Read it together with `mod`.
In SS2 based games, versions up to 1.1.1 sent the weather here instead (`0` clear,
`1` fog, `2` rain, `3` snow), which is `0` on nearly every map.

**`players[]` holds everyone who took a seat**, observers included. Versions up to
1.1.1 could also send rows left over from an earlier match or single-player
mission: a player listed twice, or `Enemy` and `Neutral` when the lobby snapshot
was missed. Such rows show `outcome: "unknown"`, and differ between clients.

**Timestamps** are always `YYYY-MM-DDTHH:MM:SS.mmmZ` — three-digit milliseconds,
always `Z` — or `""`.

**Lengths.** Every string is cut at 64 UTF-8 bytes, on a character boundary, so it
stays valid UTF-8. `name` comes from a 32-byte game field. Versions up to 1.1.1 cut
all but `map` and `installId` *before* conversion, so theirs can exceed 64.

## 4. `installId`

Stored in the game's own ini as `[Game] InstallId` — the only store, no file or
registry copy. It is therefore **per install, not per machine**: two copies of the
game on one machine each get their own, and can corroborate each other. Copying a
game folder carries the id along, so both copies then look like one install.

**Do not validate it as a UUID.** A freshly generated one is a v4 UUID, but any
value already in the ini is accepted as long as it is 1-64 printable ASCII
characters. Treat it as an opaque string.

**It identifies an install; it never authenticates one.** The value is generated
on the player's machine and travels in a body that machine writes, so anyone can
send any value. Use it for deduplication, rate limiting and diagnostics. Do not
read "two different `installId`s" as proof that two people played.

If the ini cannot be written (read-only game folder) a throwaway id is generated
**per report**, so that install looks like a stream of distinct ones. Nothing on
the wire flags this, and a folder that cannot be written has no `multicad.log`
to notice it by either.

## 5. Time

Every timestamp is the reporting machine's own system clock. The game offers no
synchronised time.

Measured, two clients on **one machine** sharing **one clock**: match start
recorded 1.0 s apart, reports arriving 2-3 s apart. That spread is load time,
before any clock skew. Across machines skew is unbounded.

`durationSeconds` is not just clock spread. Each client stops counting when *it*
leaves, so a player who quits early reports a genuinely shorter match: measured
117 s vs 125 s, and again 17 s vs 25 s, the quitter low both times. Take the
**maximum** across reports, ignoring `0`, as the match length.

**Do not group by arrival time.** Two reports of one match usually arrive within
seconds, but a client whose POST failed retries only at the start of its next
match — which may be days later, carrying the original `startedAt`. Group by the
fingerprint (8), use receive time only to separate two matches that share a
fingerprint, and keep a group open for late arrivals.

## 6. Names and ids

`map` is the map's file name, converted from the local code page to UTF-8. A saved
game does not hold it. When one is continued, `map` is the map named in the file name
of a save MultiCAD made (`autosave ...`, `dropped ...`), and empty for a save the
player named, or if that map is not in the client's map folder.

`name` is different, in two ways that both matter.

**Encoding.** Nicknames are read out of game memory. Every game but Sudden Strike 1.0
and its HD 1.1 holds them in UTF-8, which is sent as it is. Any other bytes are
converted from the machine's **ANSI code page**, so two clients with different
locales can send the same non-ASCII nickname differently. Versions up to 1.1.1
converted the UTF-8 ones too: `Вася` arrives from them as `Р’Р°СЃСЏ`.

**Uniqueness.** Nothing stops two players choosing the same nickname, and it
happens. Their rows stay distinct and their `outcome` is still resolved correctly,
because verdicts are matched by `netId`. But `country` — and in SS1 `team` — is
matched to the lobby *by name*, so both rows get the first match's value — and if
the two players' rows cannot be told apart by id for some reason, both fall back
to `"unknown"`.

**Consequence: never key on a nickname** — not for hashing, not for identifying a
row, not for fingerprinting. Use `netId`.

## 7. What actually agrees between clients

Measured in matches of two players on two teams.

**Reliable:** `netId`, `team`, `score`, `destroyed`, `lost`, `outcome`, `left`.
In matches where both clients saw the same roster, these came back identical every
time.

**Can legitimately differ:**

- **The row set**, from versions up to 1.1.1 only: rows left over from an earlier
  match have been observed producing a 4-row report from the host and a 2-row
  report from the client of the same match.
- `country` — from a per-client lobby snapshot; `-1` when it was missed.
- `team`, in SS1 only — from the same snapshot; `-1` when it was missed.
- `map`, `mapScheme` — normally identical, but either can be empty on a client
  that missed its capture window, and `map` differs if a player renamed the file.
- `mod` — free text from each install's ini.
- `date`, `startedAt`, `durationSeconds` — by design.
- `name` bytes, across locales (6).

**`netId` is the player's lobby colour, not a player identity.** It is the colour
picked in the lobby, packed as RGB565: `49249` is the first colour (red), `6356` the
second (blue). The host never gives two seats the same colour, and the value travels
to every client with the roster, so within one match it names a row and every
report agrees on it. Across matches it says nothing about who played: the same two
values recurred but bound to the *opposite* players in a later match -
`Player3-4=49249, Player3-5=6356` came back as `Player3-5=49249,
Player3-4=6356` once they had picked each other's colours. Safe to fingerprint one
match with; useless for tracking a player across matches.

## 8. Suggested server-side validation

1. `formatVersion` is known.
2. `reporter.netId` is not `-1`. A `-1` means the client could not identify its own
   player, and it cannot be the second witness for anything. It *usually* appears
   in `players[]`, but not always — do not reject solely on its absence.
3. 2-12 players; every player has all 8 branches in both counters.
4. All players on one team share an `outcome`, **ignoring `left: true`** — a
   quitter on the winning side legitimately reports `lost`. Also require **at most
   one team `won`**: the per-team rule alone is satisfied by a report where *every*
   team won, which is how a client bug once got past our own test listener.
5. `"unknown"` means no verdict was captured for that row — never a result, and it
   must not satisfy the per-team check. Usually it is all rows or none (the
   outcome hook failed to install on that build), but a **single row** can be
   `unknown`, for example when two players share a nickname.
6. **Fingerprint on `netId`:`team` pairs, sorted.** That set is the only thing
   every client reliably agrees on. Do **not** include timestamps, nicknames, or
   `country`. Including `mod`, `map` or `mapScheme` is tempting but each can be
   empty or `-1` on one client and set on another, which silently prevents
   corroboration — if you use them, treat `""` and `-1` as wildcards. The same
   holds for an SS1 `team` of `-1`.
7. Group by that fingerprint; treat a match as corroborated when two reports carry
   different `reporter.netId` **and** different `installId`.
8. Reconcile small disagreements rather than rejecting: prefer each player's own
   report for their own row. The destroyed/lost mirror between two players is
   expected to be close but not exact — units killed by neither side.
9. Rate-limit per `installId`, and drop duplicate `(fingerprint, reporter.netId)`.
   This rule is mandatory, not an optimisation — see *Duplicates* in 1.

None of this is a security boundary — see 4. It catches broken clients and casual
abuse. An adversary writing their own requests is constrained by none of it; only
server-side signals apply, such as address correlation, implausible statistics,
and rosters that never corroborate elsewhere.

## 9. Not sent

- **a match id** such as `battleId` — you compute a fingerprint anyway (8), so a
  client-computed one adds no information and one more way to disagree.
- **column totals** — derivable.
- **anything identifying the machine** — no IP, MAC or hostname.

## 10. Versions

Every game MultiCAD supports sends reports, see the
[README](../README.md#supported-games). A report does not say which game sent it;
`mod` is the only hint. A game build MultiCAD does not recognise sends nothing.

Games built on Sudden Strike 1 differ:

- `destroyed` and `lost` count only infantry, tanks, artillery, vehicles and
  planes. `antiAirs`, `huges` and `miscs` are always `0`.
- The game keeps no team in its results. `team` comes from the lobby snapshot,
  the same per-client source as `country`, so it is `-1` when the snapshot was
  missed, can differ between clients (7) and is matched by nickname (6).
- `country` is `0..3`. With no lobby snapshot it falls back to the nation the game
  keeps in its results, so AI rows carry one too (3).
