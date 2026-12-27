#include "pch.h"
#include "LoadingNames.h"

#include "Log.h"
#include "cad.h"
#include "renderer.h"

#include <algorithm>
#include <cstring>

// One address set per game dll build.
struct LoadingNamesLayout
{
    // `mov eax, ecx` where the name's RGB565 in cx meets the one of the "LOADING" caption.
    // The shades the game derives from it go to [esp+0x54].
    uintptr_t colourMerge;

    // `lea eax, [esp+0x54]; push 0x20; push eax; push 8; call brighten` after the shade loop.
    uintptr_t brightenCall;
    uintptr_t brighten;

    // loadscr.dat; +0x28 points at the 32-entry template the shades follow.
    uintptr_t loadScreen;

    // [Game] BrightnessScm0 / 100 as a float.
    uintptr_t interfaceBrightness;
};

//                                                         colourMerge brightenCall brighten loadScreen interfaceBrightness
static constexpr LoadingNamesLayout kLayoutSs2         { 0x0C2588,   0x0C2768,    0x07C8D0, 0x106F644, 0x0FB5C4 };
static constexpr LoadingNamesLayout kLayoutRwV23       { 0x0BD4C8,   0x0BD6A8,    0x07B980, 0x10AEA1C, 0x0EB6F8 };
static constexpr LoadingNamesLayout kLayoutRwV24       { 0x0BD4D8,   0x0BD6B8,    0x07B980, 0x10AEA1C, 0x0EB6F8 };
static constexpr LoadingNamesLayout kLayoutBlackGold   { 0x0BD4A8,   0x0BD688,    0x07B950, 0x109EBCC, 0x0EB8FC };

static const LoadingNamesLayout* LayoutFor(const GameVersion version)
{
    switch (version)
    {
    case GameVersion::SS_2:
    case GameVersion::HS_2:
    case GameVersion::FMRM_2_1_5_3:
        return &kLayoutSs2;

    case GameVersion::SS_RW_V2_3:
        return &kLayoutRwV23;

    case GameVersion::SS_RW_V2_4:
    case GameVersion::SS_EUROPE_2015:
    case GameVersion::SS_BLACK_SEA:
        return &kLayoutRwV24;

    case GameVersion::SS_BLACK_GOLD:
        return &kLayoutBlackGold;

    default:
        return nullptr;
    }
}

constexpr S32    kShadeCount = 32;
constexpr double kNameGain = 2.5;           // the game's boost of the lobby colour
constexpr double kTemplateGain = 0.002;     // per unit of a template entry's r + g + b

// Read by the stub, which reaches them by name. They live outside any namespace for
// the inline assembler.
static const U8* const* g_loadScreen{ nullptr };
static const float*     g_interfaceBrightness{ nullptr };
static void*            g_shadesReturn{ nullptr };

static S32 Red(const Pixel p)   { return (p >> 8) & 0xF8; }
static S32 Green(const Pixel p) { return (p >> 3) & 0xFC; }
static S32 Blue(const Pixel p)  { return (p & 0x1F) << 3; }

// The game applies the boost, the template and the interface brightness one after another,
// clamping each channel every time. Here they make one gain, cut where the brightest channel
// reaches 255.
static __declspec(noinline) void __cdecl BuildShades(const U32 colour, Pixel* const shades)
{
    const Pixel base = static_cast<Pixel>(colour);
    const S32 r = Red(base);
    const S32 g = Green(base);
    const S32 b = Blue(base);
    const S32 peak = std::max({ r, g, b });

    const Pixel* const shadeTemplate = *reinterpret_cast<const Pixel* const*>(*g_loadScreen + 0x28);

    for (S32 i = 0; i < kShadeCount; ++i)
    {
        const Pixel t = shadeTemplate[i];
        double gain = kNameGain * (Red(t) + Green(t) + Blue(t)) * kTemplateGain * *g_interfaceBrightness;
        if (peak * gain > 255.0)
            gain = 255.0 / peak;

        const S32 sr = static_cast<S32>(r * gain);
        const S32 sg = static_cast<S32>(g * gain);
        const S32 sb = static_cast<S32>(b * gain);
        shades[i] = static_cast<Pixel>(((sr & 0xF8) << 8) | ((sg & 0xFC) << 3) | (sb >> 3));
    }

    convertNotMagentaColors(shades, shades, kShadeCount);
}

// In place of the shade loop: cx holds the colour. The game cleans up the brighten call's
// arguments later, so they are pushed as it left them.
static __declspec(naked) void ShadesStub()
{
    __asm
    {
        lea     eax, [esp + 0x54]
        push    eax
        push    ecx
        call    BuildShades
        add     esp, 8
        lea     eax, [esp + 0x54]
        push    0x20
        push    eax
        push    8
        jmp     dword ptr [g_shadesReturn]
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

namespace LoadingNames
{
    bool Install(GameGlobals& globals, const GameVersion version)
    {
        const LoadingNamesLayout* const layout = LayoutFor(version);
        if (layout == nullptr)
        {
            Log::Write("loading screen names: off, not needed in this game version");
            return false;
        }

        U8* const colourMerge     = globals.getPtr<U8>(layout->colourMerge);
        U8* const brightenCall    = globals.getPtr<U8>(layout->brightenCall);
        const U8* const brighten  = globals.getPtr<U8>(layout->brighten);

        static constexpr U8 kMerge[]{ 0x8B, 0xC1, 0x25, 0xFF, 0xFF, 0x00, 0x00 };
        static constexpr U8 kArguments[]{ 0x8D, 0x44, 0x24, 0x54, 0x6A, 0x20, 0x50, 0x6A, 0x08 };

        if (std::memcmp(colourMerge, kMerge, sizeof(kMerge)) != 0
            || std::memcmp(brightenCall - sizeof(kArguments), kArguments, sizeof(kArguments)) != 0
            || !IsCallTo(brightenCall, brighten))
        {
            Log::Write("loading screen names: off, the game code does not match");
            return false;
        }

        g_loadScreen          = globals.getPtr<const U8*>(layout->loadScreen);
        g_interfaceBrightness = globals.getPtr<float>(layout->interfaceBrightness);
        g_shadesReturn        = brightenCall + 5;

        return WriteJump(colourMerge, reinterpret_cast<const void*>(&ShadesStub));
    }
}
