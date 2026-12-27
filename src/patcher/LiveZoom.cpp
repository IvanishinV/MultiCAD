#include "pch.h"
#include "LiveZoom.h"

#include "cad.h"
#include "GameDllHooks.h"
#include "GameIni.h"
#include "Log.h"
#include "ScreenConfig.h"
#include "UIFilter.h"
#include "ZoomScaler.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

// The address operands of an instruction pair that reads the window's mouse.
struct ZoomMouseRead
{
    uintptr_t x;
    uintptr_t y;
};

struct ZoomLayout
{
    // The map view, read every frame. FUN_1009a250 sets it to the surface size at the match start.
    uintptr_t viewWidth;
    uintptr_t viewHeight;

    // Where the view is to scroll, and where it is, aligned to 16x8.
    uintptr_t targetX;
    uintptr_t targetY;
    uintptr_t scrollX;
    uintptr_t scrollY;

    uintptr_t setScrollTarget;  // cdecl (x, y), kept within the map
    uintptr_t notifyScroll;     // cdecl (dx, dy), to the interface elements
    uintptr_t applyScroll;      // cdecl, once per frame

    // The map's left, top, right, bottom: setScrollTarget keeps the view within.
    uintptr_t mapBounds;

    // The map's redraw grid of 16x8 cells: columns, rows, flags. FUN_10094b00 sizes it to the screen.
    uintptr_t mapGrid;

    // Make the frame redraw every interface element and recompute the map cells they cover.
    uintptr_t uiRedrawAll;
    uintptr_t uiChanged;

    // Interface elements, linked through +8 as in FUN_10095210. The battlefield is one of
    // them, the whole screen in size, with the 'FILD' event area.
    uintptr_t uiElements;

    // Decor (chat, timers, PAUSE, frame lines by the panels), linked through +4. It draws into
    // the map picture with its vtable +0x1C, clipped to the window rect.
    uintptr_t decor;

    // FUN_1009be40 keeps what is under the cursor in 64 px rows, with its x, y, width, height.
    // It draws the cursor only when it moved, or when FUN_1009bd50 finds this set.
    uintptr_t cursorSaved;
    uintptr_t cursorRect;
    uintptr_t cursorRedraw;

    // The window's mouse position, and the cursor's, which FUN_1009bd50 copies from it.
    uintptr_t mouseX;
    uintptr_t mouseY;
    uintptr_t cursorX;
    uintptr_t cursorY;
    uintptr_t eventAreas;

    // Calls that look for what is under the mouse on the battlefield.
    std::span<const uintptr_t> hoverCalls;
    uintptr_t hover;            // cdecl (active), the cursor over the interface and the battlefield
    uintptr_t entitiesCall;
    uintptr_t entities;         // cdecl, the units under the window's mouse
    uintptr_t cursorTypeCall;
    uintptr_t cursorType;       // cdecl (x, y, result)

    // A press on the battlefield keeps the cursor in the view until the release: this call
    // sets the rect for ClipCursor.
    uintptr_t dragClipCall;
    uintptr_t setRectImport;

    // Units within 255 px of the window's mouse show through what covers them. Each unit and
    // object type has its own copy of the check, such as FUN_10008e60 and FUN_10005670.
    std::span<const ZoomMouseRead> nearMouse;

    // Zoomed out, the main, back and stencil buffers hold the view, larger than the screen.
    // FUN_10098a00, the pick at a view point, reads the stencil through the cad pointer with
    // the surface's width and height: the operand of that pointer load.
    uintptr_t pickCadPointer;
    uintptr_t cadPointer;

    // FUN_10094bf0 redraws everything; its map grid mark reads the surface size.
    uintptr_t redrawWidthOperand;
    uintptr_t redrawHeightOperand;
    uintptr_t surfaceWidth;
    uintptr_t surfaceHeight;
};

// The addresses the hooks have for version V already.
template<GameVersion V>
static constexpr ZoomLayout withHookAddresses(ZoomLayout layout)
{
    constexpr const UiAddresses& ui = UiTraits<V>::addresses;
    constexpr const DrawListAddresses& drawList = DrawListTraits<V>::addresses;

    layout.viewWidth = ui.screenWidth;
    layout.viewHeight = ui.screenHeight;
    layout.scrollX = drawList.scrollX;
    layout.scrollY = drawList.scrollY;
    layout.mapGrid = drawList.dirtyGrid;
    layout.uiChanged = ui.updateUiFlag;
    layout.decor = ui.pointedUiElem + 0xC;
    layout.mouseX = ui.mouseX;
    layout.mouseY = ui.mouseY;
    layout.eventAreas = ui.uiEventAreas;
    layout.cadPointer = ui.cadPtr;
    layout.surfaceWidth = ui.pointedUiElem + 0x18;
    layout.surfaceHeight = ui.pointedUiElem + 0x14;
    return layout;
}

static constexpr uintptr_t kHoverCallsRwV24[]{ 0x000C442C, 0x000C449E, 0x000C44C7 };

static constexpr ZoomMouseRead kNearMouseRwV24[]
{
    { 0x0000567D, 0x00005684 }, { 0x00005DC9, 0x00005DC4 }, { 0x000065D4, 0x000065CC },
    { 0x00007097, 0x00007092 }, { 0x00008FB7, 0x00008FB2 }, { 0x0000C370, 0x0000C368 },
    { 0x0000D038, 0x0000D030 }, { 0x0000DF09, 0x0000DF04 }, { 0x0000F499, 0x0000F494 },
    { 0x0000FF75, 0x0000FF70 }, { 0x0001087D, 0x00010878 }, { 0x000114E7, 0x000114E2 },
    { 0x00013656, 0x00013651 }, { 0x00014839, 0x00014834 },
};

static constexpr ZoomLayout kZoomRwV24 = withHookAddresses<GameVersion::SS_RW_V2_4>(
{
    .targetX = 0x010A94FC,
    .targetY = 0x010A94F8,
    .setScrollTarget = 0x0009A410,
    .notifyScroll = 0x00095120,
    .applyScroll = 0x0009A530,
    .mapBounds = 0x010A94E8,
    .uiRedrawAll = 0x0107AAB0,
    .uiElements = 0x0107AAC0,
    .cursorSaved = 0x010ABC20,
    .cursorRect = 0x010ADC28,
    .cursorRedraw = 0x010ADC38,
    .cursorX = 0x010ADCD8,
    .cursorY = 0x010ADCD4,
    .hoverCalls = kHoverCallsRwV24,
    .hover = 0x00094D90,
    .entitiesCall = 0x000C4488,
    .entities = 0x00055FF0,
    .cursorTypeCall = 0x0009BE5A,
    .cursorType = 0x00095150,
    .dragClipCall = 0x0009AA6E,
    .setRectImport = 0x000DE188,
    .nearMouse = kNearMouseRwV24,
    .pickCadPointer = 0x00098A34,
    .redrawWidthOperand = 0x00094C6B,
    .redrawHeightOperand = 0x00094C65,
});

// RW 2.3 is RW 2.4 but for the frame loop, 0x10 lower.
static constexpr uintptr_t kHoverCallsRwV23[]{ 0x000C441C, 0x000C448E, 0x000C44B7 };

static constexpr ZoomLayout kZoomRwV23 = []
{
    ZoomLayout layout = withHookAddresses<GameVersion::SS_RW_V2_3>(kZoomRwV24);
    layout.hoverCalls = kHoverCallsRwV23;
    layout.entitiesCall = 0x000C4478;
    return layout;
}();

static constexpr uintptr_t kHoverCallsBlackGold[]{ 0x000C434C, 0x000C43BE, 0x000C43E7 };

