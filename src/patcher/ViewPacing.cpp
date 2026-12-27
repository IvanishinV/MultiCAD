#include "pch.h"
#include "ViewPacing.h"

#include "GameIni.h"
#include "Log.h"

#include <algorithm>

// One address set per game dll build: two call instructions the stubs below take
// the place of, and what they call.
struct PacingLayout
{
    // `call scrollHandler` in the input routine, once per loop iteration.
    uintptr_t scrollHandlerCall;
    uintptr_t scrollHandler;

    // `push dy; push dx; call addScrollTarget` in the scroll handler, when the mouse is
    // at a screen edge or an arrow key is down.
    uintptr_t scrollStepCall;
    uintptr_t addScrollTarget;
};

// Resource War v2.3 and v2.4, RWG, Black Sea and Europe 2015.
static constexpr PacingLayout kPacingRw
{
    0x000AE741, 0x00094FC0,
    0x0009510A, 0x0009A4A0,
};

static constexpr PacingLayout kPacingBlackGold
{
    0x000AE721, 0x00094F90,
    0x000950DA, 0x0009A470,
};

// v2.2, Hidden Stroke 2, FMRM and Gulf War.
static constexpr PacingLayout kPacingSs2
{
    0x000B23A1, 0x00097D40,
    0x00097E8A, 0x0009D3D0,
};

static constexpr PacingLayout kPacingSsV10
{
    0x0007260F, 0x0005E830,
    0x0005E968, 0x00063430,
};

static constexpr PacingLayout kPacingSsV12
{
    0x00081D6F, 0x0006D220,
    0x0006D358, 0x00071EC0,
};

static constexpr PacingLayout kPacingGoldEn
{
    0x0007F18F, 0x0006A990,
    0x0006AAC5, 0x0006F740,
};

static constexpr PacingLayout kPacingGoldDeRu
{
    0x00081DCF, 0x0006D3D0,
    0x0006D508, 0x00072060,
};

static constexpr PacingLayout kPacingGoldFr
{
    0x000820FF, 0x0006D450,
    0x0006D588, 0x00072070,
};

static const PacingLayout* PacingLayoutFor(const GameVersion version)
{
    switch (version)
    {
    case GameVersion::SS_RW_V2_3:
    case GameVersion::SS_RW_V2_4:
    case GameVersion::SS_BLACK_SEA:
    case GameVersion::SS_EUROPE_2015:
        return &kPacingRw;

    case GameVersion::SS_BLACK_GOLD:
        return &kPacingBlackGold;

    case GameVersion::SS_2:
    case GameVersion::HS_2:
    case GameVersion::FMRM_2_1_5_3:
        return &kPacingSs2;

    case GameVersion::SS_V1_0:
    case GameVersion::SS_HD_V1_1_RU:
    case GameVersion::SS_HD_V1_1_EN:
        return &kPacingSsV10;

    case GameVersion::SS_V1_2:
        return &kPacingSsV12;

    case GameVersion::SS_GOLD_EN:
    case GameVersion::SS_GOLD_HD_1_2_RU:
    case GameVersion::SS_GOLD_HD_1_2_INT:
        return &kPacingGoldEn;

    case GameVersion::SS_GOLD_DE:
    case GameVersion::SS_GOLD_RU:
        return &kPacingGoldDeRu;

    case GameVersion::SS_GOLD_FR:
        return &kPacingGoldFr;

    default:
        return nullptr;
    }
}

// The scroll steps were sized for this many loop iterations a second: the rate of
// the displays the game was made for, where it waits for every vertical blank.
static constexpr double kReferenceRate = 60.0;

// A longer iteration (a load, a stalled frame) scrolls no further than this, so the
// view does not leap after it.
static constexpr double kMaxPeriods = 6.0;

// Read by the stubs, which reach them by name. They live outside any namespace for
// the inline assembler.
static void* g_scrollHandler{ nullptr };
static void* g_scrollHandlerReturn{ nullptr };
static void* g_addScrollTarget{ nullptr };
static void* g_scrollStepReturn{ nullptr };

