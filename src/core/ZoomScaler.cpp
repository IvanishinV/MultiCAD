#include "pch.h"
#include "ZoomScaler.h"

#include <cstdint>

// RGB565 as 0000 0GGG GGG0 0000 RRRR R000 0001 1111, to blend all three at once.
static inline U32 expand565(const U32 c)
{
    return (c | (c << 16)) & 0x07E0F81F;
}

// Rounded: truncated, the zoomed-in map came out up to a level darker in every channel.
static inline U32 blend565(const U32 a, const U32 b, const U32 weight)
{
    constexpr U32 kHalf = 16 | 16 << 11 | 16 << 21;
    return ((a * (32 - weight) + b * weight + kHalf) >> 5) & 0x07E0F81F;
}

static inline Pixel pack565(const U32 c)
{
    return static_cast<Pixel>(c | (c >> 16));
}

// Screen pixel i shows the map pixel at `from`, and how much of the next, of 32. Sharp, map
// pixels keep their size: only the screen pixels on their edges mix, by how much of them lies past it.
static void sourcePosition(const S32 i, const ZoomAxis& axis, const bool sharp, S32& from, U32& weight)
{
    const int64_t position = std::max<int64_t>(
        (static_cast<int64_t>(axis.offset) << 16) + (static_cast<int64_t>(2 * i + 1) * axis.size << 15) / axis.screen - 32768, 0);

    from = static_cast<S32>(position >> 16);
    const int64_t fraction = position & 0xFFFF;
    const int64_t past = sharp ? std::clamp<int64_t>((fraction - 32768) * axis.screen / axis.size + 32768, 0, 65536)
                               : fraction;
    weight = static_cast<U32>(past >> 11);

    if (weight == 32)
    {
        ++from;
        weight = 0;
    }

    if (from >= axis.limit - 1)
    {
        from = axis.limit - 1;
        weight = 0;
    }
}

void ZoomStretch::prepareColumns(const ZoomAxis& x, const bool sharp)
{
    if (x == columnsFor_ && sharp == sharpFor_)
        return;

    columnFrom_.resize(x.screen);
    columnWeight_.resize(x.screen);

    for (S32 i = 0; i < x.screen; ++i)
    {
        S32 from;
        U32 weight;
        sourcePosition(i, x, sharp, from, weight);
        columnFrom_[i] = static_cast<U16>(from);
        columnWeight_[i] = static_cast<U8>(weight);
    }

    for (auto& r : rows_)
        r.resize(x.screen);

    columnsFor_ = x;
    sharpFor_ = sharp;
}

// A map row scaled across, expanded.
const U32* ZoomStretch::row(const ZoomPicture& picture, const S32 source)
{
    for (int i = 0; i < 2; ++i)
        if (rowOf_[i] == source)
            return rows_[i].data();

    // Rows go down the screen: the older one is the lower index.
    const int slot = rowOf_[0] < rowOf_[1] ? 0 : 1;
    const Pixel* const src = picture.pixels + static_cast<size_t>(source) * picture.stride;
    U32* const dst = rows_[slot].data();
    const U32 last = static_cast<U32>(picture.x.limit - 1);

    for (S32 x = 0; x < picture.x.screen; ++x)
    {
        const U32 from = columnFrom_[x];
        const U32 next = std::min<U32>(from + 1, last);
        dst[x] = blend565(expand565(src[from]), expand565(src[next]), columnWeight_[x]);
    }

    rowOf_[slot] = source;
    return dst;
}

void ZoomStretch::draw(const ZoomPicture& picture, const bool sharp, U8* const screen, const S32 pitch,
                       const std::vector<ZoomRect>& keep)
{
    prepareColumns(picture.x, sharp);
    rowOf_[0] = rowOf_[1] = -1;

    std::vector<std::pair<S32, S32>> covered;
    covered.reserve(keep.size());

    for (S32 y = 0; y < picture.y.screen; ++y)
    {
        bool rowsReady = false;
        const U32* upper = nullptr;
        const U32* lower = nullptr;
        U32 weight = 0;
        Pixel* const out = reinterpret_cast<Pixel*>(screen + y * pitch);

        ForOpenSpans(y, 0, picture.x.screen, keep, covered, [&](const S32 from, const S32 to)
        {
            if (!rowsReady)
            {
                S32 source;
                sourcePosition(y, picture.y, sharp, source, weight);

                upper = row(picture, source);
                lower = weight ? row(picture, source + 1) : upper;
                rowsReady = true;
            }

            for (S32 x = from; x < to; ++x)
                out[x] = pack565(blend565(upper[x], lower[x], weight));
        });
    }
}

