#pragma once

#include <string>

#include "MatchStats.h"
#include "PatchTypes.h"
#include "types.h"

// Per-player win/lose, captured from the game dll while the match runs.
//
// The menu record carries no outcome - the field its multi.log writer tests is
// never written, which is why the game always says "YOU LOST". The verdict only
// exists as the game dll's per-player announcement, and that dll is gone before
// the results screen appears.
namespace Stats
{
    // The poster is hooked, not the emitter that calls it: the emitter writes the player
    // index to V1 and passes table[ITXT_OBR + outcome] straight through, so both are readable
    // from inside the poster.
    struct OutcomeLayout
    {
        uintptr_t posterRva;        // its one call is hooked
        uintptr_t postInnerRva;     // what the poster forwards to
        uintptr_t textTableRva;     // char**, resolved from dat/lng
        uintptr_t playerTableRva;   // player records, stride 0xB5
        uintptr_t var1Rva;          // token variable V1

        // Index of the player at this machine, which the emitter compares the
        // announced player against.
        uintptr_t localPlayerRva;

        // Landscape scheme: the first dword of XCHNG\ToGame\map_info. SS2's sixth,
        // clamped to 0..3, is the weather. Zero-initialised BSS also reads as 0
        // (summer), so it only means anything once a map is loaded - hence
        // sampling it from the hook rather than at patch time.
        uintptr_t mapSchemeRva;

        // ITXT_OBR, the tie announcement; won, lost and left follow it.
        size_t    firstOutcomeText;
    };

    // Without it the report has no outcomes.
    FeatureSpec OutcomeFeature(const OutcomeLayout& layout);

    // Called at match start, so a disconnect cannot leak a verdict into the next
    // report.
    void ResetOutcomes();

    // Matched on the id the game record keeps at +0x21, the same one the menu
    // record carries, so players sharing a nickname stay apart. Name is only a
    // fallback; Unknown when neither matches.
    MatchOutcome OutcomeFor(S32 netId, const std::string& name);

    // Separate from OutcomeFor so a quitter still reports the result of the
    // match they walked out of.
    bool LeftEarly(S32 netId, const std::string& name);

    // The sender's own id, which names a record outright. -1 when this machine's
    // own player was never announced.
    S32 LocalPlayerNetId();

    // 0 and up, or -1 if never read. Sampled during the match, not at patch time:
    // the global is zero-initialised BSS and 0 is also a valid scheme (summer),
    // so an early read cannot be told apart from a real one.
    S32 MapScheme();
}