static constexpr ZoomMouseRead kNearMouseBlackGold[]
{
    { 0x0000567D, 0x00005684 }, { 0x00005DC9, 0x00005DC4 }, { 0x000066D4, 0x000066CC },
    { 0x00007197, 0x00007192 }, { 0x000090B7, 0x000090B2 }, { 0x0000C470, 0x0000C468 },
    { 0x0000D138, 0x0000D130 }, { 0x0000E009, 0x0000E004 }, { 0x0000F599, 0x0000F594 },
    { 0x0000FE95, 0x0000FE90 }, { 0x0001079D, 0x00010798 }, { 0x00011407, 0x00011402 },
    { 0x00013576, 0x00013571 }, { 0x00014759, 0x00014754 },
};

static constexpr ZoomLayout kZoomBlackGold = withHookAddresses<GameVersion::SS_BLACK_GOLD>(
{
    .targetX = 0x010996AC,
    .targetY = 0x010996A8,
    .setScrollTarget = 0x0009A3E0,
    .notifyScroll = 0x000950F0,
    .applyScroll = 0x0009A500,
    .mapBounds = 0x01099698,
    .uiRedrawAll = 0x0106AC60,
    .uiElements = 0x0106AC70,
    .cursorSaved = 0x0109BDD0,
    .cursorRect = 0x0109DDD8,
    .cursorRedraw = 0x0109DDE8,
    .cursorX = 0x0109DE88,
    .cursorY = 0x0109DE84,
    .hoverCalls = kHoverCallsBlackGold,
    .hover = 0x00094D60,
    .entitiesCall = 0x000C43A8,
    .entities = 0x00055FE0,
    .cursorTypeCall = 0x0009BE2A,
    .cursorType = 0x00095120,
    .dragClipCall = 0x0009AA3E,
    .setRectImport = 0x000DE188,
    .nearMouse = kNearMouseBlackGold,
    .pickCadPointer = 0x00098A04,
    .redrawWidthOperand = 0x00094C3B,
    .redrawHeightOperand = 0x00094C35,
});

// SS2 has one more unit type with its own near-mouse check.
static constexpr uintptr_t kHoverCallsSs2[]{ 0x000C963C, 0x000C9698, 0x000C96C1 };

static constexpr ZoomMouseRead kNearMouseSs2[]
{
    { 0x0000581D, 0x00005824 }, { 0x00005F19, 0x00005F14 }, { 0x0000632A, 0x00006322 },
    { 0x000067A5, 0x0000679D }, { 0x00007247, 0x00007242 }, { 0x00009107, 0x00009102 },
    { 0x0000C4F0, 0x0000C4E8 }, { 0x0000D178, 0x0000D170 }, { 0x0000E029, 0x0000E024 },
    { 0x0000F549, 0x0000F544 }, { 0x00010020, 0x0001001B }, { 0x00010A7F, 0x00010A7A },
    { 0x000116A7, 0x000116A2 }, { 0x00013806, 0x00013801 }, { 0x00014A09, 0x00014A04 },
};

static constexpr ZoomLayout kZoomSs2 = withHookAddresses<GameVersion::SS_2>(
{
    .targetX = 0x0106A124,
    .targetY = 0x0106A120,
    .setScrollTarget = 0x0009D340,
    .notifyScroll = 0x00097EA0,
    .applyScroll = 0x0009D460,
    .mapBounds = 0x0106A110,
    .uiRedrawAll = 0x0103B6D8,
    .uiElements = 0x0103B6E8,
    .cursorSaved = 0x0106C848,
    .cursorRect = 0x0106E850,
    .cursorRedraw = 0x0106E860,
    .cursorX = 0x0106E900,
    .cursorY = 0x0106E8FC,
    .hoverCalls = kHoverCallsSs2,
    .hover = 0x00097AA0,
    .entitiesCall = 0x000C9682,
    .entities = 0x00055FF0,
    .cursorTypeCall = 0x0009EFCA,
    .cursorType = 0x00097ED0,
    .dragClipCall = 0x0009DACE,
    .setRectImport = 0x000EB1CC,
    .nearMouse = kNearMouseSs2,
    .pickCadPointer = 0x0009B8B4,
    .redrawWidthOperand = 0x0009797B,
    .redrawHeightOperand = 0x00097975,
});

// SS1 Gold is the same engine; its frame loop runs more per frame but nothing else reads the mouse.
static constexpr uintptr_t kHoverCallsGoldEn[]{ 0x0008DA8D, 0x0008DADF, 0x0008DB08 };

static constexpr ZoomMouseRead kNearMouseGoldEn[]
{
    { 0x00002BAD, 0x00002BB4 }, { 0x0000327E, 0x00003275 }, { 0x000036A0, 0x0000369A },
    { 0x00003B13, 0x00003B0D }, { 0x000043B5, 0x000043B0 }, { 0x000060BB, 0x000060B6 },
    { 0x00007CCD, 0x00007CC7 }, { 0x000088C0, 0x000088BA }, { 0x000094BB, 0x000094B6 },
    { 0x0000A82F, 0x0000A82A }, { 0x0000B27A, 0x0000B275 }, { 0x0000BCCC, 0x0000BCC6 },
    { 0x0000DA77, 0x0000DA72 }, { 0x0000EA5F, 0x0000EA5A },
};

static constexpr ZoomLayout kZoomGoldEn = withHookAddresses<GameVersion::SS_GOLD_EN>(
{
    .targetX = 0x0037E914,
    .targetY = 0x0037E910,
    .setScrollTarget = 0x0006F6D0,
    .notifyScroll = 0x0006AAE0,
    .applyScroll = 0x0006F7C0,
    .mapBounds = 0x0037E900,
    .uiRedrawAll = 0x0034FEF0,
    .uiElements = 0x0034FF00,
    .cursorSaved = 0x00380FE8,
    .cursorRect = 0x00382FE8,
    .cursorRedraw = 0x00382FF8,
    .cursorX = 0x00383078,
    .cursorY = 0x00383074,
    .hoverCalls = kHoverCallsGoldEn,
    .hover = 0x0006A780,
    .entitiesCall = 0x0008DACE,
    .entities = 0x0003D1A0,
    .cursorTypeCall = 0x00070F96,
    .cursorType = 0x0006AB10,
    .dragClipCall = 0x0006FD3E,
    .setRectImport = 0x000A4168,
    .nearMouse = kNearMouseGoldEn,
    .pickCadPointer = 0x0006DFD4,
    .redrawWidthOperand = 0x0006A671,
    .redrawHeightOperand = 0x0006A66B,
});

// Gold HD 1.2 (both builds) is Gold EN with its redraw grids moved.
static constexpr ZoomLayout kZoomGoldHd = withHookAddresses<GameVersion::SS_GOLD_HD_1_2_INT>(kZoomGoldEn);

// Gold DE and RU are one build but for cad state offsets, none of them read here.
static constexpr uintptr_t kHoverCallsGoldDe[]{ 0x0009091D, 0x0009096F, 0x00090998 };

static constexpr ZoomMouseRead kNearMouseGoldDe[]
{
    { 0x00002C9D, 0x00002CA4 }, { 0x0000337E, 0x00003375 }, { 0x000037A4, 0x0000379E },
    { 0x00003C15, 0x00003C0F }, { 0x000044F7, 0x000044F2 }, { 0x000061F9, 0x000061F4 },
    { 0x00007F1F, 0x00007F19 }, { 0x00008B3E, 0x00008B38 }, { 0x0000976D, 0x00009768 },
    { 0x0000AB0F, 0x0000AB0A }, { 0x0000B3CC, 0x0000B3C7 }, { 0x0000BE5E, 0x0000BE58 },
    { 0x0000DC06, 0x0000DC01 }, { 0x0000EC0F, 0x0000EC0A },
};