// Screen pixel i covers map pixels [offset + i * size / screen, offset + (i + 1) * size / screen),
// within the limit. Weights that round to 0 are left out.
void ZoomShrink::coverage(const S32 i, const ZoomAxis& axis, Taps& taps)
{
    const int64_t offset = static_cast<int64_t>(axis.offset) << 16;
    const int64_t start = offset + (static_cast<int64_t>(i) * axis.size << 16) / axis.screen;
    const int64_t end = offset + (static_cast<int64_t>(i + 1) * axis.size << 16) / axis.screen;
    const int64_t span = end - start;

    taps.first = static_cast<S32>(start >> 16);
    taps.count = 0;

    int total = 0;
    int largest = 0;
    for (S32 p = taps.first; (static_cast<int64_t>(p) << 16) < end && p < axis.limit && taps.count < kMaxTaps; ++p)
    {
        const int64_t overlap = std::min<int64_t>(end, static_cast<int64_t>(p + 1) << 16)
                              - std::max<int64_t>(start, static_cast<int64_t>(p) << 16);
        const int weight = static_cast<int>((overlap * 32 + span / 2) / span);

        taps.weight[taps.count] = weight;
        total += weight;
        if (weight > static_cast<int>(taps.weight[largest]))
            largest = taps.count;

        ++taps.count;
    }

    taps.weight[largest] = static_cast<U32>(static_cast<int>(taps.weight[largest]) + 32 - total);

    int lead = 0;
    while (taps.count - lead > 1 && taps.weight[lead] == 0)
        ++lead;

    while (taps.count - lead > 1 && taps.weight[taps.count - 1] == 0)
        --taps.count;

    std::copy(taps.weight + lead, taps.weight + taps.count, taps.weight);
    taps.first += lead;
    taps.count -= lead;
}

void ZoomShrink::prepare(const ZoomPicture& picture)
{
    const ZoomAxis& x = picture.x;
    const ZoomAxis& y = picture.y;

    if (x != tapsFor_[0] || y != tapsFor_[1])
    {
        columnTaps_.resize(x.screen);
        columns_.resize(x.screen);
        maxPairs_ = 1;
        for (S32 i = 0; i < x.screen; ++i)
        {
            coverage(i, x, columnTaps_[i]);
            columns_[i] = { columnTaps_[i].first, (columnTaps_[i].count + 1) / 2 };
            maxPairs_ = std::max(maxPairs_, columns_[i].pairs);
        }

        pairWeights_.resize(static_cast<size_t>(x.screen) * maxPairs_);
        for (S32 i = 0; i < x.screen; ++i)
        {
            const Taps& t = columnTaps_[i];
            for (int j = 0; j < maxPairs_; ++j)
            {
                const short a = 2 * j < t.count ? static_cast<short>(t.weight[2 * j]) : 0;
                const short b = 2 * j + 1 < t.count ? static_cast<short>(t.weight[2 * j + 1]) : 0;
                pairWeights_[static_cast<size_t>(i) * maxPairs_ + j] = _mm_setr_epi16(a, a, a, a, b, b, b, b);
            }
        }

        rowTaps_.resize(y.screen);
        for (S32 i = 0; i < y.screen; ++i)
            coverage(i, y, rowTaps_[i]);

        // The sums go eight map pixels at a time, and a last pair may read one past the last.
        summed_.assign(static_cast<size_t>(x.limit + 16) * 4, 0);

        tapsFor_[0] = x;
        tapsFor_[1] = y;
    }

    cellColumns_ = (x.screen + kCellWidth - 1) / kCellWidth;
    cellRows_ = (y.screen + kCellHeight - 1) / kCellHeight;
    cells_.assign(static_cast<size_t>(cellColumns_) * cellRows_, 0);
}

void ZoomShrink::markAll()
{
    std::fill(cells_.begin(), cells_.end(), U8{ 1 });
}

