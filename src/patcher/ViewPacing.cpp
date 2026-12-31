#include "pch.h"
#include "ViewPacing.h"

#include "CodeEdit.h"
#include "GameIni.h"

#include <algorithm>

// The scroll steps were sized for this many loop iterations a second: the rate of
// the displays the game was made for, where it waits for every vertical blank.
static constexpr double kReferenceRate = 60.0;

// A longer iteration (a load, a stalled frame) scrolls no further than this, so the
// view does not leap after it.
static constexpr double kMaxPeriods = 6.0;

using ScrollHandlerFn   = void __cdecl();
using AddScrollTargetFn = void __cdecl(S32 dx, S32 dy);

static ScrollHandlerFn*   g_scrollHandler{ nullptr };
static AddScrollTargetFn* g_addScrollTarget{ nullptr };

static LONGLONG g_counterFrequency{ 0 };
static LONGLONG g_iterationStart{ 0 };
static double   g_iterationPeriods{ 1.0 };
static U32      g_iteration{ 0 };
static U32      g_stepIteration{ 0 };
static double   g_carryX{ 0.0 };
static double   g_carryY{ 0.0 };

static void NoteIteration()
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

static void __cdecl ScrollHandler()
{
    NoteIteration();
    g_scrollHandler();
}

static void __cdecl AddScrollTarget(const S32 dx, const S32 dy)
{
    if (g_stepIteration + 1 != g_iteration)
    {
        g_carryX = 0.0;
        g_carryY = 0.0;
    }

    g_stepIteration = g_iteration;

    const S32 scaledX = ScaleAxis(dx, g_carryX);
    const S32 scaledY = ScaleAxis(dy, g_carryY);
    g_addScrollTarget(scaledX, scaledY);
}

FeatureSpec ViewPacing::Feature(const Layout& layout)
{
    return { "scroll pacing", [a = layout](CodeEdit& code)
    {
        // Opt-in: on any display faster than 60 Hz it slows scrolling down to the
        // speed the game was made for, which players may have tuned around.
        if (GameIni::Read("Game", "ScrollPacing") != "1")
            return "off, ScrollPacing=1 is not in the ini";

        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);

        g_counterFrequency = frequency.QuadPart;
        g_iterationStart   = 0;
        g_iteration        = 0;
        g_stepIteration    = 0;

        g_scrollHandler   = code.branch(a.scrollHandlerCall, a.scrollHandler, &ScrollHandler);
        g_addScrollTarget = code.branch(a.scrollStepCall, a.addScrollTarget, &AddScrollTarget);

        return code.apply();
    } };
}