static constexpr ZoomLayout kZoomGoldDe = withHookAddresses<GameVersion::SS_GOLD_DE>(
{
    .targetX = 0x0037E8D4,
    .targetY = 0x0037E8D0,
    .setScrollTarget = 0x00071FF0,
    .notifyScroll = 0x0006D520,
    .applyScroll = 0x000720E0,
    .mapBounds = 0x0037E8C0,
    .uiRedrawAll = 0x0034FEA8,
    .uiElements = 0x0034FEB8,
    .cursorSaved = 0x00380FA8,
    .cursorRect = 0x00382FB0,
    .cursorRedraw = 0x00382FC0,
    .cursorX = 0x00383040,
    .cursorY = 0x0038303C,
    .hoverCalls = kHoverCallsGoldDe,
    .hover = 0x0006D1D0,
    .entitiesCall = 0x0009095E,
    .entities = 0x0003E520,
    .cursorTypeCall = 0x0007382A,
    .cursorType = 0x0006D550,
    .dragClipCall = 0x0007264E,
    .setRectImport = 0x000A6164,
    .nearMouse = kNearMouseGoldDe,
    .pickCadPointer = 0x00070834,
    .redrawWidthOperand = 0x0006D0C1,
    .redrawHeightOperand = 0x0006D0BB,
});

// Gold FR is DE's code with its data moved, plus a message box frame that draws no map: its hover call is left alone.
static constexpr uintptr_t kHoverCallsGoldFr[]{ 0x00090D37, 0x00090D89, 0x00090DB2 };

static constexpr ZoomLayout kZoomGoldFr = withHookAddresses<GameVersion::SS_GOLD_FR>(
{
    .targetX = 0x003828F4,
    .targetY = 0x003828F0,
    .setScrollTarget = 0x00072000,
    .notifyScroll = 0x0006D5A0,
    .applyScroll = 0x000720F0,
    .mapBounds = 0x003828E0,
    .uiRedrawAll = 0x00353EC8,
    .uiElements = 0x00353ED8,
    .cursorSaved = 0x00384FC8,
    .cursorRect = 0x00386FD0,
    .cursorRedraw = 0x00386FE0,
    .cursorX = 0x00387060,
    .cursorY = 0x0038705C,
    .hoverCalls = kHoverCallsGoldFr,
    .hover = 0x0006D250,
    .entitiesCall = 0x00090D78,
    .entities = 0x0003E520,
    .cursorTypeCall = 0x0007384A,
    .cursorType = 0x0006D5D0,
    .dragClipCall = 0x0007265E,
    .setRectImport = 0x000A8170,
    .nearMouse = kNearMouseGoldDe,
    .pickCadPointer = 0x00070844,
    .redrawWidthOperand = 0x0006D141,
    .redrawHeightOperand = 0x0006D13B,
});

// SS 1.2 is Gold's code built apart: the same functions with other registers and addresses.
static constexpr uintptr_t kHoverCallsSsV12[]{ 0x0009069D, 0x000906EF, 0x00090718 };

static constexpr ZoomMouseRead kNearMouseSsV12[]
{
    { 0x00002C8D, 0x00002C94 }, { 0x00003364, 0x0000335B }, { 0x00003792, 0x0000378A },
    { 0x00003C03, 0x00003BFB }, { 0x000044E3, 0x000044DE }, { 0x000061C3, 0x000061BE },
    { 0x00007EDD, 0x00007ED5 }, { 0x00008B14, 0x00008B0C }, { 0x00009738, 0x00009733 },
    { 0x0000AAB5, 0x0000AAB0 }, { 0x0000B334, 0x0000B32F }, { 0x0000BDAC, 0x0000BDA4 },
    { 0x0000DB32, 0x0000DB2D }, { 0x0000EB15, 0x0000EB10 },
};

static constexpr ZoomLayout kZoomSsV12 = withHookAddresses<GameVersion::SS_V1_2>(
{
    .targetX = 0x0037E96C,
    .targetY = 0x0037E968,
    .setScrollTarget = 0x00071E50,
    .notifyScroll = 0x0006D370,
    .applyScroll = 0x00071F40,
    .mapBounds = 0x0037E958,
    .uiRedrawAll = 0x0034FF40,
    .uiElements = 0x0034FF50,
    .cursorSaved = 0x00381040,
    .cursorRect = 0x00383048,
    .cursorRedraw = 0x00383058,
    .cursorX = 0x003830D8,
    .cursorY = 0x003830D4,
    .hoverCalls = kHoverCallsSsV12,
    .hover = 0x0006D000,
    .entitiesCall = 0x000906DE,
    .entities = 0x0003E220,
    .cursorTypeCall = 0x0007369A,
    .cursorType = 0x0006D3A0,
    .dragClipCall = 0x000724AE,
    .setRectImport = 0x000A6164,
    .nearMouse = kNearMouseSsV12,
    .pickCadPointer = 0x000706D4,
    .redrawWidthOperand = 0x0006CEC1,
    .redrawHeightOperand = 0x0006CEBB,
});

// SS 1.0 has one hover call for both inactive cases and one more unit type with a near-mouse check.
static constexpr uintptr_t kHoverCallsSsV10[]{ 0x00080012, 0x0008002C };

static constexpr ZoomMouseRead kNearMouseSsV10[]
{
    { 0x0000293D, 0x00002944 }, { 0x00002FC7, 0x00002FBE }, { 0x000033F8, 0x000033F0 },
    { 0x000038C3, 0x000038BB }, { 0x00004356, 0x00004351 }, { 0x00005754, 0x0000574E },
    { 0x00005FB5, 0x00005FB0 }, { 0x00007CA0, 0x00007C98 }, { 0x000088C7, 0x000088BF },
    { 0x000094F8, 0x000094F3 }, { 0x0000A848, 0x0000A843 }, { 0x0000B2B4, 0x0000B2AF },
    { 0x0000BD4F, 0x0000BD47 }, { 0x0000DAE5, 0x0000DAE0 }, { 0x0000EAE8, 0x0000EAE3 },
};

static constexpr ZoomLayout kZoomSsV10 = withHookAddresses<GameVersion::SS_V1_0>(
{
    .targetX = 0x0036C014,
    .targetY = 0x0036C010,
    .setScrollTarget = 0x000633C0,
    .notifyScroll = 0x0005E980,
    .applyScroll = 0x000634B0,
    .mapBounds = 0x0036C000,
    .uiRedrawAll = 0x0033D5E8,
    .uiElements = 0x0033D5F8,
    .cursorSaved = 0x0036E4E0,
    .cursorRect = 0x003704E8,
    .cursorRedraw = 0x003704F8,
    .cursorX = 0x00370568,
    .cursorY = 0x00370564,
    .hoverCalls = kHoverCallsSsV10,
    .hover = 0x0005E610,
    .entitiesCall = 0x00080001,
    .entities = 0x00031730,
    .cursorTypeCall = 0x00064BAA,
    .cursorType = 0x0005E9B0,
    .dragClipCall = 0x00063A1E,
    .setRectImport = 0x00095160,
    .nearMouse = kNearMouseSsV10,
    .pickCadPointer = 0x00061C64,
    .redrawWidthOperand = 0x0005E501,
    .redrawHeightOperand = 0x0005E4FB,
});

