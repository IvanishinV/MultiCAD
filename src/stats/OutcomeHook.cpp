#include "pch.h"
#include "OutcomeHook.h"

#include "CodeEdit.h"
#include "StatsReporter.h"

#include <algorithm>
#include <mutex>
#include <vector>

namespace
{
    constexpr size_t kPlayerStride  = 0xB5;
    constexpr size_t kPlayerSlots   = 13;
    constexpr size_t kPlayerNameCap = 0x20;

    // The same RGB565 colour the menu record keeps at +0x20. The mis_players
    // parser copies it in at this offset, after the name and the status byte.
    constexpr size_t kPlayerNetId   = 0x21;

    // Tie, won, lost, left the game, then two empty texts still reachable.
    // Verified against Dat/lng (46..51) and SS1's intrtext.dat (33..38).
    constexpr int kOutcomeMax = 5;

    // __thiscall in the original: self in ecx,
    // everything else on the stack - which is what __fastcall produces once a
    // second register argument is declared and left unused.
    using PostInnerFn = void(__fastcall)(void* self, int edxUnused,
                                         int a2, int a3, const char* text, void* varargs);

    // Where the poster calls it.
    constexpr uintptr_t kInnerCall = 0x18;

    PostInnerFn*        g_inner{ nullptr };
    size_t              g_firstOutcomeText{ 0 };
    const char* const** g_textTable{ nullptr };
    const char*         g_playerTable{ nullptr };
    const S32*          g_var1{ nullptr };
    const S32*          g_localPlayer{ nullptr };
    const S32*          g_mapScheme{ nullptr };

    // One per announced player. Keyed by the game dll's own slot index, which
    // is unique - a nickname is not.
    struct Capture
    {
        S32         index{ -1 };
        S32         netId{ -1 };
        std::string name;
        int         code{ 0 };
    };

    std::mutex           g_outcomeMutex;
    std::vector<Capture> g_outcomes;
    S32                  g_scheme{ -1 };
    S32                  g_localIndex{ -1 };

    bool CodeForNetId(const S32 netId, int& code)
    {
        if (netId < 0)
            return false;

        for (const Capture& capture : g_outcomes)
        {
            if (capture.netId != netId)
                continue;

            code = capture.code;
            return true;
        }

        return false;
    }

    // Two players may share a nickname. If their verdicts differ nothing says
    // which row is which, so the caller is told nothing rather than something
    // wrong.
    bool CodeForName(const std::string& name, int& code)
    {
        bool found = false;

        for (const Capture& capture : g_outcomes)
        {
            if (capture.name != name)
                continue;

            if (!found)
            {
                code  = capture.code;
                found = true;
            }
            else if (code != capture.code)
            {
                return false;
            }
        }

        return found;
    }

    std::string ReadName(const char* name, size_t capacity)
    {
        size_t length = 0;
        while (length < capacity && name[length] != '\0')
            ++length;

        return std::string(name, length);
    }

    const char* PlayerRecord(S32 index)
    {
        if (g_playerTable == nullptr || index < 0 || static_cast<size_t>(index) >= kPlayerSlots)
            return nullptr;

        return g_playerTable + static_cast<size_t>(index) * kPlayerStride;
    }

    // Recognised by pointer identity against the table, not by contents: the text
    // arriving here is still the unsubstituted template, and this way a wrong
    // table address never matches rather than matching the wrong thing.
    bool OutcomeOfText(const char* text, int& outcome)
    {
        if (text == nullptr || g_textTable == nullptr)
            return false;

        const char* const* table = *g_textTable;
        if (table == nullptr)
            return false;

        for (int i = 0; i <= kOutcomeMax; ++i)
        {
            if (table[g_firstOutcomeText + i] == text)
            {
                outcome = i;
                return true;
            }
        }

        return false;
    }

