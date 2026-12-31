#pragma once

#include "GameDllHooks.h"

#include <cstdint>
#include <span>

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
constexpr ZoomLayout withHookAddresses(ZoomLayout layout)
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

inline constexpr uintptr_t kHoverCallsRwV24[]{ 0x000C442C, 0x000C449E, 0x000C44C7 };

inline constexpr ZoomMouseRead kNearMouseRwV24[]
{
    { 0x0000567D, 0x00005684 }, { 0x00005DC9, 0x00005DC4 }, { 0x000065D4, 0x000065CC },
    { 0x00007097, 0x00007092 }, { 0x00008FB7, 0x00008FB2 }, { 0x0000C370, 0x0000C368 },
    { 0x0000D038, 0x0000D030 }, { 0x0000DF09, 0x0000DF04 }, { 0x0000F499, 0x0000F494 },
    { 0x0000FF75, 0x0000FF70 }, { 0x0001087D, 0x00010878 }, { 0x000114E7, 0x000114E2 },
    { 0x00013656, 0x00013651 }, { 0x00014839, 0x00014834 },
};

inline constexpr ZoomLayout kZoomRwV24 = withHookAddresses<GameVersion::SS_RW_V2_4>(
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
inline constexpr uintptr_t kHoverCallsRwV23[]{ 0x000C441C, 0x000C448E, 0x000C44B7 };

inline constexpr ZoomLayout kZoomRwV23 = []
{
    ZoomLayout layout = withHookAddresses<GameVersion::SS_RW_V2_3>(kZoomRwV24);
    layout.hoverCalls = kHoverCallsRwV23;
    layout.entitiesCall = 0x000C4478;
    return layout;
}();

inline constexpr uintptr_t kHoverCallsBlackGold[]{ 0x000C434C, 0x000C43BE, 0x000C43E7 };

inline constexpr ZoomMouseRead kNearMouseBlackGold[]
{
    { 0x0000567D, 0x00005684 }, { 0x00005DC9, 0x00005DC4 }, { 0x000066D4, 0x000066CC },
    { 0x00007197, 0x00007192 }, { 0x000090B7, 0x000090B2 }, { 0x0000C470, 0x0000C468 },
    { 0x0000D138, 0x0000D130 }, { 0x0000E009, 0x0000E004 }, { 0x0000F599, 0x0000F594 },
    { 0x0000FE95, 0x0000FE90 }, { 0x0001079D, 0x00010798 }, { 0x00011407, 0x00011402 },
    { 0x00013576, 0x00013571 }, { 0x00014759, 0x00014754 },
};

inline constexpr ZoomLayout kZoomBlackGold = withHookAddresses<GameVersion::SS_BLACK_GOLD>(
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
inline constexpr uintptr_t kHoverCallsSs2[]{ 0x000C963C, 0x000C9698, 0x000C96C1 };

inline constexpr ZoomMouseRead kNearMouseSs2[]
{
    { 0x0000581D, 0x00005824 }, { 0x00005F19, 0x00005F14 }, { 0x0000632A, 0x00006322 },
    { 0x000067A5, 0x0000679D }, { 0x00007247, 0x00007242 }, { 0x00009107, 0x00009102 },
    { 0x0000C4F0, 0x0000C4E8 }, { 0x0000D178, 0x0000D170 }, { 0x0000E029, 0x0000E024 },
    { 0x0000F549, 0x0000F544 }, { 0x00010020, 0x0001001B }, { 0x00010A7F, 0x00010A7A },
    { 0x000116A7, 0x000116A2 }, { 0x00013806, 0x00013801 }, { 0x00014A09, 0x00014A04 },
};

inline constexpr ZoomLayout kZoomSs2 = withHookAddresses<GameVersion::SS_2>(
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
inline constexpr uintptr_t kHoverCallsGoldEn[]{ 0x0008DA8D, 0x0008DADF, 0x0008DB08 };

inline constexpr ZoomMouseRead kNearMouseGoldEn[]
{
    { 0x00002BAD, 0x00002BB4 }, { 0x0000327E, 0x00003275 }, { 0x000036A0, 0x0000369A },
    { 0x00003B13, 0x00003B0D }, { 0x000043B5, 0x000043B0 }, { 0x000060BB, 0x000060B6 },
    { 0x00007CCD, 0x00007CC7 }, { 0x000088C0, 0x000088BA }, { 0x000094BB, 0x000094B6 },
    { 0x0000A82F, 0x0000A82A }, { 0x0000B27A, 0x0000B275 }, { 0x0000BCCC, 0x0000BCC6 },
    { 0x0000DA77, 0x0000DA72 }, { 0x0000EA5F, 0x0000EA5A },
};

inline constexpr ZoomLayout kZoomGoldEn = withHookAddresses<GameVersion::SS_GOLD_EN>(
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

// Gold DE and RU are one build but for cad state offsets, none of them read here.
inline constexpr uintptr_t kHoverCallsGoldDe[]{ 0x0009091D, 0x0009096F, 0x00090998 };

inline constexpr ZoomMouseRead kNearMouseGoldDe[]
{
    { 0x00002C9D, 0x00002CA4 }, { 0x0000337E, 0x00003375 }, { 0x000037A4, 0x0000379E },
    { 0x00003C15, 0x00003C0F }, { 0x000044F7, 0x000044F2 }, { 0x000061F9, 0x000061F4 },
    { 0x00007F1F, 0x00007F19 }, { 0x00008B3E, 0x00008B38 }, { 0x0000976D, 0x00009768 },
    { 0x0000AB0F, 0x0000AB0A }, { 0x0000B3CC, 0x0000B3C7 }, { 0x0000BE5E, 0x0000BE58 },
    { 0x0000DC06, 0x0000DC01 }, { 0x0000EC0F, 0x0000EC0A },
};

inline constexpr ZoomLayout kZoomGoldDe = withHookAddresses<GameVersion::SS_GOLD_DE>(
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
inline constexpr uintptr_t kHoverCallsGoldFr[]{ 0x00090D37, 0x00090D89, 0x00090DB2 };

inline constexpr ZoomLayout kZoomGoldFr = withHookAddresses<GameVersion::SS_GOLD_FR>(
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
inline constexpr uintptr_t kHoverCallsSsV12[]{ 0x0009069D, 0x000906EF, 0x00090718 };

inline constexpr ZoomMouseRead kNearMouseSsV12[]
{
    { 0x00002C8D, 0x00002C94 }, { 0x00003364, 0x0000335B }, { 0x00003792, 0x0000378A },
    { 0x00003C03, 0x00003BFB }, { 0x000044E3, 0x000044DE }, { 0x000061C3, 0x000061BE },
    { 0x00007EDD, 0x00007ED5 }, { 0x00008B14, 0x00008B0C }, { 0x00009738, 0x00009733 },
    { 0x0000AAB5, 0x0000AAB0 }, { 0x0000B334, 0x0000B32F }, { 0x0000BDAC, 0x0000BDA4 },
    { 0x0000DB32, 0x0000DB2D }, { 0x0000EB15, 0x0000EB10 },
};

inline constexpr ZoomLayout kZoomSsV12 = withHookAddresses<GameVersion::SS_V1_2>(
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
inline constexpr uintptr_t kHoverCallsSsV10[]{ 0x00080012, 0x0008002C };

inline constexpr ZoomMouseRead kNearMouseSsV10[]
{
    { 0x0000293D, 0x00002944 }, { 0x00002FC7, 0x00002FBE }, { 0x000033F8, 0x000033F0 },
    { 0x000038C3, 0x000038BB }, { 0x00004356, 0x00004351 }, { 0x00005754, 0x0000574E },
    { 0x00005FB5, 0x00005FB0 }, { 0x00007CA0, 0x00007C98 }, { 0x000088C7, 0x000088BF },
    { 0x000094F8, 0x000094F3 }, { 0x0000A848, 0x0000A843 }, { 0x0000B2B4, 0x0000B2AF },
    { 0x0000BD4F, 0x0000BD47 }, { 0x0000DAE5, 0x0000DAE0 }, { 0x0000EAE8, 0x0000EAE3 },
};

inline constexpr ZoomLayout kZoomSsV10 = withHookAddresses<GameVersion::SS_V1_0>(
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