// HD 1.1 (en and ru share its game dll) is SS 1.0 patched; nothing the zoom uses changed.
static constexpr ZoomLayout kZoomHdV11 = withHookAddresses<GameVersion::SS_HD_V1_1_RU>(kZoomSsV10);

// Black Sea's game dll is RW 2.4's but for data paths and a tag; Europe 2015's is the same, packed.
// FMRM's game code, unpacked, is SS2's; HS2's is too but for a tag.
static const ZoomLayout* layoutFor(const GameVersion version)
{
    switch (version)
    {
    case GameVersion::SS_RW_V2_4:
    case GameVersion::SS_EUROPE_2015:
    case GameVersion::SS_BLACK_SEA:
        return &kZoomRwV24;

    case GameVersion::SS_RW_V2_3:
        return &kZoomRwV23;

    case GameVersion::SS_BLACK_GOLD:
        return &kZoomBlackGold;

    case GameVersion::SS_2:
    case GameVersion::HS_2:
    case GameVersion::FMRM_2_1_5_3:
        return &kZoomSs2;

    case GameVersion::SS_GOLD_EN:
        return &kZoomGoldEn;

    case GameVersion::SS_GOLD_HD_1_2_INT:
    case GameVersion::SS_GOLD_HD_1_2_RU:
        return &kZoomGoldHd;

    case GameVersion::SS_GOLD_DE:
    case GameVersion::SS_GOLD_RU:
        return &kZoomGoldDe;

    case GameVersion::SS_GOLD_FR:
        return &kZoomGoldFr;

    case GameVersion::SS_V1_2:
        return &kZoomSsV12;

    case GameVersion::SS_V1_0:
        return &kZoomSsV10;

    case GameVersion::SS_HD_V1_1_RU:
        return &kZoomHdV11;

    default:
        return nullptr;
    }
}

// Each wheel notch zooms by the same ratio, up to the most allowed. Zoomed in, the map view
// gets smaller by it and is scaled up to the screen; zoomed out, larger and shrunk to it.
static constexpr double kDefaultZoomIn = 2.0;
static constexpr double kMaxZoomIn = 4.0;
static constexpr double kDefaultZoomOut = 2.0;
static constexpr double kMaxZoomOut = 4.0;
static constexpr int kDefaultZoomSteps = 4;
static constexpr int kMaxZoomSteps = 8;
static constexpr int kWheelNotch = WHEEL_DELTA;

// applyScroll shows the map from the 16x8 cell the target is in.
static constexpr S32 kCellWidth = 16;
static constexpr S32 kCellHeight = 8;

struct ZoomEventArea
{
    S32 tag;
    S32 x;
    S32 y;
    S32 width;
    S32 height;
    S32 flags;
    S32 flags2;
    ZoomEventArea* next;
};

static_assert(offsetof(ZoomEventArea, next) == 0x1C);

static constexpr S32 kBattlefieldTag = 'FILD';
static constexpr S32 kAreaDisabled = 0x200;

struct ZoomUiElement
{
    void* vtable;
    ZoomUiElement* link4;
    ZoomUiElement* link8;
    S32 left;
    S32 top;
    S32 right;
    S32 bottom;
    const ZoomEventArea* area;
    S32 type;
};

static_assert(offsetof(ZoomUiElement, type) == 0x20);

struct ZoomDecor
{
    void** vtable;
    ZoomDecor* link4;
    ZoomDecor* link8;
    S32 left;
    S32 top;
    S32 right;
    S32 bottom;
    S32 x;
    S32 y;
    void* sprite;
    void* palette;
    S32 type;
};

static_assert(offsetof(ZoomDecor, type) == 0x2C);

static constexpr size_t kDecorDraw = 0x1C / sizeof(void*);
static constexpr S32 kCursorSavedStride = 64 * sizeof(Pixel);

struct CadView
{
    Rect            clip;
    RendererSurface surface;
};

namespace
{
    // [Game] ZoomIn, ZoomOut, ZoomSteps (notches to double) and ZoomFilter (sharp or smooth).
    struct Settings
    {
        double zoomIn{ kDefaultZoomIn };
        double zoomOut{ kDefaultZoomOut };
        int steps{ kDefaultZoomSteps };
        int minLevel{ 0 };
        int maxLevel{ 0 };
        bool sharp{ true };
    };

    struct Game
    {
        S32* viewWidth;
        S32* viewHeight;
        S32* targetX;
        S32* targetY;
        S32* scrollX;
        S32* scrollY;
        void(__cdecl* setScrollTarget)(S32, S32);
        void(__cdecl* notifyScroll)(S32, S32);
        void(__cdecl* applyScroll)();
        const S32* mapBounds;
        S32* mapGrid;
        S32* uiRedrawAll;
        S32* uiChanged;
        ZoomUiElement** uiElements;
        ZoomDecor** decor;
        const U8* cursorSaved;
        S32* cursorRect;
        S32* cursorRedraw;
        S32* mouseX;
        S32* mouseY;
        S32* cursorX;
        S32* cursorY;
        ZoomEventArea** eventAreas;
        void(__cdecl* hover)(int);
        void(__cdecl* entities)();
        void(__cdecl* cursorType)(int, int, int*);
    };

    // The screen shows `width` x `height` of the map from (shownX, shownY), `offsetX`, `offsetY`
    // into the game's view. Zoomed, the game draws a cell more each way than the screen shows,
    // and the picture starts at the target inside it: the cell alignment would shift it by up
    // to a cell, scaled up.
    struct View
    {
        int level{ 0 };
        S32 width{ 0 };
        S32 height{ 0 };
        S32 gameWidth{ 0 };
        S32 gameHeight{ 0 };
        S32 offsetX{ 0 };
        S32 offsetY{ 0 };
        S32 shownX{ 0 };
        S32 shownY{ 0 };

        // The screen's rect on the strategic map, which a scroll redraws at its old place and its new.
        S32 rectWidth{ 0 };
        S32 rectHeight{ 0 };
    };

    // The map copies land here instead of the screen, the view in its top left corner.
    // A margin past the screen size takes copies of grid cells beyond the view.
    struct World
    {
        std::vector<Pixel> pixels;
        S32 stride{ 0 };
        S32 rows{ 0 };
        void* screenRenderer{ nullptr };
        U32 screenPitch{ 0 };
        bool redirected{ false };
    };

    struct Frame
    {
        bool recompose{ false };
        std::vector<ZoomRect> ui;
        std::vector<ZoomRect> lastUi;

        // Zoomed out: the frame's map copies, and the decor now and where it was drawn last.
        std::vector<ZoomRect> copies;
        std::vector<ZoomRect> decor;
        std::vector<ZoomRect> decorShown;
        std::vector<Pixel> decorUnder;
    };

    struct Input
    {
        int dragButtons{ 0 };
        int mapDepth{ 0 };
        int wheelDelta{ 0 };
        int pendingNotches{ 0 };
    };

    // What the patched game code reads and calls instead of its own: it outlives an uninstall.
    struct Redirects
    {
        // Where the show-through checks find the mouse.
        S32 nearMouseX{ 0 };
        S32 nearMouseY{ 0 };

        // What FUN_10094bf0 marks for a full map redraw, and what the pick reads: the buffers.
        S32 redrawWidth{ 0 };
        S32 redrawHeight{ 0 };
        CadView pickView{};
        CadView* pickViewPointer{ &pickView };

        COPY_MAIN_BACK_SURFACES_PTR scrollBuffers{ nullptr };
    };
}

static Settings    g_settings;
static Game        g_game{};
static View        g_view;
static World       g_world;
static Frame       g_frame;
static Input       g_input;
static Redirects   g_redirects;
static ZoomStretch g_stretch;
static ZoomShrink  g_shrink;
static bool        g_installed{ false };