    void NoteOutcome(const char* text)
    {
        int outcome = 0;
        if (!OutcomeOfText(text, outcome))
            return;

        const S32   index  = g_var1 != nullptr ? *g_var1 : -1;
        const char* record = PlayerRecord(index);

        if (record == nullptr)
            return;

        std::string name = ReadName(record, kPlayerNameCap);
        if (name.empty())
            return;

        const S32 netId = *reinterpret_cast<const U16*>(record + kPlayerNetId);

        const S32 local = g_localPlayer != nullptr ? *g_localPlayer : -1;

        {
            std::lock_guard<std::mutex> lock(g_outcomeMutex);

            auto existing = std::find_if(g_outcomes.begin(), g_outcomes.end(),
                                         [index](const Capture& c) { return c.index == index; });

            if (existing != g_outcomes.end())
                existing->code = outcome;
            else
                g_outcomes.push_back(Capture{ index, netId, name, outcome });

            // The emitter compares the announced player against the game dll's
            // own local index, so this is where the sender is known - and it
            // still knows after that player has walked out.
            if (index == local)
                g_localIndex = index;
        }
    }

    // A posted message means the match is running, so the map is loaded and the
    // scheme global means something. Cheaper than being told when loading ended.
    void SampleMapScheme()
    {
        if (g_mapScheme == nullptr)
            return;

        const S32 scheme = *g_mapScheme;
        if (scheme < 0)
            return;

        std::lock_guard<std::mutex> lock(g_outcomeMutex);
        g_scheme = scheme;
    }

    void __fastcall PostInner(void* const self, const int edx, const int a2, const int a3,
                              const char* const text, void* const varargs)
    {
        SampleMapScheme();
        NoteOutcome(text);
        g_inner(self, edx, a2, a3, text, varargs);
    }
}

FeatureSpec Stats::OutcomeFeature(const OutcomeLayout& layout)
{
    return { "match outcomes", [a = layout](CodeEdit& code)
    {
        g_inner            = code.branch(a.posterRva + kInnerCall, a.postInnerRva, &PostInner);
        g_firstOutcomeText = a.firstOutcomeText;
        g_textTable        = code.at<const char* const*>(a.textTableRva);
        g_playerTable      = code.at<const char>(a.playerTableRva);
        g_var1             = code.at<const S32>(a.var1Rva);
        g_localPlayer      = code.at<const S32>(a.localPlayerRva);
        g_mapScheme        = code.at<const S32>(a.mapSchemeRva);

        return code.apply();
    } };
}

namespace Stats
{
    void ResetOutcomes()
    {
        std::lock_guard<std::mutex> lock(g_outcomeMutex);
        g_outcomes.clear();
        g_scheme     = -1;
        g_localIndex = -1;
    }

    S32 LocalPlayerNetId()
    {
        std::lock_guard<std::mutex> lock(g_outcomeMutex);

        for (const Capture& capture : g_outcomes)
        {
            if (capture.index == g_localIndex)
                return capture.netId;
        }

        return -1;
    }

    bool LeftEarly(const S32 netId, const std::string& name)
    {
        std::lock_guard<std::mutex> lock(g_outcomeMutex);

        // 3 is the announcement that names leaving explicitly. 4 and 5 exist in
        // the switch but have no text of their own, so nothing is claimed about
        // them here.
        int code = 0;

        return (CodeForNetId(netId, code) || CodeForName(name, code)) && code == 3;
    }

    S32 MapScheme()
    {
        std::lock_guard<std::mutex> lock(g_outcomeMutex);
        return g_scheme;
    }

    MatchOutcome OutcomeFor(const S32 netId, const std::string& name)
    {
        std::lock_guard<std::mutex> lock(g_outcomeMutex);

        // By id first: it is unique where a nickname is not.
        int code = 0;
        if (!CodeForNetId(netId, code) && !CodeForName(name, code))
            return MatchOutcome::Unknown;

        // 3 is "left the game" and 4..5 have no text of their own. The game
        // itself folds all three into a defeat for the local player, so they are
        // reported the same way here.
        switch (code)
        {
        case 0:  return MatchOutcome::Draw;
        case 1:  return MatchOutcome::Won;
        default: return MatchOutcome::Lost;
        }
    }
}
