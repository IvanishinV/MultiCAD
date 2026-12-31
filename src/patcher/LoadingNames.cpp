#include "pch.h"
#include "LoadingNames.h"

#include "CodeEdit.h"
#include "cad.h"
#include "renderer.h"

#include <algorithm>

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

FeatureSpec LoadingNames::Feature(const Layout& layout)
{
    return { "loading screen names", [a = layout](CodeEdit& code)
    {
        static constexpr U8 kMerge[]{ 0x8B, 0xC1, 0x25, 0xFF, 0xFF, 0x00, 0x00 };
        static constexpr U8 kArguments[]{ 0x8D, 0x44, 0x24, 0x54, 0x6A, 0x20, 0x50, 0x6A, 0x08 };

        code.bytes(a.colourMerge, kMerge, &ShadesStub);
        code.bytes(a.brightenCall - sizeof(kArguments), kArguments);
        code.branch<void()>(a.brightenCall, a.brighten);

        g_loadScreen          = code.at<const U8*>(a.loadScreen);
        g_interfaceBrightness = code.at<const float>(a.interfaceBrightness);
        g_shadesReturn        = code.at<void>(a.brightenCall + 5);

        return code.apply();
    } };
}