static void applyPendingZoom();

bool LiveZoom::ToView(int& x, int& y)
{
    if (!IsActive())
        return false;

    x = g_view.offsetX + static_cast<int>((2LL * x + 1) * g_view.width / (2LL * Screen::width_));
    y = g_view.offsetY + static_cast<int>((2LL * y + 1) * g_view.height / (2LL * Screen::height_));
    return true;
}

bool LiveZoom::ShownSize(int& width, int& height)
{
    if (!IsActive())
        return false;

    width = g_view.rectWidth;
    height = g_view.rectHeight;
    return true;
}

// Wherever the mouse is, so the circle grows with the zoom like the units in it.
static void refreshNearMouse()
{
    if (!g_installed)
        return;

    int x = *g_game.mouseX;
    int y = *g_game.mouseY;
    LiveZoom::ToView(x, y);
    g_redirects.nearMouseX = x;
    g_redirects.nearMouseY = y;
}

void LiveZoom::OnMouseMove()
{
    refreshNearMouse();
}

// No other area takes the mouse there.
static bool overBattlefield(const int x, const int y)
{
    bool battlefield = false;

    int guard = 1024;
    for (const ZoomEventArea* area = *g_game.eventAreas; area && guard > 0; area = area->next, --guard)
    {
        if ((area->flags & kAreaDisabled) || GetUIFilter().shouldIgnoreByTag(area->tag))
            continue;

        if (x < area->x || y < area->y || x >= area->x + area->width || y >= area->y + area->height)
            continue;

        if (area->tag != kBattlefieldTag)
            return false;

        battlefield = true;
    }

    return battlefield;
}

static bool mapsMouse(const int x, const int y)
{
    return g_input.mapDepth == 0 && LiveZoom::IsActive() && (g_input.dragButtons != 0 || overBattlefield(x, y));
}

// `call` reads the mouse from (x, y): there it gets the place in the view the picture shows.
// Put back after, unless the call moved it.
template<typename Call>
static void withViewMouse(S32* const x, S32* const y, const Call& call)
{
    const S32 screenX = *x;
    const S32 screenY = *y;
    int viewX = screenX;
    int viewY = screenY;

    const bool map = mapsMouse(screenX, screenY) && LiveZoom::ToView(viewX, viewY);
    if (map)
    {
        *x = viewX;
        *y = viewY;
    }

    ++g_input.mapDepth;
    call();
    --g_input.mapDepth;

    if (map && *x == viewX && *y == viewY)
    {
        *x = screenX;
        *y = screenY;
    }
}

// Each frame starts here, after the window's messages: the notches since the last one
// make one zoom change and one redraw.
static void __cdecl hoverAtZoom(const int active)
{
    applyPendingZoom();
    refreshNearMouse();
    withViewMouse(g_game.cursorX, g_game.cursorY, [active] { g_game.hover(active); });
}

static void __cdecl entitiesAtZoom()
{
    withViewMouse(g_game.mouseX, g_game.mouseY, [] { g_game.entities(); });
}

static void __cdecl cursorTypeAtZoom(int x, int y, int* const result)
{
    if (mapsMouse(x, y))
        LiveZoom::ToView(x, y);

    g_game.cursorType(x, y, result);
}

void LiveZoom::OnMouseButton(const unsigned message, const int x, const int y)
{
    switch (message)
    {
    case WM_LBUTTONDOWN:
        if (IsActive() && overBattlefield(x, y))
            g_input.dragButtons |= 1;
        break;

    case WM_RBUTTONDOWN:
        if (IsActive() && overBattlefield(x, y))
            g_input.dragButtons |= 2;
        break;

    case WM_LBUTTONUP:
        g_input.dragButtons &= ~1;
        break;

    case WM_RBUTTONUP:
        g_input.dragButtons &= ~2;
        break;

    default:
        break;
    }
}

// The view is smaller than the screen it fills.
static BOOL WINAPI dragClipRect(RECT* const rect, const int left, const int top, int right, int bottom)
{
    if (LiveZoom::IsActive() && left == 0 && top == 0 && right == g_view.gameWidth && bottom == g_view.gameHeight)
    {
        right = Screen::width_;
        bottom = Screen::height_;
    }

    return SetRect(rect, left, top, right, bottom);
}

// The surface fields the pick reads, with the buffers' size for the screen's.
static void syncPickView()
{
    g_redirects.pickView.surface = g_moduleState->surface;
    g_redirects.pickView.surface.width = Ring::width_;
    g_redirects.pickView.surface.height = Ring::height_;
}

// The game scrolls the buffers through the cad's table: the ring moves.
static void scrollBuffers(const S32 dx, const S32 dy)
{
    g_redirects.scrollBuffers(dx, dy);
    syncPickView();
}

// The buffers start over at a new size: the caller has the game redraw all of them.
static void resizeRing(const S32 width, const S32 height)
{
    if (Ring::width_ == width && Ring::height_ == height)
        return;

    Ring::UpdateSize(width, height);
    g_moduleState->surface.offset = 0;
    g_moduleState->surface.y = height;
    g_moduleState->surface.stride = Ring::widthInBytes_;
    syncPickView();
}

static void resizeBuffers(const S32 width, const S32 height)
{
    resizeRing(width, height);

    g_redirects.redrawWidth = width;
    g_redirects.redrawHeight = height;
    g_game.mapGrid[0] = (width + 7) >> 4;
    g_game.mapGrid[1] = (height + 7) >> 3;
}

// Game code bytes as the game has them, and as patched to ours: an earlier install may have done it.
struct CodePatch
{
    U8* at;
    size_t size;
    std::array<U8, 6> game;
    std::array<U8, 6> ours;
};

template<typename T>
static const void* codeAddress(T* const p)
{
    return reinterpret_cast<const void*>(p);
}

static void putAddress(U8* const at, const void* const p)
{
    const auto value = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p));
    std::memcpy(at, &value, sizeof(value));
}

// call rel32 at `site`.
static std::array<U8, 6> callBytes(const U8* const site, const void* const callee)
{
    std::array<U8, 6> bytes{ 0xE8 };
    const auto offset = static_cast<int32_t>(reinterpret_cast<intptr_t>(callee) - reinterpret_cast<intptr_t>(site) - 5);
    std::memcpy(&bytes[1], &offset, sizeof(offset));
    return bytes;
}

static CodePatch callPatch(U8* const site, const void* const callee, const void* const detour)
{
    return { site, 5, callBytes(site, callee), callBytes(site, detour) };
}

// An instruction's address operand.
static CodePatch operandPatch(U8* const at, const void* const variable, const void* const ours)
{
    CodePatch patch{ at, 4 };
    putAddress(patch.game.data(), variable);
    putAddress(patch.ours.data(), ours);
    return patch;
}

// call dword ptr [import], six bytes, becomes a call to ours and a nop.
static CodePatch importCallPatch(U8* const site, const void* const import, const void* const detour)
{
    CodePatch patch{ site, 6, { 0xFF, 0x15 }, callBytes(site, detour) };
    putAddress(&patch.game[2], import);
    patch.ours[5] = 0x90;
    return patch;
}

static bool matches(const CodePatch& p)
{
    return std::memcmp(p.at, p.game.data(), p.size) == 0 || std::memcmp(p.at, p.ours.data(), p.size) == 0;
}

static void applyPatch(const CodePatch& p)
{
    DWORD oldProtect{};
    if (!VirtualProtect(p.at, p.size, PAGE_EXECUTE_READWRITE, &oldProtect))
        return;

    std::memcpy(p.at, p.ours.data(), p.size);
    VirtualProtect(p.at, p.size, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), p.at, p.size);
}

