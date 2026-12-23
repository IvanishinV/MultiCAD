#pragma once

#include "types.h"

#include <algorithm>
#include <array>
#include <emmintrin.h>
#include <utility>
#include <vector>

// Live zoom's scaling of the map picture to the screen, around the interface. No game state:
// the caller gives the picture, the screen and what to leave alone.

struct ZoomRect
{
    S32 left;
    S32 top;
    S32 right;
    S32 bottom;

    bool operator==(const ZoomRect&) const = default;
};

// Map pixels [offset, offset + size) are shown over `screen` pixels; the picture has `limit`.
struct ZoomAxis
{
    S32 offset;
    S32 size;
    S32 screen;
    S32 limit;

    bool operator==(const ZoomAxis&) const = default;
};

// RGB565 rows of `stride` pixels.
struct ZoomPicture
{
    const Pixel* pixels;
    S32 stride;
    ZoomAxis x;
    ZoomAxis y;
};

// Calls `span(from, to)` for the parts of [left, right) on row y that no rect in `keep` covers.
template<typename Span>
void ForOpenSpans(const S32 y, const S32 left, const S32 right, const std::vector<ZoomRect>& keep,
                  std::vector<std::pair<S32, S32>>& covered, const Span& span)
{
    covered.clear();
    for (const ZoomRect& r : keep)
        if (y >= r.top && y < r.bottom && r.left < right && r.right > left)
            covered.emplace_back(r.left, r.right);

    std::sort(covered.begin(), covered.end());

    S32 x = left;
    for (const auto& [from, to] : covered)
    {
        if (from > x)
            span(x, std::min(from, right));

        x = std::max(x, to);
        if (x >= right)
            return;
    }

    if (x < right)
        span(x, right);
}

// Zoomed in: a screen pixel blends two map pixels each way. Sharp keeps map pixels the same
// size, mixing only the screen pixels on their edges; smooth blends them all.
class ZoomStretch
{
public:
    void draw(const ZoomPicture& picture, bool sharp, U8* screen, S32 pitch, const std::vector<ZoomRect>& keep);

private:
    void prepareColumns(const ZoomAxis& x, bool sharp);
    const U32* row(const ZoomPicture& picture, S32 source);

    std::vector<U16> columnFrom_;
    std::vector<U8>  columnWeight_;
    ZoomAxis columnsFor_{ -1, 0, 0, 0 };
    bool sharpFor_{ false };

    std::array<std::vector<U32>, 2> rows_;
    S32 rowOf_[2]{ -1, -1 };
};

// Zoomed out: a screen pixel averages the map pixels it covers, each by how much of it it
// covers. Only the marked screen cells are drawn.
class ZoomShrink
{
public:
    static constexpr S32 kCellWidth = 16;
    static constexpr S32 kCellHeight = 8;

    // The tables for the picture's axes, and no cell marked.
    void prepare(const ZoomPicture& picture);

    void markAll();
    void markScreen(const ZoomRect& r);

    // The screen pixels that take any of the map pixels in `r`.
    void markPicture(const ZoomRect& r);

    bool anyMarked() const;

    void draw(const ZoomPicture& picture, U8* screen, S32 pitch, const std::vector<ZoomRect>& keep);

private:
    static constexpr int kMaxTaps = 8;

    // The map pixels of one screen pixel along an axis, and their weights of 32.
    struct Taps
    {
        S32 first;
        int count;
        U32 weight[kMaxTaps];
    };

    // A screen column's first map column, and its map columns two to a load.
    struct Column
    {
        S32 first;
        S32 pairs;
    };

    static void coverage(S32 i, const ZoomAxis& axis, Taps& taps);
    static std::pair<S32, S32> screenSpan(const std::vector<Taps>& taps, S32 from, S32 to);

    void sumRows(const ZoomPicture& picture, S32 y, S32 from, S32 to);
    void shrinkSpan(Pixel* out, S32 from, S32 to);

    std::vector<Taps> columnTaps_;
    std::vector<Taps> rowTaps_;
    ZoomAxis tapsFor_[2]{ { -1, 0, 0, 0 }, { -1, 0, 0, 0 } };

    // A screen row's map rows summed into blue, green, red and 0 as 16-bit lanes a map pixel;
    // a screen pixel takes them by its weights in eight lanes.
    std::vector<U16>     summed_;
    std::vector<Column>  columns_;
    std::vector<__m128i> pairWeights_;
    int maxPairs_{ 1 };

    std::vector<U8> cells_;
    S32 cellColumns_{ 0 };
    S32 cellRows_{ 0 };
};