static LONGLONG g_counterFrequency{ 0 };
static LONGLONG g_iterationStart{ 0 };
static double   g_iterationPeriods{ 1.0 };
static U32      g_iteration{ 0 };
static U32      g_stepIteration{ 0 };
static double   g_carryX{ 0.0 };
static double   g_carryY{ 0.0 };

static __declspec(noinline) void __cdecl NoteIteration()
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);

    g_iterationPeriods = g_iterationStart == 0
                       ? 1.0
                       : std::min(static_cast<double>(now.QuadPart - g_iterationStart) * kReferenceRate
                                      / static_cast<double>(g_counterFrequency),
                                  kMaxPeriods);

    g_iterationStart = now.QuadPart;
    ++g_iteration;
}

// The fraction a step loses to rounding carries into the next one, so slow scrolls
// do not stall. It is dropped when the scroll stops or turns.
static S32 ScaleAxis(const S32 step, double& carry)
{
    if (step == 0 || (step > 0) != (carry > 0.0))
        carry = 0.0;

    const double exact = static_cast<double>(step) * g_iterationPeriods + carry;
    const S32 whole = static_cast<S32>(exact);

    carry = exact - static_cast<double>(whole);

    return whole;
}

static __declspec(noinline) void __cdecl ScaleScrollStep(S32* const step)
{
    if (g_stepIteration + 1 != g_iteration)
    {
        g_carryX = 0.0;
        g_carryY = 0.0;
    }

    g_stepIteration = g_iteration;

    step[0] = ScaleAxis(step[0], g_carryX);
    step[1] = ScaleAxis(step[1], g_carryY);
}

// In place of `call scrollHandler`.
static __declspec(naked) void ScrollHandlerStub()
{
    __asm
    {
        call    NoteIteration
        call    dword ptr [g_scrollHandler]
        jmp     dword ptr [g_scrollHandlerReturn]
    }
}

// In place of `call addScrollTarget`: dx is at [esp], dy at [esp+4].
static __declspec(naked) void ScrollStepStub()
{
    __asm
    {
        mov     eax, esp
        push    eax
        call    ScaleScrollStep
        add     esp, 4
        call    dword ptr [g_addScrollTarget]
        jmp     dword ptr [g_scrollStepReturn]
    }
}

static bool IsCallTo(const U8* const site, const U8* const callee)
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

namespace ViewPacing
{
    bool Install(GameGlobals& globals, const GameVersion version)
    {
        // Opt-in: on any display faster than 60 Hz it slows scrolling down to the
        // speed the game was made for, which players may have tuned around.
        if (GameIni::Read("Game", "ScrollPacing") != "1")
        {
            Log::Write("scroll pacing: off, ScrollPacing=1 is not in the ini");
            return false;
        }

        const PacingLayout* layout = PacingLayoutFor(version);
        if (layout == nullptr)
        {
            Log::Write("scroll pacing: off, not available for this game version");
            return false;
        }

        U8* const scrollHandlerCall = globals.getPtr<U8>(layout->scrollHandlerCall);
        U8* const scrollHandler     = globals.getPtr<U8>(layout->scrollHandler);
        U8* const scrollStepCall    = globals.getPtr<U8>(layout->scrollStepCall);
        U8* const addScrollTarget   = globals.getPtr<U8>(layout->addScrollTarget);

        if (!IsCallTo(scrollHandlerCall, scrollHandler) || !IsCallTo(scrollStepCall, addScrollTarget))
        {
            Log::Write("scroll pacing: off, the game code does not match");
            return false;
        }

        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);

        g_counterFrequency = frequency.QuadPart;
        g_iterationStart   = 0;
        g_iteration        = 0;
        g_stepIteration    = 0;

        g_scrollHandler       = scrollHandler;
        g_scrollHandlerReturn = scrollHandlerCall + 5;
        g_addScrollTarget     = addScrollTarget;
        g_scrollStepReturn    = scrollStepCall + 5;

        return WriteJump(scrollHandlerCall, reinterpret_cast<const void*>(&ScrollHandlerStub))
            && WriteJump(scrollStepCall, reinterpret_cast<const void*>(&ScrollStepStub));
    }
}