static Game resolveGame(GameGlobals& globals, const ZoomLayout& a)
{
    return
    {
        .viewWidth = globals.getPtr<S32>(a.viewWidth),
        .viewHeight = globals.getPtr<S32>(a.viewHeight),
        .targetX = globals.getPtr<S32>(a.targetX),
        .targetY = globals.getPtr<S32>(a.targetY),
        .scrollX = globals.getPtr<S32>(a.scrollX),
        .scrollY = globals.getPtr<S32>(a.scrollY),
        .setScrollTarget = globals.getFn<void(__cdecl)(S32, S32)>(a.setScrollTarget),
        .notifyScroll = globals.getFn<void(__cdecl)(S32, S32)>(a.notifyScroll),
        .applyScroll = globals.getFn<void(__cdecl)()>(a.applyScroll),
        .mapBounds = globals.getPtr<const S32>(a.mapBounds),
        .mapGrid = globals.getPtr<S32>(a.mapGrid),
        .uiRedrawAll = globals.getPtr<S32>(a.uiRedrawAll),
        .uiChanged = globals.getPtr<S32>(a.uiChanged),
        .uiElements = globals.getPtr<ZoomUiElement*>(a.uiElements),
        .decor = globals.getPtr<ZoomDecor*>(a.decor),
        .cursorSaved = globals.getPtr<const U8>(a.cursorSaved),
        .cursorRect = globals.getPtr<S32>(a.cursorRect),
        .cursorRedraw = globals.getPtr<S32>(a.cursorRedraw),
        .mouseX = globals.getPtr<S32>(a.mouseX),
        .mouseY = globals.getPtr<S32>(a.mouseY),
        .cursorX = globals.getPtr<S32>(a.cursorX),
        .cursorY = globals.getPtr<S32>(a.cursorY),
        .eventAreas = globals.getPtr<ZoomEventArea*>(a.eventAreas),
        .hover = globals.getFn<void(__cdecl)(int)>(a.hover),
        .entities = globals.getFn<void(__cdecl)()>(a.entities),
        .cursorType = globals.getFn<void(__cdecl)(int, int, int*)>(a.cursorType),
    };
}

// All or nothing: half of them would leave clicks or the units near the mouse off.
static std::vector<CodePatch> codePatches(GameGlobals& globals, const ZoomLayout& a, const Game& game)
{
    std::vector<CodePatch> patches;

    for (const uintptr_t call : a.hoverCalls)
        patches.push_back(callPatch(globals.getPtr<U8>(call), codeAddress(game.hover), codeAddress(&hoverAtZoom)));

    patches.push_back(callPatch(globals.getPtr<U8>(a.entitiesCall), codeAddress(game.entities), codeAddress(&entitiesAtZoom)));
    patches.push_back(callPatch(globals.getPtr<U8>(a.cursorTypeCall), codeAddress(game.cursorType), codeAddress(&cursorTypeAtZoom)));
    patches.push_back(importCallPatch(globals.getPtr<U8>(a.dragClipCall), globals.getPtr<void*>(a.setRectImport),
                                      codeAddress(&dragClipRect)));

    for (const ZoomMouseRead& read : a.nearMouse)
    {
        patches.push_back(operandPatch(globals.getPtr<U8>(read.x), game.mouseX, &g_redirects.nearMouseX));
        patches.push_back(operandPatch(globals.getPtr<U8>(read.y), game.mouseY, &g_redirects.nearMouseY));
    }

    patches.push_back(operandPatch(globals.getPtr<U8>(a.pickCadPointer), globals.getPtr<void*>(a.cadPointer),
                                   &g_redirects.pickViewPointer));
    patches.push_back(operandPatch(globals.getPtr<U8>(a.redrawWidthOperand), globals.getPtr<S32>(a.surfaceWidth),
                                   &g_redirects.redrawWidth));
    patches.push_back(operandPatch(globals.getPtr<U8>(a.redrawHeightOperand), globals.getPtr<S32>(a.surfaceHeight),
                                   &g_redirects.redrawHeight));
    return patches;
}

// '.' for fractions whatever the locale; `fallback` when absent or not a number.
template<typename T>
static T readNumber(const char* const key, const T fallback)
{
    const std::string value = GameIni::Read("Game", key);
    T result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    return error == std::errc{} ? result : fallback;
}