void ZoomShrink::markScreen(const ZoomRect& r)
{
    const S32 left = std::max(r.left, 0);
    const S32 top = std::max(r.top, 0);
    const S32 right = std::min(r.right, static_cast<S32>(columnTaps_.size()));
    const S32 bottom = std::min(r.bottom, static_cast<S32>(rowTaps_.size()));
    if (left >= right || top >= bottom)
        return;

    const S32 first = left / kCellWidth;
    const S32 count = (right - 1) / kCellWidth - first + 1;
    for (S32 row = top / kCellHeight; row <= (bottom - 1) / kCellHeight; ++row)
        std::fill_n(cells_.begin() + row * cellColumns_ + first, count, U8{ 1 });
}

// The screen pixels whose taps take any of map pixels [from, to).
std::pair<S32, S32> ZoomShrink::screenSpan(const std::vector<Taps>& taps, const S32 from, const S32 to)
{
    const auto begin = std::partition_point(taps.begin(), taps.end(), [&](const Taps& t) { return t.first + t.count <= from; });
    const auto end = std::partition_point(begin, taps.end(), [&](const Taps& t) { return t.first < to; });
    return { static_cast<S32>(begin - taps.begin()), static_cast<S32>(end - taps.begin()) };
}

void ZoomShrink::markPicture(const ZoomRect& r)
{
    const auto [left, right] = screenSpan(columnTaps_, r.left, r.right);
    const auto [top, bottom] = screenSpan(rowTaps_, r.top, r.bottom);
    markScreen({ left, top, right, bottom });
}

bool ZoomShrink::anyMarked() const
{
    return std::find(cells_.begin(), cells_.end(), U8{ 1 }) != cells_.end();
}

// Screen row y's map rows, summed by its weights over map columns [from, to), at 32 times.
void ZoomShrink::sumRows(const ZoomPicture& picture, const S32 y, const S32 from, const S32 to)
{
    const Taps& t = rowTaps_[y];
    const Pixel* rows[kMaxTaps];
    __m128i weight[kMaxTaps];
    for (int k = 0; k < t.count; ++k)
    {
        rows[k] = picture.pixels + static_cast<size_t>(t.first + k) * picture.stride;
        weight[k] = _mm_set1_epi16(static_cast<short>(t.weight[k]));
    }

    const __m128i blue = _mm_set1_epi16(0x1F);
    const __m128i green = _mm_set1_epi16(0x3F);
    const __m128i zero = _mm_setzero_si128();

    for (S32 x = from & ~7; x < to; x += 8)
    {
        __m128i b = zero;
        __m128i g = zero;
        __m128i r = zero;
        for (int k = 0; k < t.count; ++k)
        {
            const __m128i p = _mm_loadu_si128(reinterpret_cast<const __m128i*>(rows[k] + x));
            b = _mm_add_epi16(b, _mm_mullo_epi16(_mm_and_si128(p, blue), weight[k]));
            g = _mm_add_epi16(g, _mm_mullo_epi16(_mm_and_si128(_mm_srli_epi16(p, 5), green), weight[k]));
            r = _mm_add_epi16(r, _mm_mullo_epi16(_mm_srli_epi16(p, 11), weight[k]));
        }

        const __m128i bgLow = _mm_unpacklo_epi16(b, g);
        const __m128i bgHigh = _mm_unpackhi_epi16(b, g);
        const __m128i rLow = _mm_unpacklo_epi16(r, zero);
        const __m128i rHigh = _mm_unpackhi_epi16(r, zero);
        __m128i* const out = reinterpret_cast<__m128i*>(summed_.data() + static_cast<size_t>(x) * 4);
        _mm_storeu_si128(out + 0, _mm_unpacklo_epi32(bgLow, rLow));
        _mm_storeu_si128(out + 1, _mm_unpackhi_epi32(bgLow, rLow));
        _mm_storeu_si128(out + 2, _mm_unpacklo_epi32(bgHigh, rHigh));
        _mm_storeu_si128(out + 3, _mm_unpackhi_epi32(bgHigh, rHigh));
    }
}

