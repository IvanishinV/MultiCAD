#include "pch.h"
#include "LiveZoom.h"

#include "cad.h"
#include "CodeEdit.h"
#include "GameIni.h"
#include "ScreenConfig.h"
#include "UIFilter.h"
#include "ZoomLayouts.h"
#include "ZoomScaler.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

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
using SetRectFn = BOOL WINAPI(RECT*, int, int, int, int);

static BOOL WINAPI dragClipRect(RECT* const rect, const int left, const int top, int right, int bottom)
{
    if (LiveZoom::IsActive() && left == 0 && top == 0 && right == g_view.gameWidth && bottom == g_view.gameHeight)
    {
        right = Screen::width_;
        bottom = Screen::height_;
    }

    return SetRect(rect, left, top, right, bottom);
}

// What the game calls SetRect through.
static SetRectFn* g_dragClipRect{ &dragClipRect };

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

static Game resolveGame(CodeEdit& code, const ZoomLayout& a)
{
    return
    {
        .viewWidth = code.at<S32>(a.viewWidth),
        .viewHeight = code.at<S32>(a.viewHeight),
        .targetX = code.at<S32>(a.targetX),
        .targetY = code.at<S32>(a.targetY),
        .scrollX = code.at<S32>(a.scrollX),
        .scrollY = code.at<S32>(a.scrollY),
        .setScrollTarget = code.at<void(__cdecl)(S32, S32)>(a.setScrollTarget),
        .notifyScroll = code.at<void(__cdecl)(S32, S32)>(a.notifyScroll),
        .applyScroll = code.at<void(__cdecl)()>(a.applyScroll),
        .mapBounds = code.at<const S32>(a.mapBounds),
        .mapGrid = code.at<S32>(a.mapGrid),
        .uiRedrawAll = code.at<S32>(a.uiRedrawAll),
        .uiChanged = code.at<S32>(a.uiChanged),
        .uiElements = code.at<ZoomUiElement*>(a.uiElements),
        .decor = code.at<ZoomDecor*>(a.decor),
        .cursorSaved = code.at<const U8>(a.cursorSaved),
        .cursorRect = code.at<S32>(a.cursorRect),
        .cursorRedraw = code.at<S32>(a.cursorRedraw),
        .mouseX = code.at<S32>(a.mouseX),
        .mouseY = code.at<S32>(a.mouseY),
        .cursorX = code.at<S32>(a.cursorX),
        .cursorY = code.at<S32>(a.cursorY),
        .eventAreas = code.at<ZoomEventArea*>(a.eventAreas),
        .hover = code.at<void(__cdecl)(int)>(a.hover),
        .entities = code.at<void(__cdecl)()>(a.entities),
        .cursorType = code.at<void(__cdecl)(int, int, int*)>(a.cursorType),
    };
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

static const char* install(CodeEdit& code, const ZoomLayout& a)
{
    LiveZoom::Uninstall();

    const Settings settings = readSettings();
    if (settings.minLevel == 0 && settings.maxLevel == 0)
        return "off in the ini";

    for (const uintptr_t call : a.hoverCalls)
        code.branch(call, a.hover, &hoverAtZoom);

    code.branch(a.entitiesCall, a.entities, &entitiesAtZoom);
    code.branch(a.cursorTypeCall, a.cursorType, &cursorTypeAtZoom);
    code.operand(a.dragClipCall + 2, a.setRectImport, &g_dragClipRect);

    for (const ZoomMouseRead& read : a.nearMouse)
    {
        code.operand(read.x, a.mouseX, &g_redirects.nearMouseX);
        code.operand(read.y, a.mouseY, &g_redirects.nearMouseY);
    }

    code.operand(a.pickCadPointer, a.cadPointer, &g_redirects.pickViewPointer);
    code.operand(a.redrawWidthOperand, a.surfaceWidth, &g_redirects.redrawWidth);
    code.operand(a.redrawHeightOperand, a.surfaceHeight, &g_redirects.redrawHeight);

    const char* const state = code.apply();

    // What the patched code reads, before it runs.
    if (code.ok())
    {
        g_settings = settings;
        g_game = resolveGame(code, a);
        g_installed = true;

        refreshNearMouse();
        g_redirects.redrawWidth = Screen::width_;
        g_redirects.redrawHeight = Screen::height_;
        syncPickView();
        if (g_moduleState->actions.copyMainBackSurfaces != &scrollBuffers)
        {
            g_redirects.scrollBuffers = g_moduleState->actions.copyMainBackSurfaces;
            g_moduleState->actions.copyMainBackSurfaces = &scrollBuffers;
        }
    }

    return state;
}

FeatureSpec LiveZoom::Feature(const ZoomLayout& layout)
{
    return { "zoom", [layout](CodeEdit& code) { return install(code, layout); } };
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