static Settings readSettings()
{
    Settings s;

    const double zoomIn = readNumber("ZoomIn", kDefaultZoomIn);
    s.zoomIn = zoomIn >= 1.0 ? std::min(zoomIn, kMaxZoomIn) : 1.0;
    const double zoomOut = readNumber("ZoomOut", kDefaultZoomOut);
    s.zoomOut = zoomOut >= 1.0 ? std::min(zoomOut, kMaxZoomOut) : 1.0;
    s.steps = std::clamp(readNumber("ZoomSteps", kDefaultZoomSteps), 1, kMaxZoomSteps);

    std::string filter = GameIni::Read("Game", "ZoomFilter");
    std::transform(filter.begin(), filter.end(), filter.begin(),
                   [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
    s.sharp = filter != "smooth";

    // The last notch reaches ZoomIn or ZoomOut exactly.
    s.maxLevel = static_cast<int>(std::ceil(std::log2(s.zoomIn) * s.steps - 1e-6));
    s.minLevel = -static_cast<int>(std::ceil(std::log2(s.zoomOut) * s.steps - 1e-6));
    return s;
}

bool LiveZoom::Install(GameGlobals& globals, const GameVersion version)
{
    Uninstall();

    const ZoomLayout* const layout = layoutFor(version);
    if (layout == nullptr)
    {
        Log::Write("zoom: off, not available for this game version");
        return false;
    }

    const Settings settings = readSettings();
    if (settings.minLevel == 0 && settings.maxLevel == 0)
    {
        Log::Write("zoom: off in the ini");
        return false;
    }

    const Game game = resolveGame(globals, *layout);
    const std::vector<CodePatch> patches = codePatches(globals, *layout, game);
    if (!std::all_of(patches.begin(), patches.end(), matches))
    {
        Log::Write("zoom: off, the game code does not match");
        return false;
    }

    g_settings = settings;
    g_game = game;
    g_installed = true;

    // What the patched code reads, before it runs.
    refreshNearMouse();
    g_redirects.redrawWidth = Screen::width_;
    g_redirects.redrawHeight = Screen::height_;
    syncPickView();
    if (g_moduleState->actions.copyMainBackSurfaces != &scrollBuffers)
    {
        g_redirects.scrollBuffers = g_moduleState->actions.copyMainBackSurfaces;
        g_moduleState->actions.copyMainBackSurfaces = &scrollBuffers;
    }

    for (const CodePatch& p : patches)
        applyPatch(p);

    return true;
}

// The game code stays patched: g_game and g_redirects are kept for it. The scalers' tables
// go by what they were made for.
void LiveZoom::Uninstall()
{
    g_installed = false;
    g_view = {};
    g_world = {};
    g_frame = {};
    g_input = {};
    resizeRing(Screen::width_, Screen::height_);
}

// A new match resets the view to the screen size: the zoom is over.
bool LiveZoom::IsActive()
{
    if (!g_installed || g_view.level == 0)
        return false;

    if (*g_game.viewWidth != g_view.gameWidth || *g_game.viewHeight != g_view.gameHeight)
    {
        g_view.level = 0;
        resizeBuffers(Screen::width_, Screen::height_);
        return false;
    }

    return true;
}

// Rounded to the 16x8 map cells, the height first, the width to keep the screen's shape.
static void viewSize(const int level, S32& width, S32& height)
{
    width = Screen::width_;
    height = Screen::height_;
    if (level == 0)
        return;

    if (level < 0)
    {
        const double zoom = std::min(std::exp2(static_cast<double>(-level) / g_settings.steps), g_settings.zoomOut);
        height = std::max<S32>(std::lround(Screen::height_ * zoom / 8) * 8, (Screen::height_ + 7) & ~7);
        width = std::max<S32>(std::lround(static_cast<double>(height) * Screen::width_ / Screen::height_ / 16) * 16,
                              (Screen::width_ + 15) & ~15);
        return;
    }

    const double zoom = std::min(std::exp2(static_cast<double>(level) / g_settings.steps), g_settings.zoomIn);
    height = std::min<S32>(std::lround(Screen::height_ / zoom / 8) * 8, Screen::height_ & ~7);
    width = std::min<S32>(std::lround(static_cast<double>(height) * Screen::width_ / Screen::height_ / 16) * 16,
                          Screen::width_ & ~15);
}

static S32 keepAnchor(const S32 origin, const S32 anchor, const S32 screen, const S32 oldSize, const S32 newSize)
{
    return origin + static_cast<S32>(std::lround((anchor + 0.5) * (oldSize - newSize) / screen));
}

// The map point at (anchorX, anchorY) on the screen stays there.
static void setLevel(const int level, const S32 anchorX, const S32 anchorY)
{
    const bool zoomed = LiveZoom::IsActive();
    const S32 oldWidth = zoomed ? g_view.width : Screen::width_;
    const S32 oldHeight = zoomed ? g_view.height : Screen::height_;
    const S32 originX = zoomed ? g_view.shownX : *g_game.scrollX;
    const S32 originY = zoomed ? g_view.shownY : *g_game.scrollY;

    S32 width;
    S32 height;
    viewSize(level, width, height);

    S32 x = keepAnchor(originX, anchorX, Screen::width_, oldWidth, width);
    S32 y = keepAnchor(originY, anchorY, Screen::height_, oldHeight, height);
    S32 gameWidth = width;
    S32 gameHeight = height;

    if (level != 0)
    {
        gameWidth += kCellWidth;
        gameHeight += kCellHeight;

        g_world.stride = std::max(Screen::width_, gameWidth) + 32;
        g_world.rows = std::max(Screen::height_, gameHeight) + 16;
        const size_t size = static_cast<size_t>(g_world.stride) * g_world.rows;
        if (g_world.pixels.size() != size)
            g_world.pixels.assign(size, Pixel{ 0 });
    }
    else
    {
        x = (x + kCellWidth / 2) & ~(kCellWidth - 1);
        y = (y + kCellHeight / 2) & ~(kCellHeight - 1);
    }

    g_view.level = level;
    g_view.width = width;
    g_view.height = height;
    g_view.gameWidth = gameWidth;
    g_view.gameHeight = gameHeight;
    *g_game.viewWidth = gameWidth;
    *g_game.viewHeight = gameHeight;

    // Before the far jump below: it redraws the buffers at their new size.
    if (level < 0)
        resizeBuffers(gameWidth, gameHeight);
    else
        resizeBuffers(Screen::width_, Screen::height_);

    // setScrollTarget does nothing for an unchanged target.
    *g_game.targetX = x - 1;
    g_game.setScrollTarget(x, y);

    // A jump wider than the view makes applyScroll redraw all of it. The interface
    // elements get the real move in two parts: this one and the jump's.
    const S32 farX = (*g_game.targetX & ~(kCellWidth - 1)) + gameWidth + kCellWidth;
    g_view.rectWidth = oldWidth;
    g_view.rectHeight = oldHeight;
    g_game.notifyScroll(farX - *g_game.scrollX, 0);
    g_view.rectWidth = width;
    g_view.rectHeight = height;
    *g_game.scrollX = farX;
    g_game.applyScroll();

    g_view.offsetX = level != 0 ? *g_game.targetX - *g_game.scrollX : 0;
    g_view.offsetY = level != 0 ? *g_game.targetY - *g_game.scrollY : 0;
    g_view.shownX = *g_game.scrollX + g_view.offsetX;
    g_view.shownY = *g_game.scrollY + g_view.offsetY;

    // Zoomed, no map cell is closed under the interface: the world layer needs them all.
    *g_game.uiRedrawAll = 1;
    *g_game.uiChanged = 1;
    g_frame.recompose = true;

    if (level == 0)
        g_input.dragButtons = 0;
}

// The buffers and redraw grids hold up to kMaxWidth x kMaxHeight, and the view must fit the map.
static bool zoomOutFits(const int level)
{
    S32 width;
    S32 height;
    viewSize(level, width, height);
    width += kCellWidth;
    height += kCellHeight;

    const S32* const bounds = g_game.mapBounds;
    return width <= static_cast<S32>(Graphics::kMaxWidth) && height <= static_cast<S32>(Graphics::kMaxHeight)
        && width <= bounds[2] - bounds[0] && height <= bounds[3] - bounds[1];
}

static void applyPendingZoom()
{
    if (g_input.pendingNotches == 0)
        return;

    const int notches = g_input.pendingNotches;
    g_input.pendingNotches = 0;

    LiveZoom::IsActive();
    int level = std::clamp(g_view.level + notches, g_settings.minLevel, g_settings.maxLevel);
    while (level < 0 && !zoomOutFits(level))
        ++level;

    if (level == g_view.level)
        return;

    // Over the interface, the middle of the screen.
    S32 anchorX = Screen::width_ / 2;
    S32 anchorY = Screen::height_ / 2;
    if (overBattlefield(*g_game.mouseX, *g_game.mouseY))
    {
        anchorX = *g_game.mouseX;
        anchorY = *g_game.mouseY;
    }

    setLevel(level, anchorX, anchorY);
}

// Away from the user zooms in. Finer wheels add up to whole notches.
bool LiveZoom::OnWheel(const int delta)
{
    if (!g_installed || delta == 0)
        return false;

    if (g_input.wheelDelta != 0 && (g_input.wheelDelta > 0) != (delta > 0))
        g_input.wheelDelta = 0;

    g_input.wheelDelta += delta;
    const int notches = g_input.wheelDelta / kWheelNotch;
    g_input.wheelDelta -= notches * kWheelNotch;
    const int levels = g_settings.maxLevel - g_settings.minLevel;
    g_input.pendingNotches = std::clamp(g_input.pendingNotches + notches, -levels, levels);
    return true;
}

bool LiveZoom::BeginWorld()
{
    if (!IsActive() || g_world.pixels.empty() || g_moduleState->surface.renderer == NULL)
        return false;

    g_world.screenRenderer = g_moduleState->surface.renderer;
    g_world.screenPitch = g_moduleState->pitch;
    g_moduleState->surface.renderer = g_world.pixels.data();
    g_moduleState->pitch = static_cast<U32>(g_world.stride * sizeof(Pixel));
    RendererTarget::width_ = g_world.stride;
    RendererTarget::height_ = g_world.rows;
    g_world.redirected = true;
    g_frame.copies.clear();
    return true;
}

void LiveZoom::NoteCopy(const int left, const int top, const int right, const int bottom)
{
    if (g_world.redirected && g_view.level < 0)
        g_frame.copies.push_back({ left, top, right + 1, bottom + 1 });
}

static void collectInterface(std::vector<ZoomRect>& rects)
{
    rects.clear();

    int guard = 512;
    for (const ZoomUiElement* e = *g_game.uiElements; e && guard > 0; e = e->link8, --guard)
    {
        if ((e->area && e->area->tag == kBattlefieldTag) || GetUIFilter().shouldIgnore(e->type))
            continue;

        const ZoomRect r
        {
            std::max(e->left, 0),
            std::max(e->top, 0),
            std::min(e->right + 1, Screen::width_),
            std::min(e->bottom + 1, Screen::height_),
        };

        if (r.left < r.right && r.top < r.bottom)
            rects.push_back(r);
    }
}

// The screen gets new pixels under the cursor's old place: put back what it saved there,
// and have it save the new picture and draw itself again, without putting that back once more.
static void restoreCursorBackground(U8* screen, const S32 pitch)
{
    S32* const rect = g_game.cursorRect;
    const S32 x = rect[0];
    const S32 y = rect[1];
    const S32 width = std::min(rect[2], std::min<S32>(64, Screen::width_ - x));
    const S32 height = rect[3];

    if (x >= 0 && width > 0)
    {
        for (S32 row = 0; row < height; ++row)
        {
            if (y + row < 0 || y + row >= Screen::height_)
                continue;

            std::memcpy(screen + (y + row) * pitch + x * sizeof(Pixel),
                        g_game.cursorSaved + row * kCursorSavedStride, width * sizeof(Pixel));
        }
    }

    rect[3] = 0;
    *g_game.cursorRedraw = 1;
}

// The game's main buffer is a ring of rows from surface.offset, wrapping at surface.y.
static Pixel* mainPixel(const S32 x, const S32 y)
{
    Addr address = reinterpret_cast<Addr>(g_moduleState->surface.main)
                 + static_cast<Addr>(g_moduleState->surface.offset)
                 + (static_cast<Addr>(y) * Ring::width_ + x) * sizeof(Pixel);

    if (y >= g_moduleState->surface.y)
        address -= Ring::sizeInBytes_;

    return reinterpret_cast<Pixel*>(address);
}

static bool decorRect(const ZoomDecor* const d, ZoomRect& r)
{
    if (GetUIFilter().shouldIgnoreDecor(d->type))
        return false;

    r = {
        std::max(d->left, 0),
        std::max(d->top, 0),
        std::min(d->right + 1, Screen::width_),
        std::min(d->bottom + 1, Screen::height_),
    };

    return r.left < r.right && r.top < r.bottom;
}

static void collectDecor(std::vector<ZoomRect>& rects)
{
    rects.clear();

    int guard = 256;
    for (const ZoomDecor* d = *g_game.decor; d && guard > 0; d = d->link4, --guard)
    {
        ZoomRect r;
        if (decorRect(d, r))
            rects.push_back(r);
    }
}

// Decor draws into the map picture at screen positions, which zoomed would be scaled with it.
// Each one is drawn instead over the screen's own pixels, lent to the main buffer for the
// call, and goes to the screen around the interface.
static void drawDecor(U8* const screen, const S32 pitch, const std::vector<ZoomRect>& keep)
{
    Rect& clip = g_moduleState->windowRect;
    const Rect gameClip = clip;
    std::vector<Pixel>& under = g_frame.decorUnder;

    std::vector<std::pair<S32, S32>> covered;

    int guard = 256;
    for (ZoomDecor* d = *g_game.decor; d && guard > 0; d = d->link4, --guard)
    {
        ZoomRect r;
        if (!decorRect(d, r))
            continue;

        const S32 width = r.right - r.left;
        const size_t rowBytes = width * sizeof(Pixel);
        under.resize(static_cast<size_t>(width) * (r.bottom - r.top));

        for (S32 y = r.top; y < r.bottom; ++y)
        {
            Pixel* const row = mainPixel(r.left, y);
            std::memcpy(&under[static_cast<size_t>(y - r.top) * width], row, rowBytes);
            std::memcpy(row, screen + y * pitch + r.left * sizeof(Pixel), rowBytes);
        }

        clip.x = r.left;
        clip.y = r.top;
        clip.width = r.right - 1;
        clip.height = r.bottom - 1;

        reinterpret_cast<void(__thiscall*)(ZoomDecor*)>(d->vtable[kDecorDraw])(d);

        for (S32 y = r.top; y < r.bottom; ++y)
        {
            Pixel* const row = mainPixel(r.left, y);
            Pixel* const dst = reinterpret_cast<Pixel*>(screen + y * pitch);

            ForOpenSpans(y, r.left, r.right, keep, covered, [&](const S32 from, const S32 to)
            {
                std::memcpy(dst + from, row + (from - r.left), (to - from) * sizeof(Pixel));
            });

            std::memcpy(row, &under[static_cast<size_t>(y - r.top) * width], rowBytes);
        }
    }

    clip = gameClip;
}

static ZoomPicture worldPicture()
{
    return
    {
        g_world.pixels.data(),
        g_world.stride,
        { g_view.offsetX, g_view.width, Screen::width_, g_view.gameWidth },
        { g_view.offsetY, g_view.height, Screen::height_, g_view.gameHeight },
    };
}

// Zoomed out, a frame redraws only the screen cells its copies touch, and the decor's now and
// where it was: the decor is drawn over the shrunk picture.
static bool markShrink(const ZoomPicture& picture, const bool all)
{
    g_shrink.prepare(picture);
    collectDecor(g_frame.decor);
    if (all)
    {
        g_shrink.markAll();
        return true;
    }

    for (const ZoomRect& r : g_frame.copies)
        g_shrink.markPicture(r);

    for (const ZoomRect& r : g_frame.decorShown)
        g_shrink.markScreen(r);

    for (const ZoomRect& r : g_frame.decor)
        g_shrink.markScreen(r);

    return g_shrink.anyMarked();
}

void LiveZoom::EndWorld(const bool copied)
{
    if (!g_world.redirected)
        return;

    g_moduleState->surface.renderer = g_world.screenRenderer;
    g_moduleState->pitch = g_world.screenPitch;
    RendererTarget::width_ = Screen::width_;
    RendererTarget::height_ = Screen::height_;
    g_world.redirected = false;

    collectInterface(g_frame.ui);

    // Scrolling within a cell moves the picture without a copy.
    const S32 offsetX = std::clamp(*g_game.targetX - *g_game.scrollX, 0, kCellWidth - 1);
    const S32 offsetY = std::clamp(*g_game.targetY - *g_game.scrollY, 0, kCellHeight - 1);
    const bool shifted = offsetX != g_view.offsetX || offsetY != g_view.offsetY;
    g_view.offsetX = offsetX;
    g_view.offsetY = offsetY;
    g_view.shownX = *g_game.scrollX + offsetX;
    g_view.shownY = *g_game.scrollY + offsetY;
    refreshNearMouse();

    const bool all = shifted || g_frame.recompose || g_frame.ui != g_frame.lastUi;
    if (!copied && !all)
        return;

    U8* const screen = static_cast<U8*>(g_moduleState->surface.renderer);
    const S32 pitch = static_cast<S32>(g_moduleState->pitch);
    const ZoomPicture picture = worldPicture();
    const bool shrink = g_view.level < 0;

    if (shrink && !markShrink(picture, all))
        return;

    restoreCursorBackground(screen, pitch);
    if (shrink)
        g_shrink.draw(picture, screen, pitch, g_frame.ui);
    else
        g_stretch.draw(picture, g_settings.sharp, screen, pitch, g_frame.ui);
    drawDecor(screen, pitch, g_frame.ui);

    if (shrink)
        g_frame.decorShown.swap(g_frame.decor);

    g_frame.ui.swap(g_frame.lastUi);
    g_frame.recompose = false;
}