// Screen columns [from, to) of the summed row, averaged across at 1024 times, rounded.
void ZoomShrink::shrinkSpan(Pixel* const out, const S32 from, const S32 to)
{
    const __m128i half = _mm_setr_epi16(512, 512, 512, 0, 0, 0, 0, 0);
    const U16* const summed = summed_.data();

    // Blue, green, red in the low four lanes and the high four: their sum is the pixel.
    const auto pixel = [&](const S32 x)
    {
        const Column& c = columns_[x];
        const __m128i* const weight = pairWeights_.data() + static_cast<size_t>(x) * maxPairs_;
        const __m128i* const source = reinterpret_cast<const __m128i*>(summed + static_cast<size_t>(c.first) * 4);

        __m128i sum = _mm_add_epi16(half, _mm_mullo_epi16(_mm_loadu_si128(source), weight[0]));
        for (S32 j = 1; j < c.pairs; ++j)
            sum = _mm_add_epi16(sum, _mm_mullo_epi16(_mm_loadu_si128(source + j), weight[j]));

        return sum;
    };

    const auto two = [](const __m128i a, const __m128i b)
    {
        return _mm_srli_epi16(_mm_add_epi16(_mm_unpacklo_epi64(a, b), _mm_unpackhi_epi64(a, b)), 10);
    };

    S32 x = from;
    for (; x + 8 <= to; x += 8)
    {
        const __m128i p02 = two(pixel(x), pixel(x + 2));
        const __m128i p13 = two(pixel(x + 1), pixel(x + 3));
        const __m128i p46 = two(pixel(x + 4), pixel(x + 6));
        const __m128i p57 = two(pixel(x + 5), pixel(x + 7));
        const __m128i t0 = _mm_unpacklo_epi16(p02, p13);
        const __m128i t1 = _mm_unpackhi_epi16(p02, p13);
        const __m128i t2 = _mm_unpacklo_epi16(p46, p57);
        const __m128i t3 = _mm_unpackhi_epi16(p46, p57);
        const __m128i bg03 = _mm_unpacklo_epi32(t0, t1);
        const __m128i r03 = _mm_unpackhi_epi32(t0, t1);
        const __m128i bg47 = _mm_unpacklo_epi32(t2, t3);
        const __m128i r47 = _mm_unpackhi_epi32(t2, t3);
        const __m128i b = _mm_unpacklo_epi64(bg03, bg47);
        const __m128i g = _mm_unpackhi_epi64(bg03, bg47);
        const __m128i r = _mm_unpacklo_epi64(r03, r47);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out + x),
                         _mm_or_si128(_mm_or_si128(b, _mm_slli_epi16(g, 5)), _mm_slli_epi16(r, 11)));
    }

    for (; x < to; ++x)
    {
        const __m128i a = pixel(x);
        const __m128i s = _mm_srli_epi16(_mm_add_epi16(a, _mm_unpackhi_epi64(a, a)), 10);
        out[x] = static_cast<Pixel>(_mm_extract_epi16(s, 0) | _mm_extract_epi16(s, 1) << 5 | _mm_extract_epi16(s, 2) << 11);
    }
}

void ZoomShrink::draw(const ZoomPicture& picture, U8* const screen, const S32 pitch, const std::vector<ZoomRect>& keep)
{
    std::vector<std::pair<S32, S32>> covered;
    covered.reserve(keep.size());

    const S32 width = static_cast<S32>(columnTaps_.size());
    const S32 height = static_cast<S32>(rowTaps_.size());
    for (S32 y = 0; y < height; ++y)
    {
        const U8* const cells = cells_.data() + static_cast<size_t>(y / kCellHeight) * cellColumns_;
        Pixel* const out = reinterpret_cast<Pixel*>(screen + y * pitch);

        for (S32 c = 0; c < cellColumns_;)
        {
            if (!cells[c])
            {
                ++c;
                continue;
            }

            S32 end = c + 1;
            while (end < cellColumns_ && cells[end])
                ++end;

            ForOpenSpans(y, c * kCellWidth, std::min(end * kCellWidth, width), keep, covered,
                         [&](const S32 from, const S32 to)
            {
                const Taps& last = columnTaps_[to - 1];
                sumRows(picture, y, columnTaps_[from].first, last.first + last.count);
                shrinkSpan(out, from, to);
            });

            c = end;
        }
    }
}
