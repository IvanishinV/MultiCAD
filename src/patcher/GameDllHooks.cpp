#include "pch.h"
#include "GameDllHooks.h"
#include "UiFilter.h"
#include "GameIni.h"
#include "PlayerColours.h"
#include "LiveZoom.h"
#include "types.h"

#include <bit>
#include <tuple>

int __declspec(noinline) __fastcall GameDllHooks::sub_1001D240(GameData5* self, void* /*dummy*/, int** a2)
{
    if (!self || !a2 || !a2[1] || !self->param_04)
        return 0;

    const int flags = a2[1][8];
    const uint8_t a2_byte28 = *((uint8_t*)a2 + 28);

    if (self->param_B3
        || (self->param_1A & 1) != 0
        || self->param_B8[0]
        || self->param_1C != a2_byte28 && (flags & 0x4000000) == 0
        || !(*(int(__thiscall**)(int*, int*))(*self->param_04 + 48))(self->param_04, a2[1]))
    {
        return 0;
    }

    if ((flags & 0x4200000) != 0)
    {
        if (self->param_17A >= self->param_04[0x51D])
            return 0;
    }
    else if ((flags & 0x1000000) == 0 || self->param_17A + 2 > self->param_04[1309])
    {
        return 0;
    }

    return 1;
}


// The stock routine re-reads the head after each unlink and dereferences it
// before testing for kObjRefNone, so emptying the list indexes entries[0xFFFF]
// and reads ~0x6FFF9 bytes past the array (crash at Game_Dll+0x30EE9). The tail
// of its second pass repeats the mistake, which is why both passes are
// reimplemented here instead of the deref being patched in place.
void GameDllHooks::unlinkObjectRefs(uint16_t* head, uint32_t object, const ObjectRefListData& data)
{
    ObjectRefEntry* const entries = data.entries;

    if (!head || !entries)
        return;

    // Strip matching nodes off the front of the list.
    for (uint16_t idx = *head; idx != kObjRefNone; idx = *head)
    {
        ObjectRefEntry& entry = entries[idx];

        if ((entry.flags & kObjRefInUse) == 0 || entry.object != object)
            break;

        *head = entry.next;
        entry.next = data.freeHead;
        data.freeHead = idx;
    }

    // Walk what is left, unlinking matches behind `prev`.
    uint16_t prev = *head;
    if (prev == kObjRefNone)
        return;

    for (uint16_t cur = entries[prev].next; cur != kObjRefNone; )
    {
        ObjectRefEntry& entry = entries[cur];

        if ((entry.flags & kObjRefInUse) != 0 && entry.object == object)
        {
            entries[prev].next = entry.next;
            entry.next = data.freeHead;
            data.freeHead = cur;
        }

        const uint16_t next = entries[prev].next;
        if (next == kObjRefNone)
            return;

        prev = next;
        cur = entries[prev].next;
    }
}

void __declspec(noinline) __fastcall GameDllHooks::sub_10030E80(uint16_t* self, void* /*dummy*/, uint32_t object)
{
    auto* const g = globals_;

    ObjectRefListData data
    {
        g->getValue<ObjectRefEntry*>(0xB31E8),
        *g->getPtr<uint16_t>(0xB31E0)
    };

    unlinkObjectRefs(self, object, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_10031A40(uint16_t* self, void* /*dummy*/, uint32_t object)
{
    auto* const g = globals_;

    ObjectRefListData data
    {
        g->getValue<ObjectRefEntry*>(0xB3238),
        *g->getPtr<uint16_t>(0xB3230)
    };

    unlinkObjectRefs(self, object, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_10031DE0(uint16_t* self, void* /*dummy*/, uint32_t object)
{
    auto* const g = globals_;

    ObjectRefListData data
    {
        g->getValue<ObjectRefEntry*>(0xB71E8),
        *g->getPtr<uint16_t>(0xB71E0)
    };

    unlinkObjectRefs(self, object, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_10031DF0(uint16_t* self, void* /*dummy*/, uint32_t object)
{
    auto* const g = globals_;

    ObjectRefListData data
    {
        g->getValue<ObjectRefEntry*>(0xB31C8),
        *g->getPtr<uint16_t>(0xB31C0)
    };

    unlinkObjectRefs(self, object, data);
}

void __declspec(noinline) __cdecl GameDllHooks::sub_1003E7B0(UnkEntry* a1, int a2, int* a3, int a4)
{
    auto* const g = globals_;

    SomeRandCalcData data
    {
        a1,
        a2,
        a3,
        a4,
        g->getFn<int(__thiscall)(UnkEntry*, int)>(0x2560),
        *g->getPtr<int>(0x295144)
    };

    someRandCalc(data);
}

void __declspec(noinline) __cdecl GameDllHooks::sub_1003E7B0_de(UnkEntry* a1, int a2, int* a3, int a4)
{
    auto* const g = globals_;

    SomeRandCalcData data
    {
        a1,
        a2,
        a3,
        a4,
        g->getFn<int(__thiscall)(UnkEntry*, int)>(0x2650),
        *g->getPtr<int>(0x295110)
    };

    someRandCalc(data);
}

void __declspec(noinline) __cdecl GameDllHooks::sub_1003E7B0_fr(UnkEntry* a1, int a2, int* a3, int a4)
{
    auto* const g = globals_;

    SomeRandCalcData data
    {
        a1,
        a2,
        a3,
        a4,
        g->getFn<int(__thiscall)(UnkEntry*, int)>(0x2650),
        *g->getPtr<int>(0x299130)
    };

    someRandCalc(data);
}


void __declspec(noinline) __fastcall GameDllHooks::sub_10055A20(uint32_t* buffer, void* /*dummy*/, int shiftX, int shiftY)
{
    static constexpr uint32_t BUFFER_OFFSET = 8;

    const int rowBytes = (int)buffer[0];    // number of useful bytes in line
    const int height = (int)buffer[1];      // number of line
    const int colShift = shiftX >> 4;       // how many bytes to move in line
    const int rowShift = shiftY >> 3;       // how many lines to move

    // Quick check: if the shift completely takes the image out of bounds -> zero the entire buffer
    if (colShift > rowBytes || rowShift > height || -colShift > rowBytes || -rowShift > height)
    {
        // Zero out the useful part of each line
        for (int r = 0; r < height; ++r)
        {
            uint8_t* dest = reinterpret_cast<uint8_t*>(buffer) + BUFFER_OFFSET + r * kRowStrideByteSize;
            std::memset(dest, 0, (size_t)rowBytes);
        }
        return;
    }

    // Calculate the copy range inside the line
    const int absColShift = (colShift >= 0) ? colShift : -colShift;
    const int copyLen = rowBytes - absColShift; // Number of bytes to be copied from source to dest

    // If there are no useful bytes to copy, just zero everything within the destination area
    if (copyLen <= 0)
    {
        for (int r = 0; r < height; ++r)
        {
            uint8_t* dest = reinterpret_cast<uint8_t*>(buffer) + BUFFER_OFFSET + r * kRowStrideByteSize;
            std::memset(dest, 0, (size_t)rowBytes);
        }
        return;
    }

    // We choose the direction of traversal of lines so as not to overwrite the original lines before reading:
    // - if dest > src - iterate from bottom to top
    // - otherwise - iterate from top to bottom
    if (rowShift > 0)
    {
        // process from bottom to top
        for (int destR = height - 1; destR >= 0; --destR)
        {
            int srcR = destR - rowShift;

            uint8_t* dest = reinterpret_cast<uint8_t*>(buffer) + BUFFER_OFFSET + destR * kRowStrideByteSize;

            if (srcR < 0 || srcR >= height)
            {
                // No source - just zero the line
                std::memset(dest, 0, (size_t)rowBytes);
                continue;
            }

            uint8_t* src = reinterpret_cast<uint8_t*>(buffer) + BUFFER_OFFSET + srcR * kRowStrideByteSize;

            if (colShift >= 0)
            {
                // Copy src[0 .. copyLen-1] -> dest[colShift .. colShift+copyLen-1]
                std::memmove(dest + colShift, src, (size_t)copyLen);
                // Clear left prefix
                if (colShift > 0)
                    std::memset(dest, 0, (size_t)colShift);
            }
            else
            {
                // colShift < 0: copy src[absColShift .. absColShift+copyLen-1] -> dest[0 .. copyLen-1]
                std::memmove(dest, src + absColShift, (size_t)copyLen);
                // Clear right suffix
                if (absColShift > 0)
                    std::memset(dest + copyLen, 0, (size_t)absColShift);
            }
        }
    }
    else if (rowShift < 0)
    {
        // Process from top to bottom
        for (int destR = 0; destR < height; ++destR)
        {
            int srcR = destR - rowShift; // Since rowShift < 0, srcR > destR

            uint8_t* dest = reinterpret_cast<uint8_t*>(buffer) + BUFFER_OFFSET + destR * kRowStrideByteSize;

            if (srcR < 0 || srcR >= height)
            {
                std::memset(dest, 0, (size_t)rowBytes);
                continue;
            }

            uint8_t* src = reinterpret_cast<uint8_t*>(buffer) + BUFFER_OFFSET + srcR * kRowStrideByteSize;

            if (colShift >= 0)
            {
                std::memmove(dest + colShift, src, (size_t)copyLen);
                if (colShift > 0) std::memset(dest, 0, (size_t)colShift);
            }
            else
            {
                std::memmove(dest, src + absColShift, (size_t)copyLen);
                if (absColShift > 0) std::memset(dest + copyLen, 0, (size_t)absColShift);
            }
        }
    }
    else
    {
        // rowShift == 0: no line shifting - just copy in any direction
        for (int destR = 0; destR < height; ++destR)
        {
            uint8_t* dest = reinterpret_cast<uint8_t*>(buffer) + BUFFER_OFFSET + destR * kRowStrideByteSize;
            uint8_t* src = reinterpret_cast<uint8_t*>(buffer) + BUFFER_OFFSET + destR * kRowStrideByteSize;

            if (colShift >= 0)
            {
                std::memmove(dest + colShift, src, (size_t)copyLen);
                if (colShift > 0) std::memset(dest, 0, (size_t)colShift);
            }
            else
            {
                std::memmove(dest, src + absColShift, (size_t)copyLen);
                if (absColShift > 0) std::memset(dest + copyLen, 0, (size_t)absColShift);
            }
        }
    }
}

void __declspec(noinline) __fastcall GameDllHooks::sub_10055DC0(uint32_t* input)
{
    if (input[1] == 0)
        return;

    for (U32 i = 0, *v2 = &input[2]; i < input[1]; ++i)
    {
        memset(v2, 0, input[0]);
        v2 += kRowStrideDwordSize;
    }
}

void __declspec(noinline) __fastcall GameDllHooks::sub_10055E00(int* input, void* /*dummy*/, char a2, int a3, int a4, int a5, int a6)
{
    int v6 = a3 >> 4;
    int v7 = a6 >> 3;
    int v8 = a5 >> 4;
    int v9 = a4 >> 3;

    if (v6 < 0)
        v6 = 0;
    else if (v6 >= input[0])
        return;

    if (v9 < 0)
        v9 = 0;
    else if (v9 >= input[1])
        return;

    if (v8 < 0)
        return;
    else if (v8 >= input[0])
        v8 = input[0] - 1;

    if (v7 < 0)
        return;
    else if (v7 >= input[1])
        v7 = input[1] - 1;

    int v11 = v7 - v9 + 1;
    if (v11)
    {
        char* v12 = (char*)&input[kRowStrideDwordSize * v9 + 2] + v6;
        const int v13 = v8 - v6 + 1;
        do
        {
            if (v13)
            {
                int v15 = v13;
                do
                {
                    *v12++ |= a2;
                    --v15;
                } while (v15);
            }
            v12 += kRowStrideByteSize - v13;
            --v11;
        } while (v11);
    }
}

void __declspec(noinline) __fastcall GameDllHooks::sub_10055E90(int* input, void* /*dummy*/, char a2, int a3, int a4, __int16* a5)
{
    int v5 = *a5;
    int v6 = a5[1];
    int v7 = v6 + a5[3] + a4 - 1;
    int v8 = v6 + a4;
    int v9 = (v5 + a3) >> 4;
    int v10 = v7 >> 3;
    int v11 = (v5 + a5[2] + a3 - 1) >> 4;
    int v12 = v8 >> 3;

    if (v9 < 0)
        v9 = 0;
    else if (v9 >= *input)
        return;

    if (v12 < 0)
        v12 = 0;
    else if (v12 >= input[1])
        return;

    if (v11 < 0)
        return;
    else if (v11 >= *input)
        v11 = *input - 1;

    int v13 = input[1];
    if (v10 < 0)
        return;
    else if (v10 >= v13) v10 = v13 - 1;

    int v14 = v10 - v12 + 1;
    char* v15 = (char*)&input[kRowStrideDwordSize * v12 + 2] + v9;
    int v16 = v11 - v9 + 1;

    if (v14)
    {
        int v17 = v14;
        do
        {
            if (v16)
            {
                int v18 = v16;
                do
                {
                    *v15++ |= a2;
                    --v18;
                } while (v18);
            }
            v15 += kRowStrideByteSize - v16;
            --v17;
        } while (v17);
    }
}

void __declspec(noinline) __fastcall GameDllHooks::sub_10055F40(int* input, void* /*dummy*/, char a2, int a3, int a4, int a5, int a6)
{
    int v6 = a3 >> 4;
    int v7 = a6 >> 3;
    int v8 = a5 >> 4;
    int v9 = a4 >> 3;

    if (v6 < 0)
        v6 = 0;
    else if (v6 >= *input)
        return;

    if (v9 < 0)
        v9 = 0;
    else if (v9 >= input[1])
        return;

    if (v8 < 0)
        return;
    else if (v8 >= *input)
        v8 = *input - 1;

    int v10 = input[1];
    if (v7 < 0)
        return;
    else if (v7 >= v10)
        v7 = v10 - 1;

    char* v11 = (char*)&input[kRowStrideDwordSize * v9 + 2] + v6;
    int v12 = v8 - v6 + 1;
    int v13 = v7 - v9 + 1;

    if (v13)
    {
        int v14 = v13;
        do
        {
            if (v12)
            {
                int v15 = v12;
                do
                {
                    *v11++ &= -1 - a2;
                    --v15;
                } while (v15);
            }
            v11 += kRowStrideByteSize - v12;
            --v14;
        } while (v14);
    }
}

void __declspec(noinline) __fastcall GameDllHooks::sub_10055FE0(int* input, void* /*dummy*/, char a2)
{
    const int width = input[0];
    const int height = input[1];
    if (height <= 0)
        return;

    const uint8_t clearMask = static_cast<uint8_t>(~a2);
    uint8_t* row = reinterpret_cast<uint8_t*>(input + 2);

    for (int r = 0; r < height; ++r)
    {
        for (int i = 0; i < width; ++i)
            row[i] &= clearMask;
        row += kRowStrideByteSize;
    }
}

// True iff (p[i] & mask) == mask for all i in [lo, hi], a native word at a time (SWAR).
static inline bool spanAllMasked(const uint8_t* p, int lo, int hi, uint8_t mask)
{
    constexpr int W = static_cast<int>(sizeof(size_t));
    const size_t ones = static_cast<size_t>(-1) / 0xFF;     // 0x01010101.. repunit
    const size_t maskB = static_cast<size_t>(mask) * ones;  // mask broadcast to every byte
    int i = lo;
    for (; i + W <= hi + 1; i += W)
    {
        size_t w;
        std::memcpy(&w, p + i, sizeof(w));
        if ((w & maskB) != maskB)
            return false;
    }
    for (; i <= hi; ++i)
        if ((mask & p[i]) != mask)
            return false;
    return true;
}

// True iff (p[i] & mask) != 0 for all i in [lo, hi], a native word at a time (has-zero-byte SWAR).
static inline bool spanAllHaveMask(const uint8_t* p, int lo, int hi, uint8_t mask)
{
    constexpr int W = static_cast<int>(sizeof(size_t));
    const size_t ones = static_cast<size_t>(-1) / 0xFF;     // 0x01010101.. repunit
    const size_t high = ones * 0x80;                        // 0x80808080..
    const size_t maskB = static_cast<size_t>(mask) * ones;
    int i = lo;
    for (; i + W <= hi + 1; i += W)
    {
        size_t w;
        std::memcpy(&w, p + i, sizeof(w));
        const size_t t = w & maskB;                         // per-byte p[i] & mask
        if ((t - ones) & ~t & high)                         // any zero byte -> some (p[i]&mask)==0
            return false;
    }
    for (; i <= hi; ++i)
        if ((p[i] & mask) == 0)
            return false;
    return true;
}

// First i in [lo, hiExcl) with (p[i] & mask) == mask, else hiExcl. Skips a native
// word of non-matching cells at a time (hasvalue SWAR), then pinpoints scalar.
static inline int findFirstAllMasked(const uint8_t* p, int lo, int hiExcl, uint8_t mask)
{
    constexpr int W = static_cast<int>(sizeof(size_t));
    const size_t ones = static_cast<size_t>(-1) / 0xFF;
    const size_t high = ones * 0x80;
    const size_t maskB = static_cast<size_t>(mask) * ones;
    int i = lo;
    for (; i + W <= hiExcl; i += W)
    {
        size_t w;
        std::memcpy(&w, p + i, sizeof(w));
        const size_t x = (w & maskB) ^ maskB;               // zero byte where (p[i]&mask)==mask
        if ((x - ones) & ~x & high)
            for (int j = i; j < i + W; ++j)
                if ((mask & p[j]) == mask)
                    return j;
    }
    for (; i < hiExcl; ++i)
        if ((mask & p[i]) == mask)
            return i;
    return hiExcl;
}

// First i in [lo, hiExcl) with (p[i] & mask) != 0, else hiExcl. Skips words with
// no matching cell (mask broadcast), then pinpoints scalar.
static inline int findFirstAnyMasked(const uint8_t* p, int lo, int hiExcl, uint8_t mask)
{
    constexpr int W = static_cast<int>(sizeof(size_t));
    const size_t ones = static_cast<size_t>(-1) / 0xFF;
    const size_t maskB = static_cast<size_t>(mask) * ones;
    int i = lo;
    for (; i + W <= hiExcl; i += W)
    {
        size_t w;
        std::memcpy(&w, p + i, sizeof(w));
        if ((w & maskB) != 0)
            for (int j = i; j < i + W; ++j)
                if ((p[j] & mask) != 0)
                    return j;
    }
    for (; i < hiExcl; ++i)
        if ((p[i] & mask) != 0)
            return i;
    return hiExcl;
}

int  __declspec(noinline) __fastcall GameDllHooks::sub_10056030(uint8_t* input, void* /*dummy*/, int x, int y, GameData* const gd)
{
    const int maxX = gd->maxX;
    const int maxY = gd->maxY;
    const uint8_t mask = gd->mask;
    const uint8_t maskValue = gd->maskValue;

    if (y >= maxY)
        return 0;

    uint8_t* line = &input[kRowStrideByteSize * y + 8];

    for (;;)
    {
        while (x >= maxX)
        {
            if (++y >= maxY)
                return 0;
            x = gd->x;
            line += kRowStrideByteSize;
        }
        x = findFirstAnyMasked(line, x, maxX, mask);
        if (x < maxX)
            break;
    }

    line[x] &= maskValue;

    int v11 = x + 1;
    if (v11 < maxX)
    {
        do
        {
            uint8_t v13 = line[v11];
            if ((v13 & mask) == 0)
                break;
            line[v11++] = maskValue & v13;
        } while (v11 < maxX);
    }

    int v14 = v11 - 1;
    int v15 = y + 1;

    if (v15 < maxY)
    {
        uint8_t* nextLine = line + kRowStrideByteSize;
        uint8_t* ptrMask = &input[kRowStrideByteSize * v15 + 9 + v14];

        while (v15 < maxY)
        {
            if (!spanAllHaveMask(nextLine, x, v14, mask))
                goto doneMasking;

            bool cond1 = (x <= gd->x) || ((nextLine[x - 1] & mask) == 0);
            bool cond2 = (v14 >= (gd->maxX - 1)) || ((*ptrMask & mask) == 0);

            if (cond1 && cond2)
            {
                for (int j = x; j <= v14; ++j)
                    nextLine[j] &= maskValue;

                ptrMask += kRowStrideByteSize;
                nextLine += kRowStrideByteSize;

                ++v15;
                if (v15 < maxY)
                    continue;
            }

            break;
        }
    }

doneMasking:
    gd->alignX = 16 * x;
    gd->alignY = 8 * y;
    gd->allowX = 16 * v14 + 15;
    gd->allowY = 8 * v15 - 1;

    return 1;
}

int  __declspec(noinline) __fastcall GameDllHooks::sub_10056170(uint8_t* input, void* /*dummy*/, int x, int y, GameData* const gd)
{
    const int maxX = gd->maxX;
    const int maxY = gd->maxY;
    const uint8_t mask = gd->mask;
    const uint8_t maskValue = gd->maskValue;

    if (y >= maxY)
        return 0;

    uint8_t* line = &input[kRowStrideByteSize * y + 8];

    for (;;)
    {
        while (x >= maxX)
        {
            if (++y >= maxY)
                return 0;
            x = gd->x;
            line += kRowStrideByteSize;
        }
        x = findFirstAllMasked(line, x, maxX, mask);
        if (x < maxX)
            break;
    }

    line[x] &= maskValue;

    int v10 = x + 1;
    if (v10 < maxX)
    {
        do
        {
            if ((mask & line[v10]) != mask)
                break;
            line[v10++] &= maskValue;
        } while (v10 < maxX);
    }

    int v13 = v10 - 1;
    int v12 = y + 1;

    if (v12 < maxY)
    {
        uint8_t* nextLine = line + kRowStrideByteSize;
        uint8_t* ptrMask = nextLine + 1 + v13;

        while (v12 < maxY)
        {
            if (!spanAllMasked(nextLine, x, v13, mask))
                goto doneMasking;

            bool cond1 = (x <= gd->x) || ((mask & nextLine[x - 1]) != mask);
            bool cond2 = (v13 >= maxX - 1) || ((*ptrMask & mask) != mask);

            if (cond1 && cond2)
            {
                for (int i = x; i <= v13; ++i)
                    nextLine[i] &= maskValue;

                ptrMask += kRowStrideByteSize;
                nextLine += kRowStrideByteSize;

                ++v12;
                continue;
            }
            break;
        }
    }

doneMasking:
    gd->alignX = 16 * x;
    gd->alignY = 8 * y;
    gd->allowX = 16 * v13 + 15;
    gd->allowY = 8 * v12 - 1;

    return 1;
}

int  __declspec(noinline) __fastcall GameDllHooks::sub_100563B0(uint8_t* input, void* /*dummy*/, int x, int y, GameData2* const gd)
{
    const uint8_t mask = gd->mask;
    const uint8_t maskValue = gd->maskValue;
    const uint8_t combinedMask = mask | maskValue;
    const uint8_t clearMask = static_cast<uint8_t>(-1 - combinedMask);

    const int maxX = gd->maxX;
    const int maxY = gd->maxY;

    if (y >= maxY)
        return 0;

    uint8_t* line = &input[kRowStrideByteSize * y + 8];

    for (;;)
    {
        while (x >= maxX)
        {
            ++y;
            if (y >= maxY)
                return 0;

            line += kRowStrideByteSize;
            x = gd->x;
        }
        const int found = findFirstAnyMasked(line, x, maxX, combinedMask);
        if (found < maxX)
        {
            x = found;
            break;
        }
        x = maxX;
    }

    uint8_t cellMask = line[x] & combinedMask;
    line[x] &= clearMask;

    int vNext = x + 1;
    if (vNext < maxX)
    {
        do
        {
            uint8_t val = line[vNext];
            if ((val & cellMask) == 0)
                break;
            line[vNext++] &= clearMask;
        } while (vNext < maxX);
    }

    int vEndX = vNext - 1;
    int vNextY = y + 1;

    if (vNextY < maxY)
    {
        line += kRowStrideByteSize;
        while (vNextY < maxY)
        {
            if (!spanAllHaveMask(line, x, vEndX, cellMask))
                goto doneMasking;

            for (int idx = x; idx <= vEndX; ++idx)
                line[idx] &= -1 - combinedMask;

            ++vNextY;
            line += kRowStrideByteSize;
        }
    }

doneMasking:
    gd->alignX = 16 * x;
    gd->alignY = 8 * y;
    gd->allowX = 16 * vEndX + 15;
    gd->allowY = 8 * vNextY - 1;
    gd->cellMask = cellMask;

    return 1;
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1005C170()
{
    auto* const g = globals_;

    int* dword_100ADF88 = g->getPtr<int>(0xADF88);
    int* dword_10299D64 = g->getPtr<int>(0x299D64);
    int* dword_10295C58 = g->getPtr<int>(0x295C58);
    char* byte_10295C5F = g->getPtr<char>(0x295C5F);
    char* byte_10295C60 = g->getPtr<char>(0x295C60);
    char* byte_10296CEE = g->getPtr<char>(0x296CEE);
    char* byte_102996E0 = g->getPtr<char>(0x2996E0);
    int16_t* word_10296C63 = g->getPtr<int16_t>(0x296C63);
    char* byte_102990E0 = g->getPtr<char>(0x2990E0);
    int dword_10383CAC = g->getValue<int>(0x383CAC);

    auto sub_10056740 = g->getFn<void(__cdecl)(void*)>(0x56740);
    auto sub_100592C0 = g->getFn<void(__stdcall)(void*, size_t)>(0x592C0);
    auto sub_1005C0D0 = g->getFn<void(__cdecl)(char*, char*)>(0x5C0D0);

    int& randSeed = *g->getPtr<int>(0x295144);
    auto randNext = [&randSeed]() {
        randSeed = 0x41C64E6D * randSeed + 0x3039;
        return HIWORD(randSeed) & 0x7FFF;
        };

    int count = *dword_10299D64;

    char tempBuffer[128];
    memcpy(tempBuffer, &byte_102990E0[128 * dword_10383CAC], sizeof(tempBuffer));

    size_t writeIndex = 2;
    *(uint16_t*)byte_10295C60 = (uint16_t)randNext();
    *dword_10295C58 = 2;

    int16_t* currentWord = word_10296C63;
    constexpr size_t kBlockSize = 146;
    for (int i = 0; i < count; ++i, currentWord = currentWord + 73)
    {
        unsigned char flags = *((unsigned char*)currentWord - 3);
        // Condition when ordering unit to move
        if ((flags & 0x20) == 0)
        {
            int j = 0;
            bool skip = false;
            while (!*((unsigned char*)currentWord + j + 11))
            {
                if (++j >= 128)
                {
                    skip = true;
                    break;
                }
            }
            if (skip)
                continue;

            sub_1005C0D0(tempBuffer, (char*)currentWord + 11);

            writeIndex = *dword_10295C58;
            byte_10295C60[writeIndex++] = flags;
            if (flags & 0x40)
            {
                memcpy(&byte_10295C60[writeIndex], currentWord, 2 * sizeof(int16_t));
                writeIndex += 2 * sizeof(int16_t);
            }

            if ((char)flags < 0)
            {
                memcpy(&byte_10295C60[writeIndex], &currentWord[2], sizeof(int16_t));
                writeIndex += sizeof(int16_t);
            }

            count = *dword_10299D64;

            char lastChar = *((unsigned char*)currentWord + 6);
            byte_10295C60[writeIndex++] = lastChar;

            *dword_10295C58 = writeIndex;
        }
        else
        {
            switch (flags)
            {
            case 33:
            {
                char v10 = *((char*)currentWord + 6);
                byte_10295C60[writeIndex++] = 33;
                byte_10295C60[writeIndex++] = v10;
                *dword_10295C58 = writeIndex;

                if (v10 & 0x80)
                    byte_10295C60[writeIndex++] = *((char*)currentWord + 4);

                if (v10 & 0x40)
                {
                    memcpy(&byte_10295C60[writeIndex], currentWord, 2 * sizeof(int16_t));
                    writeIndex += 2 * sizeof(int16_t);
                }

                *dword_10295C58 = writeIndex;

                break;
            }
            case 34:
            {
                byte_10295C60[writeIndex++] = 34;

                byte_10295C60[writeIndex] = *((char*)currentWord + 6);
                *dword_10295C58 = ++writeIndex;
                break;
            }
            case 35:
            {
                // Case when saving game
                int v5 = *currentWord;
                byte_10295C60[writeIndex++] = 35;
                byte_10295C60[writeIndex++] = static_cast<char>(v5);
                *dword_10295C58 = writeIndex;
                if (v5 == 0)
                {
                    byte_10295C60[writeIndex] = *((char*)currentWord + 2);
                }
                else if (v5 == 2)
                {
                    char* src = *(char**)(byte_10296CEE + i * kBlockSize);
                    if (src)
                    {
                        for (int k = 0; k < 16; ++k)
                        {
                            byte_10295C5F[++writeIndex] = *src++;
                            *dword_10295C58 = writeIndex;
                        }
                        while (*src)
                        {
                            byte_10295C60[writeIndex++] = *src++;
                            *dword_10295C58 = writeIndex;
                        }

                        byte_10295C60[writeIndex] = *src;
                    }
                }
                *dword_10295C58 = ++writeIndex;
                break;
            }
            default:
                break;
            }
        }
    }

    memset(byte_102996E0, 0xFF, 0x680);
    byte_102996E0[1664] = -1;

    for (int i = 0; i < count; ++i)
    {
        char* block = byte_10296CEE + i * kBlockSize;
        void* ptr = *reinterpret_cast<void**>(block);
        if (ptr != nullptr)
        {
            sub_10056740(ptr);
            count = *dword_10299D64;
            *reinterpret_cast<void**>(block) = nullptr;
        }
    }

    *dword_100ADF88 = g->getValue<int>(0x295618);
    *dword_10299D64 = 0;
    sub_100592C0(byte_10295C60, writeIndex);
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1005C170_de()
{
    auto* const g = globals_;

    int* dword_100ADF88 = g->getPtr<int>(0xAFF88);
    int* dword_10299D64 = g->getPtr<int>(0x299D34);
    int* dword_10295C58 = g->getPtr<int>(0x295C28);
    char* byte_10295C5F = g->getPtr<char>(0x295C2B);
    char* byte_10295C60 = g->getPtr<char>(0x295C2C);
    char* byte_10296CEE = g->getPtr<char>(0x296CBE);
    char* byte_102996E0 = g->getPtr<char>(0x2996B0);
    int16_t* word_10296C63 = g->getPtr<int16_t>(0x296C33);
    char* byte_102990E0 = g->getPtr<char>(0x2990B0);
    int dword_10383CAC = g->getValue<int>(0x383C80);

    auto sub_10056740 = g->getFn<void(__cdecl)(void*)>(0x58C30);
    auto sub_100592C0 = g->getFn<void(__stdcall)(void*, size_t)>(0x5B8D0);
    auto sub_1005C0D0 = g->getFn<void(__cdecl)(char*, char*)>(0x5E710);

    int& randSeed = *g->getPtr<int>(0x295110);
    auto randNext = [&randSeed]() {
        randSeed = 0x41C64E6D * randSeed + 0x3039;
        return HIWORD(randSeed) & 0x7FFF;
        };

    int count = *dword_10299D64;

    char tempBuffer[128];
    memcpy(tempBuffer, &byte_102990E0[128 * dword_10383CAC], sizeof(tempBuffer));

    size_t writeIndex = 2;
    *(uint16_t*)byte_10295C60 = (uint16_t)randNext();
    *dword_10295C58 = 2;

    int16_t* currentWord = word_10296C63;
    constexpr size_t kBlockSize = 146;
    for (int i = 0; i < count; ++i, currentWord = currentWord + 73)
    {
        unsigned char flags = *((unsigned char*)currentWord - 3);
        // Condition when ordering unit to move
        if ((flags & 0x20) == 0)
        {
            int j = 0;
            bool skip = false;
            while (!*((unsigned char*)currentWord + j + 11))
            {
                if (++j >= 128)
                {
                    skip = true;
                    break;
                }
            }
            if (skip)
                continue;

            sub_1005C0D0(tempBuffer, (char*)currentWord + 11);

            writeIndex = *dword_10295C58;
            byte_10295C60[writeIndex++] = flags;
            if (flags & 0x40)
            {
                memcpy(&byte_10295C60[writeIndex], currentWord, 2 * sizeof(int16_t));
                writeIndex += 2 * sizeof(int16_t);
            }

            if ((char)flags < 0)
            {
                memcpy(&byte_10295C60[writeIndex], &currentWord[2], sizeof(int16_t));
                writeIndex += sizeof(int16_t);
            }

            count = *dword_10299D64;

            char lastChar = *((unsigned char*)currentWord + 6);
            byte_10295C60[writeIndex++] = lastChar;

            *dword_10295C58 = writeIndex;
        }
        else
        {
            switch (flags)
            {
            case 33:
            {
                char v10 = *((char*)currentWord + 6);
                byte_10295C60[writeIndex++] = 33;
                byte_10295C60[writeIndex++] = v10;
                *dword_10295C58 = writeIndex;

                if (v10 & 0x80)
                    byte_10295C60[writeIndex++] = *((char*)currentWord + 4);

                if (v10 & 0x40)
                {
                    memcpy(&byte_10295C60[writeIndex], currentWord, 2 * sizeof(int16_t));
                    writeIndex += 2 * sizeof(int16_t);
                }

                *dword_10295C58 = writeIndex;

                break;
            }
            case 34:
            {
                byte_10295C60[writeIndex++] = 34;

                byte_10295C60[writeIndex] = *((char*)currentWord + 6);
                *dword_10295C58 = ++writeIndex;
                break;
            }
            case 35:
            {
                // Case when saving game
                int v5 = *currentWord;
                byte_10295C60[writeIndex++] = 35;
                byte_10295C60[writeIndex++] = static_cast<char>(v5);
                *dword_10295C58 = writeIndex;
                if (v5 == 0)
                {
                    byte_10295C60[writeIndex] = *((char*)currentWord + 2);
                }
                else if (v5 == 2)
                {
                    char* src = *(char**)(byte_10296CEE + i * kBlockSize);
                    if (src)
                    {
                        for (int k = 0; k < 16; ++k)
                        {
                            byte_10295C5F[++writeIndex] = *src++;
                            *dword_10295C58 = writeIndex;
                        }
                        while (*src)
                        {
                            byte_10295C60[writeIndex++] = *src++;
                            *dword_10295C58 = writeIndex;
                        }

                        byte_10295C60[writeIndex] = *src;
                    }
                }
                *dword_10295C58 = ++writeIndex;
                break;
            }
            default:
                break;
            }
        }
    }

    memset(byte_102996E0, 0xFF, 0x680);
    byte_102996E0[1664] = -1;

    for (int i = 0; i < count; ++i)
    {
        char* block = byte_10296CEE + i * kBlockSize;
        void* ptr = *reinterpret_cast<void**>(block);
        if (ptr != nullptr)
        {
            sub_10056740(ptr);
            count = *dword_10299D64;
            *reinterpret_cast<void**>(block) = nullptr;
        }
    }

    *dword_100ADF88 = g->getValue<int>(0x2955E8);
    *dword_10299D64 = 0;
    sub_100592C0(byte_10295C60, writeIndex);
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1005C170_fr()
{
    auto* const g = globals_;

    int* dword_100ADF88 = g->getPtr<int>(0xB1F88);
    int* dword_10299D64 = g->getPtr<int>(0x29DD54);
    int* dword_10295C58 = g->getPtr<int>(0x299C48);
    char* byte_10295C5F = g->getPtr<char>(0x299C4B);
    char* byte_10295C60 = g->getPtr<char>(0x299C4C);
    char* byte_10296CEE = g->getPtr<char>(0x29ACDE);
    char* byte_102996E0 = g->getPtr<char>(0x29D6D0);
    int16_t* word_10296C63 = g->getPtr<int16_t>(0x29AC53);
    char* byte_102990E0 = g->getPtr<char>(0x29D0D0);
    int dword_10383CAC = g->getValue<int>(0x387CA0);

    auto sub_10056740 = g->getFn<void(__cdecl)(void*)>(0x58BE0);
    auto sub_100592C0 = g->getFn<void(__stdcall)(void*, size_t)>(0x5B880);
    auto sub_1005C0D0 = g->getFn<void(__cdecl)(char*, char*)>(0x5E770);

    int& randSeed = *g->getPtr<int>(0x299130);
    auto randNext = [&randSeed]() {
        randSeed = 0x41C64E6D * randSeed + 0x3039;
        return HIWORD(randSeed) & 0x7FFF;
        };

    int count = *dword_10299D64;

    char tempBuffer[128];
    memcpy(tempBuffer, &byte_102990E0[128 * dword_10383CAC], sizeof(tempBuffer));

    size_t writeIndex = 2;
    *(uint16_t*)byte_10295C60 = (uint16_t)randNext();
    *dword_10295C58 = 2;

    int16_t* currentWord = word_10296C63;
    constexpr size_t kBlockSize = 146;
    for (int i = 0; i < count; ++i, currentWord = currentWord + 73)
    {
        unsigned char flags = *((unsigned char*)currentWord - 3);
        // Condition when ordering unit to move
        if ((flags & 0x20) == 0)
        {
            int j = 0;
            bool skip = false;
            while (!*((unsigned char*)currentWord + j + 11))
            {
                if (++j >= 128)
                {
                    skip = true;
                    break;
                }
            }
            if (skip)
                continue;

            sub_1005C0D0(tempBuffer, (char*)currentWord + 11);

            writeIndex = *dword_10295C58;
            byte_10295C60[writeIndex++] = flags;
            if (flags & 0x40)
            {
                memcpy(&byte_10295C60[writeIndex], currentWord, 2 * sizeof(int16_t));
                writeIndex += 2 * sizeof(int16_t);
            }

            if ((char)flags < 0)
            {
                memcpy(&byte_10295C60[writeIndex], &currentWord[2], sizeof(int16_t));
                writeIndex += sizeof(int16_t);
            }

            count = *dword_10299D64;

            char lastChar = *((unsigned char*)currentWord + 6);
            byte_10295C60[writeIndex++] = lastChar;

            *dword_10295C58 = writeIndex;
        }
        else
        {
            switch (flags)
            {
            case 33:
            {
                char v10 = *((char*)currentWord + 6);
                byte_10295C60[writeIndex++] = 33;
                byte_10295C60[writeIndex++] = v10;
                *dword_10295C58 = writeIndex;

                if (v10 & 0x80)
                    byte_10295C60[writeIndex++] = *((char*)currentWord + 4);

                if (v10 & 0x40)
                {
                    memcpy(&byte_10295C60[writeIndex], currentWord, 2 * sizeof(int16_t));
                    writeIndex += 2 * sizeof(int16_t);
                }

                *dword_10295C58 = writeIndex;

                break;
            }
            case 34:
            {
                byte_10295C60[writeIndex++] = 34;

                byte_10295C60[writeIndex] = *((char*)currentWord + 6);
                *dword_10295C58 = ++writeIndex;
                break;
            }
            case 35:
            {
                // Case when saving game
                int v5 = *currentWord;
                byte_10295C60[writeIndex++] = 35;
                byte_10295C60[writeIndex++] = static_cast<char>(v5);
                *dword_10295C58 = writeIndex;
                if (v5 == 0)
                {
                    byte_10295C60[writeIndex] = *((char*)currentWord + 2);
                }
                else if (v5 == 2)
                {
                    char* src = *(char**)(byte_10296CEE + i * kBlockSize);
                    if (src)
                    {
                        for (int k = 0; k < 16; ++k)
                        {
                            byte_10295C5F[++writeIndex] = *src++;
                            *dword_10295C58 = writeIndex;
                        }
                        while (*src)
                        {
                            byte_10295C60[writeIndex++] = *src++;
                            *dword_10295C58 = writeIndex;
                        }

                        byte_10295C60[writeIndex] = *src;
                    }
                }
                *dword_10295C58 = ++writeIndex;
                break;
            }
            default:
                break;
            }
        }
    }

    memset(byte_102996E0, 0xFF, 0x680);
    byte_102996E0[1664] = -1;

    for (int i = 0; i < count; ++i)
    {
        char* block = byte_10296CEE + i * kBlockSize;
        void* ptr = *reinterpret_cast<void**>(block);
        if (ptr != nullptr)
        {
            sub_10056740(ptr);
            count = *dword_10299D64;
            *reinterpret_cast<void**>(block) = nullptr;
        }
    }

    *dword_100ADF88 = g->getValue<int>(0x299608);
    *dword_10299D64 = 0;
    sub_100592C0(byte_10295C60, writeIndex);
}


void GameDllHooks::drawDecorUiElements(const DrawDecorUiElementData& data)
{
    // Zoomed, LiveZoom draws the decor on the screen at its size, not into the map picture.
    const bool zoomed = LiveZoom::IsActive();

    for (UIRenderElement* uiObj = zoomed ? nullptr : data.uiRenderElem; uiObj; uiObj = uiObj->prev)
    {
        if (GetUIFilter().shouldIgnoreDecor(uiObj->type))
            continue;
        using Fn = void(__thiscall*)(UIRenderElement*);
        Fn fn = reinterpret_cast<Fn>(uiObj->vtable[1]);
        fn(uiObj);
    }

    auto sub_1006AEA0 = data.blendMainWithWarFog;
    auto sub_100564F0 = data.getFirstDecorUi;
    auto sub_10056530 = data.getNextDecorUi;

    // The map under the cursor into what it keeps, in screen coordinates. Zoomed, the cursor
    // keeps the frame as drawn instead.
    if (!zoomed)
        sub_1006AEA0();


    GameData2 gd{};
    gd.x = 0;
    gd.y = 0;
    gd.maxX = 0x7FFFFFFF;
    gd.maxY = 0x7FFFFFFF;
    gd.mask = 16;
    gd.maskValue = 32;


    ModuleStateBase* const cadPtr = reinterpret_cast<ModuleStateBase*>(data.cadPtr - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites)));
    uintptr_t off1, off2;
    if (cadPtr->pad.bits.isLong)
    {
        off1 = 0xAA3C;
        off2 = 0xAA40;
    }
    else
    {
        off1 = 0xAA38;
        off2 = 0xAA3C;
    }

    auto cad_2B90 = *reinterpret_cast<void(__cdecl**)(int, int, int, int)>(data.cadPtr + off1);
    auto cad_2A90 = *reinterpret_cast<void(__cdecl**)(int, int, int, int)>(data.cadPtr + off2);

    int* div16Ptr = data.closedAreaGameDataArray;
    const bool redirected = LiveZoom::BeginWorld();
    bool copied = false;
    if (sub_100564F0(div16Ptr, &gd))
    {
        copied = true;
        do
        {
            if (gd.cellMask == 16)
                cad_2B90(gd.alignX, gd.alignY, gd.allowX, gd.allowY);
            else
                cad_2A90(gd.alignX, gd.alignY, gd.allowX - gd.alignX + 1, gd.allowY - gd.alignY + 1);

            if (redirected)
                LiveZoom::NoteCopy(gd.alignX, gd.alignY, gd.allowX, gd.allowY);
        } while (sub_10056530(div16Ptr, &gd));
    }

    // Zoomed out, the map grid covers the buffers, larger than the screen.
    const int x1 = std::min((std::max(data.surfaceWidth, Ring::width_) - 1) >> 4, *div16Ptr - 1);
    const int y1 = std::min((std::max(data.surfaceHeight, Ring::height_) - 1) >> 3, * (div16Ptr + 1) - 1);

    for (int row = 0; row <= y1; ++row)
    {
        uint8_t* line = reinterpret_cast<uint8_t*>(div16Ptr + 2) + kRowStrideByteSize * row;
        for (int j = 0; j <= x1; ++j)
        {
            uint8_t val = line[j];
            if (val & 0x40)
                line[j] = (val & 0xBF) | 0x18;
        }
    }

    if (redirected)
        LiveZoom::EndWorld(copied);
}


void __declspec(noinline) __stdcall  GameDllHooks::sub_1006AEA0()
{
    auto* const g = globals_;

    auto sub_10071290 = g->getFn<int(__cdecl)(int*)>(0x71290);
    auto sub_100564F0 = g->getFn<int(__thiscall)(int*, GameData2*)>(0x564F0);
    auto sub_10056530 = g->getFn<int(__thiscall)(int*, GameData2*)>(0x56530);
    auto sub_10071310 = g->getFn<void(__cdecl)(int*)>(0x71310);
    auto sub_10055E00 = g->getFn<void(__thiscall)(int*, int, int, int, int, int)>(0x55E00);
    auto sub_1006B070 = g->getFn<void(__thiscall)(int*, int*)>(0x6B070);

    int v13[4];

    if (!sub_10071290(v13))
        return;

    int x, y, maxX, maxY;
    x = v13[0] & 0xFFFFFFF0;
    y = v13[1] & 0xFFFFFFF8;
    maxX = (v13[2] & 0xFFFFFFF0) + 15;
    maxY = (v13[3] & 0xFFFFFFF8) + 7;

    bool isNegative = v13[0] < 0;
    v13[0] = x;
    v13[1] = y;
    v13[2] = maxX;
    v13[3] = maxY;

    if (isNegative)
        x = v13[0] = 0;
    if (y < 0)
        y = v13[1] = 0;

    maxX = std::min(maxX, g->getValue<int>(0x34FF10) - 1);
    v13[2] = maxX;
    maxY = std::min(maxY, g->getValue<int>(0x34FF0C) - 1);
    v13[3] = maxY;

    GameData2 gd{};
    gd.x = x >> 4;
    gd.y = y >> 3;
    gd.maxX = (x >> 4) + ((maxX - x + 1) >> 4);
    gd.maxY = (y >> 3) + ((maxY - y + 1) >> 3);
    gd.mask = 16;
    gd.maskValue = 32;

    int* div16Ptr = g->getPtr<int>(0x351728);
    uintptr_t cadObj = g->getValue<uintptr_t>(0x384474);
    auto cad_2FB0 = *reinterpret_cast<void(__cdecl**)(int, int, int, int)>(cadObj + 0xA9E8);

    if (sub_100564F0(div16Ptr, &gd))
    {
        do
        {
            if (gd.cellMask == 16)
                cad_2FB0(gd.alignX, gd.alignY, gd.allowX, gd.allowY);

            sub_10071310(&gd.alignX);
            sub_10055E00(div16Ptr, 128, gd.alignX, gd.alignY, gd.allowX, gd.allowY);
        } while (sub_10056530(div16Ptr, &gd));
    }

    int v14[4];
    sub_1006B070(v14, v13);

    int x0 = v14[0] >> 4;
    int x1 = v14[2] >> 4;
    int y0 = v14[1] >> 3;
    int y1 = v14[3] >> 3;

    x0 = std::max(x0, 0);
    y0 = std::max(y0, 0);

    x1 = std::min(x1, *div16Ptr - 1);
    y1 = std::min(y1, *(div16Ptr + 1) - 1);    // 0x35172C

    for (int row = y0; row <= y1; ++row)
    {
        uint8_t* line = reinterpret_cast<uint8_t*>(div16Ptr + 2) + kRowStrideByteSize * row; // 0x351730
        for (int j = x0; j <= x1; ++j)
        {
            uint8_t val = line[j];
            if (static_cast<int8_t>(val) < 0)
                line[j] = (val & 0x5D) | 0x22;
        }
    }
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1006AEA0_hd()
{
    auto* const g = globals_;

    auto sub_10071290 = g->getFn<int(__cdecl)(int*)>(0x71290);
    auto sub_100564F0 = g->getFn<int(__thiscall)(int*, GameData2*)>(0x564F0);
    auto sub_10056530 = g->getFn<int(__thiscall)(int*, GameData2*)>(0x56530);
    auto sub_10071310 = g->getFn<void(__cdecl)(int*)>(0x71310);
    auto sub_10055E00 = g->getFn<void(__thiscall)(int*, int, int, int, int, int)>(0x55E00);
    auto sub_1006B070 = g->getFn<void(__thiscall)(int*, int*)>(0x6B070);

    int v13[4];

    if (!sub_10071290(v13))
        return;

    int x, y, maxX, maxY;
    x = v13[0] & 0xFFFFFFF0;
    y = v13[1] & 0xFFFFFFF8;
    maxX = (v13[2] & 0xFFFFFFF0) + 15;
    maxY = (v13[3] & 0xFFFFFFF8) + 7;

    bool isNegative = v13[0] < 0;
    v13[0] = x;
    v13[1] = y;
    v13[2] = maxX;
    v13[3] = maxY;

    if (isNegative)
        x = v13[0] = 0;
    if (y < 0)
        y = v13[1] = 0;

    maxX = std::min(maxX, g->getValue<int>(0x34FF10) - 1);
    v13[2] = maxX;
    maxY = std::min(maxY, g->getValue<int>(0x34FF0C) - 1);
    v13[3] = maxY;

    GameData2 gd{};
    gd.x = x >> 4;
    gd.y = y >> 3;
    gd.maxX = (x >> 4) + ((maxX - x + 1) >> 4);
    gd.maxY = (y >> 3) + ((maxY - y + 1) >> 3);
    gd.mask = 16;
    gd.maskValue = 32;

    int* div16Ptr = g->getPtr<int>(0x3AD000);
    uintptr_t cadObj = g->getValue<uintptr_t>(0x384474);
    auto cad_2FB0 = *reinterpret_cast<void(__cdecl**)(int, int, int, int)>(cadObj + 0xA9E8);

    if (sub_100564F0(div16Ptr, &gd))
    {
        do
        {
            if (gd.cellMask == 16)
                cad_2FB0(gd.alignX, gd.alignY, gd.allowX, gd.allowY);

            sub_10071310(&gd.alignX);
            sub_10055E00(div16Ptr, 128, gd.alignX, gd.alignY, gd.allowX, gd.allowY);
        } while (sub_10056530(div16Ptr, &gd));
    }

    int v14[4];
    sub_1006B070(v14, v13);

    int x0 = v14[0] >> 4;
    int x1 = v14[2] >> 4;
    int y0 = v14[1] >> 3;
    int y1 = v14[3] >> 3;

    x0 = std::max(x0, 0);
    y0 = std::max(y0, 0);

    x1 = std::min(x1, *div16Ptr - 1);
    y1 = std::min(y1, *(div16Ptr + 1) - 1);    // 0x35172C

    for (int row = y0; row <= y1; ++row)
    {
        uint8_t* line = reinterpret_cast<uint8_t*>(div16Ptr + 2) + kRowStrideByteSize * row; // 0x351730
        for (int j = x0; j <= x1; ++j)
        {
            uint8_t val = line[j];
            if (static_cast<int8_t>(val) < 0)
                line[j] = (val & 0x5D) | 0x22;
        }
    }
}

void __declspec(noinline) __cdecl    GameDllHooks::sub_1006B1C0(char mask, int* a2)
{
    auto* const g = globals_;

    auto sub_10055E00 = g->getFn<void(__thiscall)(int*, int, int, int, int, int)>(0x55E00);
    auto sub_1006B550 = g->getFn<int* (__cdecl)(int)>(0x6B550);
    auto sub_10055F40 = g->getFn<void(__thiscall)(int*, int, int, int, int, int)>(0x55F40);
    auto sub_1006B070 = g->getFn<void(__thiscall)(int*, int*)>(0x6B070);

    int* div16Ptr = g->getPtr<int>(0x351728);

    sub_10055E00(div16Ptr, 128, a2[0], a2[1], a2[2], a2[3]);

    int* node = sub_1006B550(g->getValue<int>(0x37E948));
    while (node)
    {
        sub_10055F40(div16Ptr, 128, node[3], node[4], node[5], node[6]);
        node = reinterpret_cast<int*>(node[1]);
    }

    int v11[4];
    sub_1006B070(v11, a2);

    int x0 = v11[0] >> 4;
    int x1 = v11[2] >> 4;
    int y0 = v11[1] >> 3;
    int y1 = v11[3] >> 3;

    x0 = std::max(x0, 0);
    y0 = std::max(y0, 0);

    x1 = std::min(x1, *div16Ptr - 1);
    y1 = std::min(y1, *(div16Ptr + 1) - 1);

    for (int row = y0; row <= y1; ++row)
    {
        uint8_t* line = reinterpret_cast<uint8_t*>(div16Ptr + 2) + kRowStrideByteSize * row; // 0x351730
        for (int j = x0; j <= x1; ++j)
        {
            uint8_t val = line[j];
            if (static_cast<int8_t>(val) < 0)
                line[j] = (val & 0x7F) | mask;
        }
    }
}

void __declspec(noinline) __cdecl    GameDllHooks::sub_1006B1C0_hd(char mask, int* a2)
{
    auto* const g = globals_;

    auto sub_10055E00 = g->getFn<void(__thiscall)(int*, int, int, int, int, int)>(0x55E00);
    auto sub_1006B550 = g->getFn<int* (__cdecl)(int)>(0x6B550);
    auto sub_10055F40 = g->getFn<void(__thiscall)(int*, int, int, int, int, int)>(0x55F40);
    auto sub_1006B070 = g->getFn<void(__thiscall)(int*, int*)>(0x6B070);

    int* div16Ptr = g->getPtr<int>(0x3AD000);

    sub_10055E00(div16Ptr, 128, a2[0], a2[1], a2[2], a2[3]);

    int* node = sub_1006B550(g->getValue<int>(0x37E948));
    while (node)
    {
        sub_10055F40(div16Ptr, 128, node[3], node[4], node[5], node[6]);
        node = reinterpret_cast<int*>(node[1]);
    }

    int v11[4];
    sub_1006B070(v11, a2);

    int x0 = v11[0] >> 4;
    int x1 = v11[2] >> 4;
    int y0 = v11[1] >> 3;
    int y1 = v11[3] >> 3;

    x0 = std::max(x0, 0);
    y0 = std::max(y0, 0);

    x1 = std::min(x1, *div16Ptr - 1);
    y1 = std::min(y1, *(div16Ptr + 1) - 1);

    for (int row = y0; row <= y1; ++row)
    {
        uint8_t* line = reinterpret_cast<uint8_t*>(div16Ptr + 2) + kRowStrideByteSize * row; // 0x351730
        for (int j = x0; j <= x1; ++j)
        {
            uint8_t val = line[j];
            if (static_cast<int8_t>(val) < 0)
                line[j] = (val & 0x7F) | mask;
        }
    }
}

char __declspec(noinline) __cdecl    GameDllHooks::sub_1006B2C0(char mask, int* a2, int a3)
{
    auto* const g = globals_;

    auto sub_10055E00 = g->getFn<void(__thiscall)(int*, int, int, int, int, int)>(0x55E00);
    auto sub_1006B550 = g->getFn<int* (__cdecl)(int)>(0x6B550);
    auto sub_10055F40 = g->getFn<void(__thiscall)(int*, int, int, int, int, int)>(0x55F40);
    auto sub_1006B070 = g->getFn<void(__thiscall)(int*, int*)>(0x6B070);

    int* div16Ptr = g->getPtr<int>(0x34FF20);

    sub_10055E00(div16Ptr, 128, a2[0], a2[1], a2[2], a2[3]);

    int* node = sub_1006B550(a3);
    while (node)
    {
        sub_10055F40(div16Ptr, 128, node[3], node[4], node[5], node[6]);
        node = reinterpret_cast<int*>(node[1]);
    }

    int v12[4];
    sub_1006B070(v12, a2);

    int x0 = v12[0] >> 4;
    int x1 = v12[2] >> 4;
    int y0 = v12[1] >> 3;
    int y1 = v12[3] >> 3;

    x0 = std::max(x0, 0);
    y0 = std::max(y0, 0);

    x1 = std::min(x1, *div16Ptr - 1);
    y1 = std::min(y1, *(div16Ptr + 1) - 1);

    uint8_t val = static_cast<uint8_t>(y1);
    for (int row = y0; row <= y1; ++row)
    {
        uint8_t* line = reinterpret_cast<uint8_t*>(div16Ptr + 2) + kRowStrideByteSize * row; // 0x34FF28
        for (int j = x0; j <= x1; ++j)
        {
            val = line[j];
            if (static_cast<int8_t>(val) < 0)
            {
                val = (val & 0x7F) | mask;
                line[j] = val;
            }
        }
    }

    return val;
}

char __declspec(noinline) __cdecl    GameDllHooks::sub_1006B2C0_hd(char mask, int* a2, int a3)
{
    auto* const g = globals_;

    auto sub_10055E00 = g->getFn<void(__thiscall)(int*, int, int, int, int, int)>(0x55E00);
    auto sub_1006B550 = g->getFn<int* (__cdecl)(int)>(0x6B550);
    auto sub_10055F40 = g->getFn<void(__thiscall)(int*, int, int, int, int, int)>(0x55F40);
    auto sub_1006B070 = g->getFn<void(__thiscall)(int*, int*)>(0x6B070);

    int* div16Ptr = g->getPtr<int>(0x3A8000);

    sub_10055E00(div16Ptr, 128, a2[0], a2[1], a2[2], a2[3]);

    int* node = sub_1006B550(a3);
    while (node)
    {
        sub_10055F40(div16Ptr, 128, node[3], node[4], node[5], node[6]);
        node = reinterpret_cast<int*>(node[1]);
    }

    int v12[4];
    sub_1006B070(v12, a2);

    int x0 = v12[0] >> 4;
    int x1 = v12[2] >> 4;
    int y0 = v12[1] >> 3;
    int y1 = v12[3] >> 3;

    x0 = std::max(x0, 0);
    y0 = std::max(y0, 0);

    x1 = std::min(x1, *div16Ptr - 1);
    y1 = std::min(y1, *(div16Ptr + 1) - 1);

    uint8_t val = static_cast<uint8_t>(y1);
    for (int row = y0; row <= y1; ++row)
    {
        uint8_t* line = reinterpret_cast<uint8_t*>(div16Ptr + 2) + kRowStrideByteSize * row; // 0x34FF28
        for (int j = x0; j <= x1; ++j)
        {
            val = line[j];
            if (static_cast<int8_t>(val) < 0)
            {
                val = (val & 0x7F) | mask;
                line[j] = val;
            }
        }
    }

    return val;
}

void __declspec(noinline) __fastcall GameDllHooks::sub_1006CC60(GameData3* self)
{
    if (!self->param_00)
        return;

    auto* const g = globals_;

    int* g_1037EFE0 = g->getValue<int*>(0x37EFE0);   // get value at 0x37EFE0 as int*
    int16_t* srcRect = reinterpret_cast<int16_t*>(g_1037EFE0[1]);
    if (!srcRect)    // self is always not nullptr
        return;

    Rect dstRect;
    dstRect.x = srcRect[0];
    dstRect.y = srcRect[1];
    dstRect.width = srcRect[2] + srcRect[0] - 1;
    const int y2 = srcRect[3] + srcRect[1] - 1;

    const int verticalOffset = g->getValue<int>(0x34FF0C) - y2 + dstRect.y - 1;
    dstRect.y += verticalOffset;
    dstRect.height = y2 + verticalOffset;

    auto funcArray = reinterpret_cast<void(__thiscall**)(GameData3*, int, Rect*, int, int, uint32_t)>(self->param_00);
    auto func19 = funcArray[19];
    func19(self, 0x50414E4C, &dstRect, 10, -1, 0);

    int* g_10353030 = g->getPtr<int>(0x353030);
    int* g_1037EDE0 = g->getPtr<int>(0x37EDE0);
    int* g_10295434 = g->getValue<int*>(0x295434);

    auto sub_10071850 = g->getFn<void(__thiscall)(GameData3*, int)>(0x71850);
    auto sub_1006BC50 = g->getFn<void(__thiscall)(int*, GameData3*, int, int)>(0x6BC50);
    auto sub_10072980 = g->getFn<void(__thiscall)(GameData3*, int*, int, int, int)>(0x72980);
    auto sub_100718D0 = g->getFn<GameData4 * (__thiscall)(GameData3*, int, int, int, int, int*, int, int*, int*, int)>(0x718D0);
    auto sub_10071FD0 = g->getFn<void(__thiscall)(uint32_t*, uint32_t, uint32_t, uint16_t*, int*)>(0x71FD0);
    auto sub_1006B410 = g->getFn<void(__cdecl)(uint32_t*, int)>(0x6B410);

    sub_10071850(self, *g_1037EFE0);
    sub_1006BC50(g_10353030, self, self->param_60[40], self->param_60[41]);
    sub_10072980(self, g_10353030, 20, 100, 0);
    GameData4* gd4 = sub_100718D0(self, 2, 1, 2, 2, &g_1037EFE0[17], g_1037EFE0[17], g_1037EDE0, g_10295434, 24);
    gd4->param_0D = 10; // if gd4 was not allocated, it will crash in this or another function

    sub_10071FD0(&self->param_64, self->param_0C, self->param_10, reinterpret_cast<uint16_t*>(g_1037EFE0[2]), g_1037EDE0);
    sub_10071FD0(&self->param_94, self->param_0C, self->param_10, reinterpret_cast<uint16_t*>(g_1037EFE0[3]), g_1037EDE0);
    sub_1006B410(&self->param_64, 11);
    sub_1006B410(&self->param_94, 12);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_1006CC60_de(GameData3* self)
{
    if (!self->param_00)
        return;

    auto* const g = globals_;

    int* g_1037EFE0 = g->getValue<int*>(0x37EFA0);   // get value at 0x37EFE0 as int*
    int16_t* srcRect = reinterpret_cast<int16_t*>(g_1037EFE0[1]);
    if (!srcRect)    // self is always not nullptr
        return;

    Rect dstRect;
    dstRect.x = srcRect[0];
    dstRect.y = srcRect[1];
    dstRect.width = srcRect[2] + srcRect[0] - 1;
    const int y2 = srcRect[3] + srcRect[1] - 1;

    const int verticalOffset = g->getValue<int>(0x34FEC4) - y2 + dstRect.y - 1;
    dstRect.y += verticalOffset;
    dstRect.height = y2 + verticalOffset;

    auto funcArray = reinterpret_cast<void(__thiscall**)(GameData3*, int, Rect*, int, int, uint32_t)>(self->param_00);
    auto func19 = funcArray[19];
    func19(self, 0x50414E4C, &dstRect, 10, -1, 0);

    int* g_10353030 = g->getPtr<int>(0x352FE8);
    int* g_1037EDE0 = g->getPtr<int>(0x37EDA0);
    int* g_10295434 = g->getValue<int*>(0x295404);

    auto sub_10071850 = g->getFn<void(__thiscall)(GameData3*, int)>(0x74450);
    auto sub_1006BC50 = g->getFn<void(__thiscall)(int*, GameData3*, int, int)>(0x6E540);
    auto sub_10072980 = g->getFn<void(__thiscall)(GameData3*, int*, int, int, int)>(0x75560);
    auto sub_100718D0 = g->getFn<GameData4 * (__thiscall)(GameData3*, int, int, int, int, int*, int, int*, int*, int)>(0x744D0);
    auto sub_10071FD0 = g->getFn<void(__thiscall)(uint32_t*, uint32_t, uint32_t, uint16_t*, int*)>(0x74BB0);
    auto sub_1006B410 = g->getFn<void(__cdecl)(uint32_t*, int)>(0x6DD10);

    sub_10071850(self, *g_1037EFE0);
    sub_1006BC50(g_10353030, self, self->param_60[40], self->param_60[41]);
    sub_10072980(self, g_10353030, 20, 100, 0);
    GameData4* gd4 = sub_100718D0(self, 2, 1, 2, 2, &g_1037EFE0[17], g_1037EFE0[17], g_1037EDE0, g_10295434, 24);
    gd4->param_0D = 10; // if gd4 was not allocated, it will crash in this or another function

    sub_10071FD0(&self->param_64, self->param_0C, self->param_10, reinterpret_cast<uint16_t*>(g_1037EFE0[2]), g_1037EDE0);
    sub_10071FD0(&self->param_94, self->param_0C, self->param_10, reinterpret_cast<uint16_t*>(g_1037EFE0[3]), g_1037EDE0);
    sub_1006B410(&self->param_64, 11);
    sub_1006B410(&self->param_94, 12);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_1006CC60_fr(GameData3* self)
{
    if (!self->param_00)
        return;

    auto* const g = globals_;

    int* g_1037EFE0 = g->getValue<int*>(0x382FC0);   // get value at 0x37EFE0 as int*
    int16_t* srcRect = reinterpret_cast<int16_t*>(g_1037EFE0[1]);
    if (!srcRect)    // self is always not nullptr
        return;

    Rect dstRect;
    dstRect.x = srcRect[0];
    dstRect.y = srcRect[1];
    dstRect.width = srcRect[2] + srcRect[0] - 1;
    const int y2 = srcRect[3] + srcRect[1] - 1;

    const int verticalOffset = g->getValue<int>(0x353EE4) - y2 + dstRect.y - 1;
    dstRect.y += verticalOffset;
    dstRect.height = y2 + verticalOffset;

    auto funcArray = reinterpret_cast<void(__thiscall**)(GameData3*, int, Rect*, int, int, uint32_t)>(self->param_00);
    auto func19 = funcArray[19];
    func19(self, 0x50414E4C, &dstRect, 10, -1, 0);

    int* g_10353030 = g->getPtr<int>(0x357008);
    int* g_1037EDE0 = g->getPtr<int>(0x382DC0);
    int* g_10295434 = g->getValue<int*>(0x299424);

    auto sub_10071850 = g->getFn<void(__thiscall)(GameData3*, int)>(0x74470);
    auto sub_1006BC50 = g->getFn<void(__thiscall)(int*, GameData3*, int, int)>(0x6E5C0);
    auto sub_10072980 = g->getFn<void(__thiscall)(GameData3*, int*, int, int, int)>(0x755A0);
    auto sub_100718D0 = g->getFn<GameData4 * (__thiscall)(GameData3*, int, int, int, int, int*, int, int*, int*, int)>(0x74500);
    auto sub_10071FD0 = g->getFn<void(__thiscall)(uint32_t*, uint32_t, uint32_t, uint16_t*, int*)>(0x74BE0);
    auto sub_1006B410 = g->getFn<void(__cdecl)(uint32_t*, int)>(0x6DD90);

    sub_10071850(self, *g_1037EFE0);
    sub_1006BC50(g_10353030, self, self->param_60[40], self->param_60[41]);
    sub_10072980(self, g_10353030, 20, 100, 0);
    GameData4* gd4 = sub_100718D0(self, 2, 1, 2, 2, &g_1037EFE0[17], g_1037EFE0[17], g_1037EDE0, g_10295434, 24);
    gd4->param_0D = 10; // if gd4 was not allocated, it will crash in this or another function

    sub_10071FD0(&self->param_64, self->param_0C, self->param_10, reinterpret_cast<uint16_t*>(g_1037EFE0[2]), g_1037EDE0);
    sub_10071FD0(&self->param_94, self->param_0C, self->param_10, reinterpret_cast<uint16_t*>(g_1037EFE0[3]), g_1037EDE0);
    sub_1006B410(&self->param_64, 11);
    sub_1006B410(&self->param_94, 12);
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1006D940()
{
    auto* const g = globals_;

    auto sub_1006AE80 = g->getFn<void(__thiscall)(int*, int, int, int, int)>(0x6AE80);
    auto sub_100562F0 = g->getFn<int(__thiscall)(int*, GameData*)>(0x562F0);
    auto sub_10056330 = g->getFn<int(__thiscall)(int*, GameData*)>(0x56330);
    auto sub_1006D2E0 = g->getFn<void()>(0x6D2E0);
    auto sub_1006D300 = g->getFn<void()>(0x6D300);
    auto sub_1006D4D0 = g->getFn<void()>(0x6D4D0);
    auto sub_10049EC0 = g->getFn<void(__cdecl)(int, int, int, int, void*)>(0x49EC0);
    auto sub_10049FF0 = g->getFn<void(__cdecl)(int, int, int, int, void*)>(0x49FF0);
    auto sub_1006D810 = g->getFn<int(__cdecl)(int, int, int, int)>(0x6D810);
    auto sub_1006D8D0 = g->getFn<int(__cdecl)(int, int, int, int)>(0x6D8D0);
    auto sub_1004DDC0 = g->getFn<void()>(0x4DDC0);


    ModuleStateLong* const cadPtr = reinterpret_cast<ModuleStateLong*>(g->getValue<uintptr_t>(0x384474) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites)));
    auto resetStencilSurface = cadPtr->actionsPostfix.resetStencilSurface;

    uint16_t paletteWord = g->getValue<uint16_t>(0x383EFE);

    uint32_t low = 0;
    low |= (cadPtr->actualRedMask & (static_cast<uint32_t>((paletteWord & 0xF800u) >> cadPtr->redOffset)));
    low |= (cadPtr->actualBlueMask & (static_cast<uint32_t>(((paletteWord & 0x001Fu) << 11) >> static_cast<uint8_t>(cadPtr->blueOffset))));
    low |= (cadPtr->actualGreenMask & (static_cast<uint32_t>(((paletteWord & 0x07E0u) << 5) >> static_cast<uint8_t>(cadPtr->greenOffset))));

    cadPtr->backSurfaceShadePixel = (low & 0xFFFFu) | ((low & 0xFFFFu) << 16);


    int v9[4];
    const int xRight = g->getValue<int>(0x37E91C);
    const int yBottom = g->getValue<int>(0x37E918);
    sub_1006AE80(v9, 0, 0, xRight - 1, yBottom - 1);

    int* const div16Ptr = g->getPtr<int>(0x351728);

    int x0 = v9[0] >> 4;
    int x1 = v9[2] >> 4;
    int y0 = v9[1] >> 3;
    int y1 = v9[3] >> 3;

    x0 = std::max(x0, 0);
    y0 = std::max(y0, 0);

    x1 = std::min(x1, *div16Ptr - 1);
    y1 = std::min(y1, *(div16Ptr + 1) - 1);


    for (int row = y0; row <= y1; ++row)
    {
        uint8_t* line = reinterpret_cast<uint8_t*>(div16Ptr + 2) + kRowStrideByteSize * row; // 0x351730
        for (int j = x0; j <= x1; ++j)
        {
            // Branchless form of: if (val & 1) val = (val & 0xFB) | 0x1A; (vectorizes)
            const uint8_t val = line[j];
            const uint8_t m = static_cast<uint8_t>(0u - (val & 1u));   // 0x00 or 0xFF
            const uint8_t hit = static_cast<uint8_t>((val & 0xFB) | 0x1A);
            line[j] = static_cast<uint8_t>((val & ~m) | (hit & m));
        }
    }


    GameData gd{};
    gd.x = 0;
    gd.y = 0;
    gd.maxX = 0x7FFFFFFF;
    gd.maxY = 0x7FFFFFFF;
    gd.mask = 1;
    gd.maskValue = static_cast<uint8_t>(-2);

    if (sub_100562F0(div16Ptr, &gd))
    {
        *g->getPtr<int>(0x37B16C) = g->getValue<int>(0x37E924);
        *g->getPtr<int>(0x37B174) = g->getValue<int>(0x37E924) + xRight - 1;
        *g->getPtr<int>(0x37B170) = g->getValue<int>(0x37E920);
        *g->getPtr<int>(0x37B178) = g->getValue<int>(0x37E920) + yBottom - 1;

        sub_1004DDC0();
        sub_1006D2E0();

        do
        {
            cadPtr->windowRect.x = gd.alignX;
            cadPtr->windowRect.y = gd.alignY;
            cadPtr->windowRect.width = gd.allowX;
            cadPtr->windowRect.height = gd.allowY;

            resetStencilSurface();

            sub_10049EC0(
                gd.alignX + g->getValue<int>(0x37E924),
                gd.alignY + g->getValue<int>(0x37E920),
                g->getValue<int>(0x37E924) + gd.allowX,
                g->getValue<int>(0x37E920) + gd.allowY,
                sub_1006D810);

            sub_1006D300();

            sub_10049FF0(
                gd.alignX + g->getValue<int>(0x37E924),
                gd.alignY + g->getValue<int>(0x37E920),
                g->getValue<int>(0x37E924) + gd.allowX,
                g->getValue<int>(0x37E920) + gd.allowY,
                sub_1006D8D0);

            sub_1006D4D0();
        } while (sub_10056330(div16Ptr, &gd));
    }
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1006D940_hd()
{
    auto* const g = globals_;

    auto sub_1006AE80 = g->getFn<void(__thiscall)(int*, int, int, int, int)>(0x6AE80);
    auto sub_100562F0 = g->getFn<int(__thiscall)(int*, GameData*)>(0x562F0);
    auto sub_10056330 = g->getFn<int(__thiscall)(int*, GameData*)>(0x56330);
    auto sub_1006D2E0 = g->getFn<void()>(0x6D2E0);
    auto sub_1006D300 = g->getFn<void()>(0x6D300);
    auto sub_1006D4D0 = g->getFn<void()>(0x6D4D0);
    auto sub_10049EC0 = g->getFn<void(__cdecl)(int, int, int, int, void*)>(0x49EC0);
    auto sub_10049FF0 = g->getFn<void(__cdecl)(int, int, int, int, void*)>(0x49FF0);
    auto sub_1006D810 = g->getFn<int(__cdecl)(int, int, int, int)>(0x6D810);
    auto sub_1006D8D0 = g->getFn<int(__cdecl)(int, int, int, int)>(0x6D8D0);
    auto sub_1004DDC0 = g->getFn<void()>(0x4DDC0);


    ModuleStateLong* const cadPtr = reinterpret_cast<ModuleStateLong*>(g->getValue<uintptr_t>(0x384474) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites)));
    auto resetStencilSurface = cadPtr->actionsPostfix.resetStencilSurface;

    uint16_t paletteWord = g->getValue<uint16_t>(0x383EFE);

    uint32_t low = 0;
    low |= (cadPtr->actualRedMask & (static_cast<uint32_t>((paletteWord & 0xF800u) >> cadPtr->redOffset)));
    low |= (cadPtr->actualBlueMask & (static_cast<uint32_t>(((paletteWord & 0x001Fu) << 11) >> static_cast<uint8_t>(cadPtr->blueOffset))));
    low |= (cadPtr->actualGreenMask & (static_cast<uint32_t>(((paletteWord & 0x07E0u) << 5) >> static_cast<uint8_t>(cadPtr->greenOffset))));

    cadPtr->backSurfaceShadePixel = (low & 0xFFFFu) | ((low & 0xFFFFu) << 16);


    int v9[4];
    const int xRight = g->getValue<int>(0x37E91C);
    const int yBottom = g->getValue<int>(0x37E918);
    sub_1006AE80(v9, 0, 0, xRight - 1, yBottom - 1);

    int* const div16Ptr = g->getPtr<int>(0x3AD000);

    int x0 = v9[0] >> 4;
    int x1 = v9[2] >> 4;
    int y0 = v9[1] >> 3;
    int y1 = v9[3] >> 3;

    x0 = std::max(x0, 0);
    y0 = std::max(y0, 0);

    x1 = std::min(x1, *div16Ptr - 1);
    y1 = std::min(y1, *(div16Ptr + 1) - 1);


    for (int row = y0; row <= y1; ++row)
    {
        uint8_t* line = reinterpret_cast<uint8_t*>(div16Ptr + 2) + kRowStrideByteSize * row; // 0x351730
        for (int j = x0; j <= x1; ++j)
        {
            // Branchless form of: if (val & 1) val = (val & 0xFB) | 0x1A; (vectorizes)
            const uint8_t val = line[j];
            const uint8_t m = static_cast<uint8_t>(0u - (val & 1u));   // 0x00 or 0xFF
            const uint8_t hit = static_cast<uint8_t>((val & 0xFB) | 0x1A);
            line[j] = static_cast<uint8_t>((val & ~m) | (hit & m));
        }
    }


    GameData gd{};
    gd.x = 0;
    gd.y = 0;
    gd.maxX = 0x7FFFFFFF;
    gd.maxY = 0x7FFFFFFF;
    gd.mask = 1;
    gd.maskValue = static_cast<uint8_t>(-2);

    if (sub_100562F0(div16Ptr, &gd))
    {
        *g->getPtr<int>(0x37B16C) = g->getValue<int>(0x37E924);
        *g->getPtr<int>(0x37B174) = g->getValue<int>(0x37E924) + xRight - 1;
        *g->getPtr<int>(0x37B170) = g->getValue<int>(0x37E920);
        *g->getPtr<int>(0x37B178) = g->getValue<int>(0x37E920) + yBottom - 1;

        sub_1004DDC0();
        sub_1006D2E0();

        do
        {
            cadPtr->windowRect.x = gd.alignX;
            cadPtr->windowRect.y = gd.alignY;
            cadPtr->windowRect.width = gd.allowX;
            cadPtr->windowRect.height = gd.allowY;

            resetStencilSurface();

            sub_10049EC0(
                gd.alignX + g->getValue<int>(0x37E924),
                gd.alignY + g->getValue<int>(0x37E920),
                g->getValue<int>(0x37E924) + gd.allowX,
                g->getValue<int>(0x37E920) + gd.allowY,
                sub_1006D810);

            sub_1006D300();

            sub_10049FF0(
                gd.alignX + g->getValue<int>(0x37E924),
                gd.alignY + g->getValue<int>(0x37E920),
                g->getValue<int>(0x37E924) + gd.allowX,
                g->getValue<int>(0x37E920) + gd.allowY,
                sub_1006D8D0);

            sub_1006D4D0();
        } while (sub_10056330(div16Ptr, &gd));
    }
}

void __declspec(noinline) __fastcall GameDllHooks::sub_1006DC40(int* self, void* /*dummy*/, int a2, int a3, int a4, int a5, uint8_t a6, char a7, char a8)
{
    int v8 = a2 >> 4;
    int v9 = a4 >> 4;
    int v10 = a3 >> 3;
    int v11 = a5 >> 3;
    int* v13;

    if (a2 >> 4 < 0)
        v8 = 0;
    if (v10 < 0)
        v10 = 0;
    if (v9 >= self[0])
        v9 = self[0] - 1;
    if (v11 >= self[1])
        v11 = self[1] - 1;
    if (v10 <= v11)
    {
        v13 = &self[(v10 << (kRowStrideShift - 2)) + 2];
        int a2a = v11 - v10 + 1;
        do
        {
            for (int i = v8; i <= v9; ++i)
            {
                const uint8_t v15 = *((uint8_t*)v13 + i);
                if ((v15 & a6) != 0)
                    *((uint8_t*)v13 + i) = a8 | a7 & v15;
            }
            v13 += kRowStrideByteSize / sizeof(v13);
            --a2a;
        } while (a2a);
    }
}


void __declspec(noinline) __stdcall  GameDllHooks::sub_1006F120()
{
    auto* const g = globals_;

    FogDrawData data
    {
        g->getPtr<uint8_t>(0x1C13FE),
        g->getValue<int>(0xC14EC),
        g->getValue<int>(0xC14F0),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x384474) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),

        g->getValue<int>(0x37E920),
        g->getValue<int>(0x37E924),
        g->getValue<int>(0x37E91C),
        g->getValue<int>(0x37E918),

        g->getPtr<int>(0x351728),
        g->getValue<uint8_t>(0x383CB9),
        g->getPtr<uint8_t>(0x37C598)
    };

    drawFogOnWorld(data);
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1006F120_de()
{
    auto* const g = globals_;

    FogDrawData data
    {
        g->getPtr<uint8_t>(0x1C13C6),
        g->getValue<int>(0xC14B4),
        g->getValue<int>(0xC14B8),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x38446C) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),

        g->getValue<int>(0x37E8E0),
        g->getValue<int>(0x37E8E4),
        g->getValue<int>(0x37E8DC),
        g->getValue<int>(0x37E8D8),

        g->getPtr<int>(0x3516E0),
        g->getValue<uint8_t>(0x383C8D),
        g->getPtr<uint8_t>(0x37C554)
    };

    drawFogOnWorld(data);
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1006F120_fr()
{
    auto* const g = globals_;

    FogDrawData data
    {
        g->getPtr<uint8_t>(0x1C53E6),
        g->getValue<int>(0xC54D4),
        g->getValue<int>(0xC54D8),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x388598) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),

        g->getValue<int>(0x382900),
        g->getValue<int>(0x382904),
        g->getValue<int>(0x3828FC),
        g->getValue<int>(0x3828F8),

        g->getPtr<int>(0x355700),
        g->getValue<uint8_t>(0x387CAD),
        g->getPtr<uint8_t>(0x380574)
    };

    drawFogOnWorld(data);
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1006F120_hd_v1_2()
{
    auto* const g = globals_;

    FogDrawData data
    {
        g->getPtr<uint8_t>(0x1C13FE),
        g->getValue<int>(0xC14EC),
        g->getValue<int>(0xC14F0),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x384474) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),

        g->getValue<int>(0x37E920),
        g->getValue<int>(0x37E924),
        g->getValue<int>(0x37E91C),
        g->getValue<int>(0x37E918),

        g->getPtr<int>(0x3AD000),
        g->getValue<uint8_t>(0x383CB9),
        g->getPtr<uint8_t>(0x3B2002)
    };

    drawFogOnWorld(data);
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1006F120_v1_0_ru()
{
    auto* const g = globals_;

    FogDrawData data
    {
        g->getPtr<uint8_t>(0x1AEF4E),
        g->getValue<int>(0xAF03C),
        g->getValue<int>(0xAF040),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x370EE4) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),

        g->getValue<int>(0x36C020),
        g->getValue<int>(0x36C024),
        g->getValue<int>(0x36C01C),
        g->getValue<int>(0x36C018),

        g->getPtr<int>(0x33EE20),
        g->getValue<uint8_t>(0x37099D),
        g->getPtr<uint8_t>(0x369C94)
    };

    drawFogOnWorld(data);
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1006F120_v1_2_en()
{
    auto* const g = globals_;

    FogDrawData data
    {
        g->getPtr<uint8_t>(0x1C1436),
        g->getValue<int>(0xC1524),
        g->getValue<int>(0xC1528),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x3844FC) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),

        g->getValue<int>(0x37E978),
        g->getValue<int>(0x37E97C),
        g->getValue<int>(0x37E974),
        g->getValue<int>(0x37E970),

        g->getPtr<int>(0x351778),
        g->getValue<uint8_t>(0x383D1D),
        g->getPtr<uint8_t>(0x37C5EC)
    };

    drawFogOnWorld(data);
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1006F120_hd_v1_1()
{
    auto* const g = globals_;

    FogDrawData data
    {
        g->getPtr<uint8_t>(0x1AEF4E),
        g->getValue<int>(0xAF03C),
        g->getValue<int>(0xAF040),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x370EE4) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),

        g->getValue<int>(0x36C020),
        g->getValue<int>(0x36C024),
        g->getValue<int>(0x36C01C),
        g->getValue<int>(0x36C018),

        g->getPtr<int>(0x39A000),
        g->getValue<uint8_t>(0x37099D),
        g->getPtr<uint8_t>(0x39F002)
    };

    drawFogOnWorld(data);
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1006F120_v2_2()
{
    auto* const g = globals_;

    FogDrawData data
    {
        g->getPtr<uint8_t>(0x64219C),
        g->getValue<int>(0x142384),
        g->getValue<int>(0x142388),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x106F6E4) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),

        g->getValue<int>(0x106A130),
        g->getValue<int>(0x106A134),
        g->getValue<int>(0x106A12C),
        g->getValue<int>(0x106A128),

        g->getPtr<int>(0x103CF10),
        g->getValue<uint8_t>(0x106F069),
        g->getPtr<uint8_t>(0x1067DA4)
    };

    drawFogOnWorld_v2(data);
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1006F120_rw()
{
    auto* const g = globals_;

    FogDrawData data
    {
        g->getPtr<uint8_t>(0x6311B4),
        g->getValue<int>(0x13139C),
        g->getValue<int>(0x1313A0),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x10AEABC) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),

        g->getValue<int>(0x10A9508),
        g->getValue<int>(0x10A950C),
        g->getValue<int>(0x10A9504),
        g->getValue<int>(0x10A9500),

        g->getPtr<int>(0x107C2E8),
        g->getValue<uint8_t>(0x10AE441),
        g->getPtr<uint8_t>(0x10A717C)
    };

    drawFogOnWorld_v2(data);
}

// Draw-list record: +0 next (S16), +2 x, +4 y, +6 sort key, +8 owner, +C sprite, +10 palette.
// Returns the node in the draw list starting at `index` equal to `record` by the keys the game compares, or -1.
static int findDrawListRecord(const uint8_t* const nodes, int index, const uint8_t* const record)
{
    constexpr int kNodeCount = 8192;

    const auto key = [](const uint8_t* r) {
        return std::tuple{ *reinterpret_cast<const int16_t*>(r + 6), *reinterpret_cast<const int16_t*>(r + 4),
                           *reinterpret_cast<const int16_t*>(r + 2), *reinterpret_cast<const uint32_t*>(r + 0x0C) };
    };
    const auto wanted = key(record);

    for (int guard = 0; index >= 0 && index < kNodeCount && guard < kNodeCount; ++guard)
    {
        const uint8_t* const node = nodes + index * 20;
        const auto found = key(node);
        if (found == wanted)
            return index;
        if (found > wanted)     // sorted list
            return -1;
        index = *reinterpret_cast<const int16_t*>(node);
    }
    return -1;
}

int GameDllHooks::buildPlayerPalette(const PlayerPaletteAddresses& a, Pixel* const palette)
{
    constexpr S32 kPaletteSize = 0x100;
    constexpr S32 kPlayerRecordSize = 0xB5;

    auto* const g = globals_;
    std::copy_n(g->getPtr<Pixel>(a.userPalette), kPaletteSize, palette);

    const uint8_t* colour = g->getPtr<uint8_t>(a.playerColours);
    for (S32 i = 0; i < PlayerColours::kCount; ++i, colour += kPlayerRecordSize)
        std::memcpy(&palette[PlayerColours::kFirstSlot + i], colour, sizeof(Pixel));

    PlayerColours::keep(palette);
    return kPaletteSize * sizeof(Pixel);
}

// Objects re-register unchanged records while the view scrolls. The game checks for duplicates only in the
// pending list, so each one marked its whole sprite box dirty. Records already in the draw list are skipped.
int GameDllHooks::addDrawListRecord(const DrawListAddresses& a, const int layer, const uint8_t* const record)
{
    auto* const g = globals_;

    const auto* const sprite = *reinterpret_cast<const ImagePaletteSprite* const*>(record + 0x0C);
    const int recordX = *reinterpret_cast<const int16_t*>(record + 0x02);
    const int recordY = *reinterpret_cast<const int16_t*>(record + 0x04);

    const int x0 = recordX + sprite->x;
    const int y0 = recordY + sprite->y;
    const int x1 = recordX + sprite->x + sprite->width - 1;
    const int y1 = recordY + sprite->y + sprite->height - 1;

    const int* const screen = g->getPtr<int>(a.screenRect);
    const int scrollX = g->getValue<int>(a.scrollX);
    const int scrollY = g->getValue<int>(a.scrollY);
    if (x0 > screen[2] - scrollX || y0 > screen[3] - scrollY || x1 < screen[0] - scrollX || y1 < screen[1] - scrollY)
        return -1;

    if (layer >= 0 && layer < 8)
    {
        const int existing = findDrawListRecord(g->getPtr<uint8_t>(a.nodes), g->getPtr<int>(a.drawHeads)[layer], record);
        if (existing != -1)
            return existing;
    }

    const int index = g->getFn<int(__cdecl)(int, const uint8_t*)>(a.fnInsert)(layer, record);
    if (index != -1)
        sub_10055E00(g->getPtr<int>(a.dirtyGrid), nullptr, 1, x0, y0, x1, y1);

    return index;
}

void __declspec(noinline) __stdcall  GameDllHooks::sub_1006F120_bg()
{
    auto* const g = globals_;

    FogDrawData data
    {
        g->getPtr<uint8_t>(0x631364),
        g->getValue<int>(0x13154C),
        g->getValue<int>(0x131550),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x109EC6C) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),

        g->getValue<int>(0x10996B8),
        g->getValue<int>(0x10996BC),
        g->getValue<int>(0x10996B4),
        g->getValue<int>(0x10996B0),

        g->getPtr<int>(0x106C498),
        g->getValue<uint8_t>(0x109E5F1),
        g->getPtr<uint8_t>(0x109732C)
    };

    drawFogOnWorld_v2(data);
}


void __declspec(noinline) __cdecl GameDllHooks::sub_10099E01(void* mem)
{
    if (!mem)
        return;

    auto* const g = globals_;

    HANDLE hHeap = g->getValue<HANDLE>(0x3A7FD0);

    __try
    {
        const int dword_103A7FD4 = g->getValue<int>(0x3A7FD4);

        const auto _lock = g->getFn<void(__cdecl)(int)>(0x9C8F4);
        const auto _unlock = g->getFn<void(__cdecl)(int)>(0x9C955);
        const auto __sbh_find_block = g->getFn<void* (__cdecl)(void*)>(0x9D9C8);
        const auto __sbh_free_block = g->getFn<void(__cdecl)(void*, void*)>(0x9D9F3);
        const auto small_find = g->getFn<void* (__cdecl)(void*, uint32_t**, uint32_t*)>(0x9E723);
        const auto small_free = g->getFn<void(__cdecl)(uint32_t*, int, void*)>(0x9E77A);

        void* v1;
        uint32_t* a2;
        uint32_t a3;
        if (dword_103A7FD4 == 3)
        {
            _lock(9);
            v1 = __sbh_find_block(mem);
            if (v1)
                __sbh_free_block(v1, mem);
            _unlock(9);

            if (!v1 && is_valid_ptr(mem))
                HeapFree(hHeap, 0, mem);
        }
        else if (dword_103A7FD4 != 2)
        {
            HeapFree(hHeap, 0, mem);
        }
        else
        {
            _lock(9);
            v1 = small_find(mem, &a2, &a3);
            if (v1)
                small_free(a2, a3, v1);
            _unlock(9);

            if (!v1 && is_valid_ptr(mem))
                HeapFree(hHeap, 0, mem);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

void __declspec(noinline) __cdecl GameDllHooks::sub_10099E01_de(void* mem)
{
    if (!mem)
        return;

    auto* const g = globals_;

    HANDLE hHeap = g->getValue<HANDLE>(0x3A7FCC);

    __try
    {
        const auto _lock = g->getFn<void(__cdecl)(int)>(0x9F6C4);
        const auto _unlock = g->getFn<void(__cdecl)(int)>(0x9F725);
        const auto __sbh_find_block = g->getFn<void* (__cdecl)(void*)>(0xA05C5);
        const auto __sbh_free_block = g->getFn<void(__cdecl)(const void*, void*)>(0xA05F0);

        _lock(9);
        const void* v1 = __sbh_find_block(mem);
        if (v1)
        {
            __sbh_free_block(v1, mem);
            _unlock(9);
        }
        else
        {
            _unlock(9);
            if (is_valid_ptr(mem))
                HeapFree(hHeap, 0, mem);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

void __declspec(noinline) __cdecl GameDllHooks::sub_10099E01_fr(void* mem)
{
    if (!mem)
        return;

    auto* const g = globals_;

    HANDLE hHeap = g->getValue<HANDLE>(0x3BB0F0);

    __try
    {
        const int dword_103A7FD4 = g->getValue<int>(0x3BB0F4);

        const auto _lock = g->getFn<void(__cdecl)(int)>(0x9FFC4);
        const auto _unlock = g->getFn<void(__cdecl)(int)>(0xA0025);
        const auto __sbh_find_block = g->getFn<void* (__cdecl)(void*)>(0xA1098);
        const auto __sbh_free_block = g->getFn<void(__cdecl)(void*, void*)>(0xA10C3);
        const auto small_find = g->getFn<void* (__cdecl)(void*, uint32_t**, uint32_t*)>(0xA1DF3);
        const auto small_free = g->getFn<void(__cdecl)(uint32_t*, int, void*)>(0xA1E4A);

        void* v1;
        uint32_t* a2;
        uint32_t a3;
        if (dword_103A7FD4 == 3)
        {
            _lock(9);
            v1 = __sbh_find_block(mem);
            if (v1)
                __sbh_free_block(v1, mem);
            _unlock(9);

            if (!v1 && is_valid_ptr(mem))
                HeapFree(hHeap, 0, mem);
        }
        else if (dword_103A7FD4 != 2)
        {
            HeapFree(hHeap, 0, mem);
        }
        else
        {
            _lock(9);
            v1 = small_find(mem, &a2, &a3);
            if (v1)
                small_free(a2, a3, v1);
            _unlock(9);

            if (!v1 && is_valid_ptr(mem))
                HeapFree(hHeap, 0, mem);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

bool GameDllHooks::is_valid_ptr(void* p)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof(mbi)))
        return false;

    if (mbi.State != MEM_COMMIT)
        return false;

    if (!(mbi.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_EXECUTE_READWRITE)))
        return false;

    return true;
}


void __declspec(noinline) __fastcall GameDllHooks::sub_100AC870(UiStrategicMapElement* mapData)
{
    auto* const g = globals_;

    ReadStrategicMapData data
    {
        g->getFn<void(__thiscall)(HANDLE*)>(0xCBF50),
        g->getFn<bool(__thiscall)(HANDLE*, const char*, int)>(0xCC010),
        g->getFn<uint32_t(__thiscall)(HANDLE*)>(0xCC240),
        g->getFn<void(__thiscall)(HANDLE*, void*, uint32_t)>(0xCC150),
        g->getFn<void(__thiscall)(HANDLE*)>(0xCC130),
        g->getFn<void(__thiscall)(HANDLE*)>(0xCBF80),
        g->getPtr<char>(0xFC714),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x106F6E4) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),
        g->getPtr<void* (__cdecl)(size_t)>(0xD9409)
    };

    readStrategicMapFromFile(mapData, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_100A8AF0_v2_3(UiStrategicMapElement* mapData)
{
    auto* const g = globals_;

    ReadStrategicMapData data
    {
        g->getFn<void(__thiscall)(HANDLE*)>(0xC6320),
        g->getFn<bool(__thiscall)(HANDLE*, const char*, int)>(0xC63E0),
        g->getFn<uint32_t(__thiscall)(HANDLE*)>(0xC6610),
        g->getFn<void(__thiscall)(HANDLE*, void*, uint32_t)>(0xC6520),
        g->getFn<void(__thiscall)(HANDLE*)>(0xC6500),
        g->getFn<void(__thiscall)(HANDLE*)>(0xC6350),
        g->getPtr<char>(0xEC908),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x10AEABC) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),
        g->getPtr<void* (__cdecl)(size_t)>(0xD1829)
    };

    readStrategicMapFromFile(mapData, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_100A8AF0_v2_4(UiStrategicMapElement* mapData)
{
    auto* const g = globals_;

    ReadStrategicMapData data
    {
        g->getFn<void(__thiscall)(HANDLE*)>(0xC6330),
        g->getFn<bool(__thiscall)(HANDLE*, const char*, int)>(0xC63F0),
        g->getFn<uint32_t(__thiscall)(HANDLE*)>(0xC6620),
        g->getFn<void(__thiscall)(HANDLE*, void*, uint32_t)>(0xC6530),
        g->getFn<void(__thiscall)(HANDLE*)>(0xC6510),
        g->getFn<void(__thiscall)(HANDLE*)>(0xC6360),
        g->getPtr<char>(0xEC908),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x10AEABC) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),
        g->getPtr<void* (__cdecl)(size_t)>(0xD1839)
    };

    readStrategicMapFromFile(mapData, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_100A8AF0_bg(UiStrategicMapElement* mapData)
{
    auto* const g = globals_;

    ReadStrategicMapData data
    {
        g->getFn<void(__thiscall)(HANDLE*)>(0xC6180),
        g->getFn<bool(__thiscall)(HANDLE*, const char*, int)>(0xC6240),
        g->getFn<uint32_t(__thiscall)(HANDLE*)>(0xC6470),
        g->getFn<void(__thiscall)(HANDLE*, void*, uint32_t)>(0xC6380),
        g->getFn<void(__thiscall)(HANDLE*)>(0xC6360),
        g->getFn<void(__thiscall)(HANDLE*)>(0xC61B0),
        g->getPtr<char>(0xECB28),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x109EC6C) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites))),
        g->getPtr<void* (__cdecl)(size_t)>(0xD1689)
    };

    readStrategicMapFromFile(mapData, data);
}


void __declspec(noinline) __fastcall GameDllHooks::sub_100ACDE0(UiStrategicMapElement* mapData)
{
    auto* const g = globals_;

    FogOnStrategicMap data
    {
        g->getFn<void(__cdecl)(int*, int, int, int, int)>(0x97740),
        g->getFn<void(__thiscall)(UiStrategicMapElement*)>(0xA1110),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xAC790),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xAC800),
        g->getFn<void(__stdcall)(int, int, int)>(0xC3420),
        g->getValue<uintptr_t*>(0x106F69C),
        g->getValue<UnitData*>(0x10F258),
        105,
        g->getValue<int16_t>(0x106F12E),
        g->getValue<int>(0x142384),
        g->getValue<int>(0x142388),
        g->getValue<int>(0x106A130),
        g->getValue<int>(0x106A134),
        g->getValue<uint8_t>(0x106F069),
        g->getPtr<uint8_t>(0x64219C),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x106F6E4) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites)))
    };

    drawFogOnStrategicMap(mapData, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_100A9060_v2_3(UiStrategicMapElement* mapData)
{
    auto* const g = globals_;

    FogOnStrategicMap data
    {
        g->getFn<void(__cdecl)(int*, int, int, int, int)>(0x94A30),
        g->getFn<void(__thiscall)(UiStrategicMapElement*)>(0x9DBE0),

        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xA8A10),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xA8A80),
        g->getFn<void(__stdcall)(int, int, int)>(0xBE2D0),
        g->getValue<uintptr_t*>(0x10AEA74),

        g->getValue<UnitData*>(0xFCC90),
        113,
        g->getValue<int16_t>(0x10AE506),

        g->getValue<int>(0x13139C),
        g->getValue<int>(0x1313A0),
        g->getValue<int>(0x10A9508),
        g->getValue<int>(0x10A950C),

        g->getValue<uint8_t>(0x10AE441),
        g->getPtr<uint8_t>(0x6311B4),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x10AEABC) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites)))
    };

    drawFogOnStrategicMap(mapData, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_100A9060_v2_4(UiStrategicMapElement* mapData)
{
    auto* const g = globals_;

    FogOnStrategicMap data
    {
        g->getFn<void(__cdecl)(int*, int, int, int, int)>(0x94A30),
        g->getFn<void(__thiscall)(UiStrategicMapElement*)>(0x9DBE0),

        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xA8A10),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xA8A80),
        g->getFn<void(__stdcall)(int, int, int)>(0xBE2E0),
        g->getValue<uintptr_t*>(0x10AEA74),

        g->getValue<UnitData*>(0xFCC90),
        113,
        g->getValue<int16_t>(0x10AE506),

        g->getValue<int>(0x13139C),
        g->getValue<int>(0x1313A0),
        g->getValue<int>(0x10A9508),
        g->getValue<int>(0x10A950C),

        g->getValue<uint8_t>(0x10AE441),
        g->getPtr<uint8_t>(0x6311B4),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x10AEABC) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites)))
    };

    drawFogOnStrategicMap(mapData, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_100A9060_bg(UiStrategicMapElement* mapData)
{
    auto* const g = globals_;

    FogOnStrategicMap data
    {
        g->getFn<void(__cdecl)(int*, int, int, int, int)>(0x94A00),
        g->getFn<void(__thiscall)(UiStrategicMapElement*)>(0x9DBB0),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xA89E0),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xA8A50),
        g->getFn<void(__stdcall)(int, int, int)>(0xBE2B0),
        g->getValue<uintptr_t*>(0x109EC24),
        g->getValue<UnitData*>(0xFCE40),
        113,
        g->getValue<int16_t>(0x109E6B6),
        g->getValue<int>(0x13154C),
        g->getValue<int>(0x131550),
        g->getValue<int>(0x10996B8),
        g->getValue<int>(0x10996BC),
        g->getValue<uint8_t>(0x109E5F1),
        g->getPtr<uint8_t>(0x631364),
        reinterpret_cast<ModuleStateBase*>(g->getValue<uintptr_t>(0x109EC6C) - (offsetof(ModuleStateBase, windowRect) - offsetof(ModuleStateBase, fogSprites)))
    };

    drawFogOnStrategicMap(mapData, data);
}


void __declspec(noinline) __fastcall GameDllHooks::sub_100AD2C0(UiStrategicMapElement* self, void* /*dummy*/, int offsetX, int offsetY)
{
    auto* const g = globals_;

    ScreenRectDrawData data
    {
        g->getFn<void(__thiscall)(UiElementBase*, int, int)>(0xA11E0),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int)>(0x99880),
        g->getValue<int>(0x142384),
        g->getValue<int>(0x106A130),
        g->getValue<int>(0x106A134)
    };

    drawScreenRectOnStrategicMap(self, offsetX, offsetY, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_100A97C0(UiStrategicMapElement* self, void* /*dummy*/, int offsetX, int offsetY)
{
    auto* const g = globals_;

    ScreenRectDrawData data
    {
        g->getFn<void(__thiscall)(UiElementBase*, int, int)>(0x9DCB0),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int)>(0x96A00),
        g->getValue<int>(0x13139C),
        g->getValue<int>(0x10A9508),
        g->getValue<int>(0x10A950C)
    };

    drawScreenRectOnStrategicMap(self, offsetX, offsetY, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_100A97C0_bg(UiStrategicMapElement* self, void* /*dummy*/, int offsetX, int offsetY)
{
    auto* const g = globals_;

    ScreenRectDrawData data
    {
        g->getFn<void(__thiscall)(UiElementBase*, int, int)>(0x9DC80),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int)>(0x969D0),
        g->getValue<int>(0x13154C),
        g->getValue<int>(0x10996B8),
        g->getValue<int>(0x10996BC)
    };

    drawScreenRectOnStrategicMap(self, offsetX, offsetY, data);
}


void __declspec(noinline) __fastcall GameDllHooks::sub_100C3830(PlaneData* self, void* /*dummy*/, int halfScreenWidth, int vertCenterMargin, int scale)
{
    auto* const g = globals_;

    PlaneMapDrawData data
    {
        g->getPtr<UiStrategicMapElement>(0x106EC18),
        g->getPtr<uint16_t>(0x106F0EC),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xAC790),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xAC800),
        halfScreenWidth,
        vertCenterMargin,
        scale
    };

    drawPlaneCrossOnStrategicMap(self, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_100BE6F0(PlaneData* self, void* /*dummy*/, int halfScreenWidth, int vertCenterMargin, int scale)
{
    auto* const g = globals_;

    PlaneMapDrawData data
    {
        g->getPtr<UiStrategicMapElement>(0x10ADFF0),
        g->getPtr<uint16_t>(0x10AE4C4),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xA8A10),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xA8A80),
        halfScreenWidth,
        vertCenterMargin,
        scale
    };

    drawPlaneCrossOnStrategicMap(self, data);
}

void __declspec(noinline) __fastcall GameDllHooks::sub_100BE6C0(PlaneData* self, void* /*dummy*/, int halfScreenWidth, int vertCenterMargin, int scale)
{
    auto* const g = globals_;

    PlaneMapDrawData data
    {
        g->getPtr<UiStrategicMapElement>(0x109E1A0),
        g->getPtr<uint16_t>(0x109E674),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xA89E0),
        g->getFn<void(__thiscall)(UiElementBase*, int, int, int, int16_t)>(0xA8A50),
        halfScreenWidth,
        vertCenterMargin,
        scale
    };

    drawPlaneCrossOnStrategicMap(self, data);
}

void __declspec(noinline) __cdecl GameDllHooks::writeScreenshotTga(GameFile* file)
{
    if (!file || !file->vtable || !file->vtable->write)
        return;

    auto* const state = g_moduleState;
    const int width = state->surface.width;
    const int height = state->surface.height;

    // Maps a channel value to 0..255. The initial masks describe the surface format,
    // the actual ones could be narrowed by the game
    struct Channel
    {
        uint32_t mask;
        int shift;
        uint8_t levels[256];
    };
    const auto makeChannel = [](const uint32_t mask, Channel& c)
        {
            c.mask = mask;
            c.shift = mask ? std::countr_zero(mask) : 0;
            const uint32_t max = std::min<uint32_t>(mask >> c.shift, 0xFF);
            for (uint32_t v = 0; v <= 0xFF; ++v)
                c.levels[v] = max ? static_cast<uint8_t>((std::min(v, max) * 0xFF + max / 2) / max) : 0;
        };
    const auto level = [](const Channel& c, const uint32_t pixel) -> uint8_t
        {
            return c.levels[std::min<uint32_t>((pixel & c.mask) >> c.shift, 0xFF)];
        };

    Channel red, green, blue;
    makeChannel(state->initialRedMask, red);
    makeChannel(state->initialGreenMask, green);
    makeChannel(state->initialBlueMask, blue);

    const auto write = [file](const void* data, const uint32_t size) -> bool
        {
            return file->vtable->write(file, data, size) == size;
        };

    // Screenshots are requested outside of a frame, so the surface is normally unlocked
    const bool locked = state->surface.renderer == nullptr;
    if (locked && !state->actions.lockDxSurface())
        return;

    const uint8_t* const pixels = static_cast<const uint8_t*>(state->surface.renderer);
    const size_t pitch = state->pitch;

    // Uncompressed true-color, 24 bpp, bottom-up rows: the same format the game wrote
    uint8_t header[18]{};
    header[2] = 2;
    header[12] = static_cast<uint8_t>(width);
    header[13] = static_cast<uint8_t>(width >> 8);
    header[14] = static_cast<uint8_t>(height);
    header[15] = static_cast<uint8_t>(height >> 8);
    header[16] = 24;

    if (pixels && pitch >= static_cast<size_t>(width) * sizeof(Pixel) && write(header, sizeof(header)))
    {
        uint8_t row[Graphics::kMaxWidth * 3];
        const uint32_t rowSize = static_cast<uint32_t>(width) * 3;

        for (int y = height - 1; y >= 0; --y)
        {
            const Pixel* const src = reinterpret_cast<const Pixel*>(pixels + static_cast<size_t>(y) * pitch);

            uint8_t* out = row;
            for (int x = 0; x < width; ++x)
            {
                const uint32_t pixel = src[x];
                *out++ = level(blue, pixel);
                *out++ = level(green, pixel);
                *out++ = level(red, pixel);
            }

            if (!write(row, rowSize))
                break;
        }
    }

    if (locked)
        state->actions.unlockDxSurface();
}


void GameDllHooks::someRandCalc(const SomeRandCalcData& data)
{
    int& randSeed = data.randSeed;

    auto randNext = [&randSeed]() {
        randSeed = 0x41C64E6D * randSeed + 0x3039;
        return HIWORD(randSeed) & 0x7FFF;
        };

    UnkEntry* structPtr = &data.a1[data.a2];
    GameObject* objPtr = structPtr->objPtr;

    if (objPtr == nullptr || structPtr->counter == 0)
        return;

    const int subVal = data.fn_2560(structPtr, 0);

    int tmp = randNext()
        * (objPtr->param_173d + ((subVal * objPtr->param_1741) >> 15));
    if (tmp < 0 || (tmp & 0xFFFF8000) == 0)
    {
        const int index = (data.a4 * randNext()) >> 15;
        const int offset = data.a3[index];

        UnkEntry* targetPtr = &data.a1[offset];
        GameObject* targetObj = targetPtr->objPtr;

        if (targetObj == nullptr)
            return;

        if (targetPtr->param_4 < targetObj->param_B8)
        {
            const int limit = targetObj->param_B8;
            const int computed = targetPtr->param_4
                + objPtr->param_1705
                + ((subVal * objPtr->param_1709) >> 15);

            targetPtr->param_4 = static_cast<uint16_t>(limit >= computed ? computed : limit);

            --structPtr->counter;

            int tmp2 = objPtr->param_1735
                + ((subVal * objPtr->param_1739) >> 15);
            const int v12 = std::min(tmp2 + subVal, 0x8000);

            structPtr->value = static_cast<uint16_t>(v12);
        }
    }
}

void GameDllHooks::drawFogOnWorld(const FogDrawData& data)
{
    uint8_t* const fog0 = data.fogBase;
    uint8_t* const fog1 = fog0 + 0xFF;
    uint8_t* const fog2 = fog0 + 0x100;
    uint8_t* const fog3 = fog0 + 0x101;
    uint8_t* const fog4 = fog0 + 0x200;

    const int offsetPow = 8;
    const int offset = 1 << offsetPow;

    std::memset(data.fogBuf, 0x80, sizeof(((ModuleStateBase*)0)->fogSprites));

    const int v54 = data.mapPosY >> 3;
    const int v59 = data.mapPosX >> 4;

    const int tmp = v54 - 3;
    const int v0 = tmp & 1;
    int v1 = (1 - 2 * (v0 ^ (tmp >> 1)) - (data.mapPosX >> 4)) & 3;

    const int v2 = (data.mapPosX + 16 * (v1 - 3)) >> 1;
    const int v3 = 8 * v0 - 24;

    int v51 = (data.mapPosY + v3 - v2) >> 5;
    int v8 = (data.mapPosY + v3 + v2) >> 5;

    const int len_sar_4 = data.screenWidth >> 4;
    const int v6 = (data.screenWidth >> 4) + 11;

    const int v4 = data.screenHeight >> 3;
    const int v5 = (data.screenHeight >> 3) + 11;

    const int v7 = v0 + 5;

    int v52 = v1;

    // 1. Initialize buffer byte_1037C598
    if (v7 <= v5)
    {
        uint8_t* row = &data.fogBuf[kFogLineByteSize * v7];
        unsigned int count = (v5 - v7 + 2) >> 1;
        int x = v1 + 5;

        do
        {
            int tx = x;
            int ty = v51;
            int mx = v8;
            if (x <= v6)
            {
                int idx = v51 << offsetPow;
                do
                {
                    if (mx >= 4
                        && ty >= 4
                        && mx < data.mapHeight - 4
                        && ty < data.mapWidth - 4
                        && (data.fogMask & fog2[idx + mx]) != 0)
                    {
                        if (row[tx] > 0x40)
                        {
                            if (!(data.fogMask & fog4[idx + mx]) ||
                                !(data.fogMask & fog3[idx + mx]) ||
                                !(data.fogMask & fog0[idx + mx]) ||
                                !(data.fogMask & fog1[idx + mx]))
                            {
                                row[tx] = 0x40;
                            }
                        }
                    }
                    else
                    {
                        row[tx] = 0;
                    }

                    tx += 4;
                    ++mx;
                    --ty;
                    idx -= offset;
                } while (tx <= v6);
            }

            if (v52 < 2)
            {
                x += 2;
                ++v8;
            }
            else
            {
                x -= 2;
                ++v51;
            }
            v52 ^= 2;
            row += kFogDoubleLineByteSize;
        } while (--count);
    }

    // 2. Vertical antialiasing
    int step;
    if (v1 >= 2)
    {
        step = 2;
    }
    else
    {
        v1 += 4;
        step = -2;
    }

    const int xEnd = v6 - 1;
    const int yEnd = v5 - 1;
    if (v0 + 7 < yEnd)
    {
        int x = v1 + 5;

        const int v19 = v0 + 7;
        uint8_t* p = &data.fogBuf[kFogLineByteSize * v19 - 2];
        int cnt = (yEnd - v19 + 1) >> 1;

        do
        {
            for (int xi = x; xi < xEnd;)
            {
                uint8_t a = p[xi - (kFogDoubleLineByteSize - 2)];
                uint8_t b = p[xi + 4];
                xi += 4;
                p[xi - 2] = (p[xi + (kFogDoubleLineByteSize - 2)] + p[xi - 4] + b + a) >> 2;
            }

            x += step;
            step = -step;
            p += kFogDoubleLineByteSize;
        } while (--cnt);
    }

    // 3. Horizontal antialiasing
    const int yMax = yEnd - 2;
    const int xMax = xEnd - 2;
    const int startY = (v54 & 1) + 8;

    if (startY <= yMax)
    {
        uint8_t* p = &data.fogBuf[kFogLineByteSize * startY + 1];
        int cnt = (yMax - startY + 2) >> 1;
        do
        {
            int start_i = ((v59 - 1) & 1) + 8;
            for (int i = start_i; i <= xMax; i += 2)
            {
                p[i - 1] = (p[i] + p[i - 2]) >> 1;
            }

            p += kFogDoubleLineByteSize;
        } while (--cnt);
    }

    // 4. Vertical smoothing
    const int startY2 = ((v54 - 1) & 1) + 8;
    if (startY2 <= yMax)
    {
        uint8_t* p = &data.fogBuf[kFogLineByteSize * (startY2 + 1)];
        int cnt = (yMax - startY2 + 2) >> 1;

        do
        {
            for (int j = 8; j <= xMax; ++j)
            {
                p[j - kFogLineByteSize] = (p[j] + p[j - kFogDoubleLineByteSize]) >> 1;
            }
            p += kFogDoubleLineByteSize;
        } while (--cnt);
    }

    // 5. Update fogSprites. `width` is invariant in the original; skip unchanged
    // 16-cell chunks, per-cell scan only changed ones (same draws, row-major order).
    const int width = len_sar_4 + 9;
    const int rows = v4 + 9;
    if (rows > 0 && width > 0)
    {
        for (int y = 0; y < rows; ++y)
        {
            const uint8_t* src = &data.fogBuf[y * kFogLineByteSize];
            uint8_t* dst = &data.cadPtr->fogSprites[y].unk[0];
            const int screenY = -72 + 8 * y;

            int x = 0;
            for (; x + 16 <= width; x += 16)
            {
                if (std::memcmp(src + x, dst + x, 16) == 0)
                    continue;

                for (int j = x; j < x + 16; ++j)
                {
                    if (src[j] != dst[j])
                    {
                        dst[j] = src[j];
                        const int screenX = -144 + 16 * j;
                        sub_10055E00(data.div16Ptr, nullptr, 24, screenX, screenY, screenX + 31, screenY + 15);
                    }
                }
            }
            for (; x < width; ++x)
            {
                if (src[x] != dst[x])
                {
                    dst[x] = src[x];
                    const int screenX = -144 + 16 * x;
                    sub_10055E00(data.div16Ptr, nullptr, 24, screenX, screenY, screenX + 31, screenY + 15);
                }
            }
        }
    }
}

void GameDllHooks::drawFogOnWorld_v2(const FogDrawData& data)
{
    uint8_t* const fog0 = data.fogBase;
    uint8_t* const fog1 = fog0 + 0x1FF;
    uint8_t* const fog2 = fog0 + 0x200;
    uint8_t* const fog3 = fog0 + 0x201;
    uint8_t* const fog4 = fog0 + 0x400;

    const int offsetPow = 9;
    const int offset = 1 << offsetPow;

    std::memset(data.fogBuf, 0x80, sizeof(((ModuleStateBase*)0)->fogSprites));

    const int v54 = data.mapPosY >> 3;
    const int v59 = data.mapPosX >> 4;

    const int tmp = v54 - 3;
    const int v0 = tmp & 1;
    int v1 = (1 - 2 * (v0 ^ (tmp >> 1)) - (data.mapPosX >> 4)) & 3;

    const int v2 = (data.mapPosX + 16 * (v1 - 3)) >> 1;
    const int v3 = 8 * v0 - 24;

    int v51 = (data.mapPosY + v3 - v2) >> 5;
    int v8 = (data.mapPosY + v3 + v2) >> 5;

    const int len_sar_4 = data.screenWidth >> 4;
    const int v6 = (data.screenWidth >> 4) + 11;

    const int v4 = data.screenHeight >> 3;
    const int v5 = (data.screenHeight >> 3) + 11;

    const int v7 = v0 + 5;

    int v52 = v1;

    // 1. Initialize buffer byte_1037C598
    if (v7 <= v5)
    {
        uint8_t* row = &data.fogBuf[kFogLineByteSize * v7];
        unsigned int count = (v5 - v7 + 2) >> 1;
        int x = v1 + 5;

        do
        {
            int tx = x;
            int ty = v51;
            int mx = v8;
            if (x <= v6)
            {
                int idx = v51 << offsetPow;
                do
                {
                    if (mx >= 4
                        && ty >= 4
                        && mx < data.mapHeight - 4
                        && ty < data.mapWidth - 4
                        && (data.fogMask & fog2[idx + mx]) != 0)
                    {
                        if (row[tx] > 0x40)
                        {
                            if (!(data.fogMask & fog4[idx + mx]) ||
                                !(data.fogMask & fog3[idx + mx]) ||
                                !(data.fogMask & fog0[idx + mx]) ||
                                !(data.fogMask & fog1[idx + mx]))
                            {
                                row[tx] = 0x40;
                            }
                        }
                    }
                    else
                    {
                        row[tx] = 0;
                    }

                    tx += 4;
                    ++mx;
                    --ty;
                    idx -= offset;
                } while (tx <= v6);
            }

            if (v52 < 2)
            {
                x += 2;
                ++v8;
            }
            else
            {
                x -= 2;
                ++v51;
            }
            v52 ^= 2;
            row += kFogDoubleLineByteSize;
        } while (--count);
    }

    // 2. Vertical antialiasing
    int step;
    if (v1 >= 2)
    {
        step = 2;
    }
    else
    {
        v1 += 4;
        step = -2;
    }

    const int xEnd = v6 - 1;
    const int yEnd = v5 - 1;
    if (v0 + 7 < yEnd)
    {
        int x = v1 + 5;

        const int v19 = v0 + 7;
        uint8_t* p = &data.fogBuf[kFogLineByteSize * v19 - 2];
        int cnt = (yEnd - v19 + 1) >> 1;

        do
        {
            for (int xi = x; xi < xEnd;)
            {
                uint8_t a = p[xi - (kFogDoubleLineByteSize - 2)];
                uint8_t b = p[xi + 4];
                xi += 4;
                p[xi - 2] = (p[xi + (kFogDoubleLineByteSize - 2)] + p[xi - 4] + b + a) >> 2;
            }

            x += step;
            step = -step;
            p += kFogDoubleLineByteSize;
        } while (--cnt);
    }

    // 3. Horizontal antialiasing
    const int yMax = yEnd - 2;
    const int xMax = xEnd - 2;
    const int startY = (v54 & 1) + 8;

    if (startY <= yMax)
    {
        uint8_t* p = &data.fogBuf[kFogLineByteSize * startY + 1];
        int cnt = (yMax - startY + 2) >> 1;
        do
        {
            int start_i = ((v59 - 1) & 1) + 8;
            for (int i = start_i; i <= xMax; i += 2)
            {
                p[i - 1] = (p[i] + p[i - 2]) >> 1;
            }

            p += kFogDoubleLineByteSize;
        } while (--cnt);
    }

    // 4. Vertical smoothing
    const int startY2 = ((v54 - 1) & 1) + 8;
    if (startY2 <= yMax)
    {
        uint8_t* p = &data.fogBuf[kFogLineByteSize * (startY2 + 1)];
        int cnt = (yMax - startY2 + 2) >> 1;

        do
        {
            for (int j = 8; j <= xMax; ++j)
            {
                p[j - kFogLineByteSize] = (p[j] + p[j - kFogDoubleLineByteSize]) >> 1;
            }
            p += kFogDoubleLineByteSize;
        } while (--cnt);
    }

    // 5. Update fogSprites. `width` is invariant in the original; skip unchanged
    // 16-cell chunks, per-cell scan only changed ones (same draws, row-major order).
    const int width = len_sar_4 + 9;
    const int rows = v4 + 9;
    if (rows > 0 && width > 0)
    {
        for (int y = 0; y < rows; ++y)
        {
            const uint8_t* src = &data.fogBuf[y * kFogLineByteSize];
            uint8_t* dst = &data.cadPtr->fogSprites[y].unk[0];
            const int screenY = -72 + 8 * y;

            int x = 0;
            for (; x + 16 <= width; x += 16)
            {
                if (std::memcmp(src + x, dst + x, 16) == 0)
                    continue;

                for (int j = x; j < x + 16; ++j)
                {
                    if (src[j] != dst[j])
                    {
                        dst[j] = src[j];
                        const int screenX = -144 + 16 * j;
                        sub_10055E00(data.div16Ptr, nullptr, 24, screenX, screenY, screenX + 31, screenY + 15);
                    }
                }
            }
            for (; x < width; ++x)
            {
                if (src[x] != dst[x])
                {
                    dst[x] = src[x];
                    const int screenX = -144 + 16 * x;
                    sub_10055E00(data.div16Ptr, nullptr, 24, screenX, screenY, screenX + 31, screenY + 15);
                }
            }
        }
    }
}


void GameDllHooks::readStrategicMapFromFile(UiStrategicMapElement* mapData, const ReadStrategicMapData& data)
{
    if (mapData->isMapLoaded)
        return;

    HANDLE miniMapFileHandle[2];
    data.initHandle(miniMapFileHandle);

    int readStatus = 0;

    if (data.createFile(miniMapFileHandle, data.xchngTogameMis, 0) && data.getFileSize(miniMapFileHandle))
    {
        int mapWidth = 0, mapHeight = 0, mapExtraSize = 0;

        data.readFile(miniMapFileHandle, &mapWidth, sizeof(mapWidth));
        data.readFile(miniMapFileHandle, &mapHeight, sizeof(mapHeight));
        data.readFile(miniMapFileHandle, &mapExtraSize, sizeof(mapExtraSize));

        if (mapWidth < 2 || mapHeight < 2 || mapWidth > 0x4000 || mapHeight > 0x4000)
        {
            data.closeHandle(miniMapFileHandle);
            data.deinitHandle(miniMapFileHandle);
            return;
        }

        unsigned int mapBufferSize = 3 * mapWidth * mapHeight;  // 3 channels for pixel
        uint8_t* mapBuffer = new uint8_t[mapBufferSize];
        data.readFile(miniMapFileHandle, mapBuffer, mapBufferSize);

        data.closeHandle(miniMapFileHandle);

        const int screenWidth = data.cadPtr->surface.width;
        const int screenHeight = data.cadPtr->surface.height;

        int viewWidth = screenWidth;
        int viewHeight = static_cast<int>(static_cast<int64_t>(mapHeight) * screenWidth / mapWidth);
        if (viewHeight > screenHeight)
        {
            viewHeight = screenHeight;
            viewWidth = static_cast<int>(static_cast<int64_t>(mapWidth) * screenHeight / mapHeight);
        }
        viewWidth = std::max(viewWidth, 1);
        viewHeight = std::max(viewHeight, 1);

        mapData->viewWidth = viewWidth;
        mapData->viewHeight = viewHeight;
        mapData->verticalCenterMargin = (screenHeight - viewHeight) / 2;

        const double scaleX = static_cast<double>(mapWidth) / viewWidth;
        const double scaleY = static_cast<double>(mapHeight) / viewHeight;

        // The game frees it when the strategic map is closed
        mapData->srcBuf = (uint8_t*)data.fnNew(3 * viewWidth * viewHeight);
        memset(mapData->srcBuf, 0, 3 * viewWidth * viewHeight);

        // Bilinear interpolation
        auto bilinearInterpolate = [&](double mapXScaled, double mapYScaled, uint8_t& rOut, uint8_t& gOut, uint8_t& bOut)
            {
                int mapX = std::min(static_cast<int>(mapXScaled), mapWidth - 2);
                int mapY = std::min(static_cast<int>(mapYScaled), mapHeight - 2);

                double fracX = mapXScaled - mapX;
                double fracY = mapYScaled - mapY;
                double invFracX = 1.0 - fracX;
                double invFracY = 1.0 - fracY;

                int idxTL = 3 * (mapY * mapWidth + mapX);
                int idxTR = idxTL + 3;
                int idxBL = 3 * ((mapY + 1) * mapWidth + mapX);
                int idxBR = idxBL + 3;

                double rTL = mapBuffer[idxTL + 0], gTL = mapBuffer[idxTL + 1], bTL = mapBuffer[idxTL + 2];
                double rTR = mapBuffer[idxTR + 0], gTR = mapBuffer[idxTR + 1], bTR = mapBuffer[idxTR + 2];
                double rBL = mapBuffer[idxBL + 0], gBL = mapBuffer[idxBL + 1], bBL = mapBuffer[idxBL + 2];
                double rBR = mapBuffer[idxBR + 0], gBR = mapBuffer[idxBR + 1], bBR = mapBuffer[idxBR + 2];

                double wTL = invFracX * invFracY;
                double wTR = fracX * invFracY;
                double wBL = invFracX * fracY;
                double wBR = fracX * fracY;

                rOut = static_cast<uint8_t>(rTL * wTL + rTR * wTR + rBL * wBL + rBR * wBR);
                gOut = static_cast<uint8_t>(gTL * wTL + gTR * wTR + gBL * wBL + gBR * wBR);
                bOut = static_cast<uint8_t>(bTL * wTL + bTR * wTR + bBL * wBL + bBR * wBR);
            };

        for (int viewY = 0; viewY < viewHeight; ++viewY)
        {
            for (int viewX = 0; viewX < viewWidth; ++viewX)
            {
                double mapXScaled = viewX * scaleX;
                double mapYScaled = viewY * scaleY;

                uint8_t r, g, b;
                bilinearInterpolate(mapXScaled, mapYScaled, r, g, b);

                int viewIndex = viewX + viewY * viewWidth;
                mapData->srcBuf[3 * viewIndex + 0] = r;
                mapData->srcBuf[3 * viewIndex + 1] = g;
                mapData->srcBuf[3 * viewIndex + 2] = b;
            }
        }

        delete[] mapBuffer;

        if (viewWidth < screenWidth)
            hookStrategicMapClick(mapData);

        mapData->isMapLoaded = 1;
    }

    readStatus = -1;
    data.deinitHandle(miniMapFileHandle);
}

void GameDllHooks::drawFogOnStrategicMap(UiStrategicMapElement* mapData, const FogOnStrategicMap& data)
{
    const uint8_t* fog0 = data.fogBase;
    const uint8_t* fog1 = fog0 + 0x1FF;
    const uint8_t* fog2 = fog0 + 0x200;
    const uint8_t* fog3 = fog0 + 0x201;
    const uint8_t* fog4 = fog0 + 0x400;

    data.fnResetUiImage(mapData);

    int clip[4];
    data.fnWriteClipRect(clip, mapData->clipLeft, mapData->clipTop, mapData->clipRight, mapData->clipBottom);

    clip[2] += 16;
    clip[3] += 8;

    // Calculate fog
    const int viewW = mapData->viewWidth;
    const int viewH = mapData->viewHeight;
    const int viewLeft = strategicMapLeft(mapData);
    const int viewTop = mapData->verticalCenterMargin;
    const int centerX = viewLeft + viewW / 2;

    const double scale = 64.0 * data.mapHeight / viewW;
    const double scale2 = scale / 32.0;

    const auto getFogCount = [&](int index) -> int {
        int cnt = 0;
        if (fog4[index] & data.fogMask) ++cnt;
        if (fog0[index] & data.fogMask) ++cnt;
        if (fog3[index] & data.fogMask) ++cnt;
        if (fog1[index] & data.fogMask) ++cnt;
        return cnt;
        };

    // The widened clip rect goes past the picture and the screen
    const int xBegin = std::max(clip[0], viewLeft);
    const int xEnd = std::min(clip[2], viewLeft + viewW);
    const int yBegin = std::max(clip[1], viewTop);
    const int yEnd = std::min(clip[3], viewTop + viewH);

    for (int y = yBegin; y < yEnd; ++y)
    {
        for (int x = xBegin; x < xEnd; ++x)
        {
            const int dx = (x - centerX) >> 1;
            const int mapY1 = static_cast<int>((y + dx - viewTop) * scale2);
            const int mapY2 = static_cast<int>((y - dx - viewTop) * scale2);

            if (mapY1 < 1 || mapY2 < 1 || mapY1 >= data.mapHeight - 1 || mapY2 >= data.mapWidth - 1)
                continue;

            const uint8_t* src = &mapData->srcBuf[3 * ((x - viewLeft) + viewW * (viewH - 1 - (y - viewTop)))];

            int r = src[2];
            int gCol = src[1];
            int b = src[0];

            const int fogIndex = mapY1 + (mapY2 << 9);

            if ((fog2[fogIndex] & data.fogMask) == 0)
            {
                double brightness = (getFogCount(fogIndex) > 1) ? 0.8 : 0.5;
                r = static_cast<int>(r * brightness);
                gCol = static_cast<int>(gCol * brightness);
                b = static_cast<int>(b * brightness);
            }

            const uint16_t gb =
                (data.cadPtr->actualGreenMask & (gCol << 8 >> data.cadPtr->greenOffset)) |
                (data.cadPtr->actualBlueMask & (b << 8 >> data.cadPtr->blueOffset));

            mapData->dstBuf[x + y * mapData->stride] =
                (data.cadPtr->actualRedMask & (r << 8 >> data.cadPtr->redOffset)) | gb;
        }
    }

    // Draw screen rectangle
    int shownWidth = data.cadPtr->surface.width;
    int shownHeight = data.cadPtr->surface.height;
    LiveZoom::ShownSize(shownWidth, shownHeight);

    int rectWidth = static_cast<int>(shownWidth / scale);
    int rectHeight = static_cast<int>(shownHeight / scale);

    int left = static_cast<int>(centerX + data.mapPosX / scale);
    int right = left + rectWidth - 1;
    int bottom = static_cast<int>(viewTop + data.mapPosY / scale);
    int top = bottom + rectHeight - 1;

    const int w = right - left + 1;
    const int h = top - bottom + 1;

    data.drawHorLine(mapData, left, bottom, w, data.fogBorderColor);
    data.drawHorLine(mapData, left, bottom + h - 1, w, data.fogBorderColor);
    data.drawVertLine(mapData, left, bottom, h, data.fogBorderColor);
    data.drawVertLine(mapData, left + w - 1, bottom, h, data.fogBorderColor);

    // This value (1.2f) was found empirically
    data.drawPlaneCrosses(
        centerX,
        static_cast<int>(viewTop * 1.2f),
        static_cast<int>(scale)
    );

    const uintptr_t overlayVtable = *data.strategicMapOverlay;
    const uintptr_t drawOverlay = *reinterpret_cast<uintptr_t*>(overlayVtable + 56);
    const uint64_t scaleBits = *reinterpret_cast<const uint64_t*>(&scale2);

    reinterpret_cast<void(__thiscall*)(uintptr_t*, int, int, uint32_t, uint32_t)>(drawOverlay)(
        data.strategicMapOverlay,
        centerX,
        viewTop,
        static_cast<uint32_t>(scaleBits),
        static_cast<uint32_t>(scaleBits >> 32)
    );

    // Draw units points
    // It also shows building occupied by enemy as red dot even if we don't know that the building is occupied by them
    for (UnitData* obj = data.units; obj; obj = obj->next)
    {
        const int vx = static_cast<int>(((obj->subX >> 8) + 32.0 * obj->tileX) / scale);
        const int vy = static_cast<int>(((obj->subY >> 8) + 32.0 * obj->tileY) / scale);

        auto fn = reinterpret_cast<void(__thiscall*)(UnitData*, int, int)>(obj->vtable[data.unitVtableOffset]);

        fn(
            obj,
            vx + centerX - vy,
            viewTop + ((vx + vy) >> 1)
        );
    }
}

void GameDllHooks::drawScreenRectOnStrategicMap(UiStrategicMapElement* mapData, int offsetX, int offsetY, const ScreenRectDrawData& data)
{
    data.fn1(mapData, offsetX, offsetY);

    // Must match the rect drawFogOnStrategicMap draws: these mark its old and new places for redraw.
    int shownWidth = g_moduleState->surface.width;
    int shownHeight = g_moduleState->surface.height;
    LiveZoom::ShownSize(shownWidth, shownHeight);

    auto drawRect = [&](int centerX, int centerY)
        {
            const double scale = 64.0 * data.mapHeight / mapData->viewWidth;

            int rectWidth = static_cast<int>(shownWidth / scale);
            int rectHeight = static_cast<int>(shownHeight / scale);

            int left = static_cast<int>(strategicMapLeft(mapData) + mapData->viewWidth / 2 + centerX / scale);
            int right = left + rectWidth - 1;
            int top = static_cast<int>(mapData->verticalCenterMargin + centerY / scale);
            int bottom = top + rectHeight - 1;

            data.fn2(mapData, left, top, right, bottom);
        };

    drawRect(data.mapPosX, data.mapPosY);
    drawRect(data.mapPosX + offsetX, data.mapPosY + offsetY);
}

void GameDllHooks::drawPlaneCrossOnStrategicMap(PlaneData* mapData, const PlaneMapDrawData& data)
{
    const float x = mapData->worldX;
    const float y = mapData->worldY;
    const float h = mapData->height;

    // These float values were found empirically
    float isoX = (x - y) / data.scale / 1.07f;
    float isoY = ((x + y) * 0.5f - h) / data.scale / 1.1f;

    int mapX = data.halfScreenWidth + static_cast<int>(isoX);
    int mapY = data.vertCenterMargin + static_cast<int>(isoY);

    data.drawHorLine(data.mapData, mapX - 2, mapY, 5, data.colors[mapData->teamId]);
    data.drawVertLine(data.mapData, mapX, mapY - 2, 5, data.colors[mapData->teamId]);
}

int GameDllHooks::strategicMapLeft(const UiStrategicMapElement* mapData)
{
    if (mapData->viewWidth <= 0)
        return 0;

    return std::max((g_moduleState->surface.width - mapData->viewWidth) / 2, 0);
}

void GameDllHooks::hookStrategicMapClick(UiStrategicMapElement* mapData)
{
    // Patching the vtable slot avoids a per-version address of the handler
    auto* const slot = reinterpret_cast<uintptr_t*>(&mapData->vtable->handleCursorClick);
    const uintptr_t hook = reinterpret_cast<uintptr_t>(&strategicMapClick);

    if (*slot == hook)
        return;

    DWORD oldProtect;
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &oldProtect))
        return;

    strategicMapClickOriginal_ = reinterpret_cast<decltype(strategicMapClickOriginal_)>(*slot);
    *slot = hook;

    VirtualProtect(slot, sizeof(*slot), oldProtect, &oldProtect);
}

void __fastcall GameDllHooks::strategicMapClick(UiStrategicMapElement* self, void* /*dummy*/, UiEvent* event)
{
    // The game's handler assumes the picture starts at x = 0
    const int left = strategicMapLeft(self);

    event->x -= left;
    strategicMapClickOriginal_(self, event);
    event->x += left;
}

void GameDllHooks::addUiElement(UiElementBase* elem, const AddUiElementData& data)
{
    UiElementBase** pointed = data.pointed;
    UiElementBase** head = pointed + 1;
    UiElementBase** tail = pointed + 2;
    int* dword_1103B6D4 = data.updatedUiFlag;

    // Even with all the added UI filter checks, the crew/passenger UI is still processed elsewhere, which still affects the correct display.
    // There is a bug that the ground isn't copied in place of this disabled UI when selecting a unit. So I simply move it off-screen
    if (GetUIFilter().shouldIgnore(data.type) && GetUIFilter().isCrewUi(data.type))
    {
        elem->leftX += data.screenWidth;
        elem->rightX += data.screenWidth;
        elem->topY += data.screenHeight;
        elem->bottomY += data.screenHeight;
    }

    elem->type = data.type;

    UiElementBase* it;
    for (it = *tail; it; it = it->prev)
    {
        if (it->type <= data.type)
            break;
    }

    elem->prev = it;
    if (it)
    {
        elem->next = it->next;
        it->next = elem;
    }
    else
    {
        elem->next = *head;
        *head = elem;
    }

    if (elem->next)
        elem->next->prev = elem;
    else
        *tail = elem;

    if (elem->var_2C && *pointed)
    {
        (*pointed)->vtable->onLoseFocus(*pointed);
        *pointed = nullptr;
    }

    elem->vtable->onAdd(elem);

    *dword_1103B6D4 = 1;
}

void GameDllHooks::drawUiElement(UiElementBase* self, const DrawUiElementData& data)
{
    if (GetUIFilter().shouldIgnore(self->type))
        return;

    int* const dword_103B708 = data.dword_103B708;
    auto const sub_79900 = data.fn_79900;
    auto const sub_79950 = data.fn_79950;
    auto const sub_98410 = data.fn_98410;

    GameData v6{};

    v6.mask = 0xFF;
    v6.maskValue = 0xFE;

    int tileX = self->leftX >> 4;
    int tileY = self->topY >> 3;
    int length = self->rightX - self->leftX;
    int height = self->bottomY - self->topY;

    v6.maxX = tileX + ((length + 1) >> 4);
    v6.maxY = tileY + ((height + 1) >> 3);
    v6.x = tileX;
    v6.y = tileY;

    if (sub_79900(dword_103B708, &v6))
    {
        do
        {
            sub_98410(v6.alignX - self->leftX, v6.alignY - self->topY, v6.allowX - v6.alignX + 1, v6.allowY - v6.alignY + 1, self->leftX, self->topY, &self->sprites);
        } while (sub_79950(dword_103B708, &v6));
    }
}

void GameDllHooks::calculateClosedArea(UiElementBase* self, const CalculateClosedAreaData& data)
{
    if (GetUIFilter().shouldIgnore(self->type) || LiveZoom::IsActive())
        return;

    data.fn_794B0(data.dword_103CF10, 30, self->leftX, self->topY, self->rightX, self->bottomY);
}

int  __declspec(noinline) __fastcall GameDllHooks::calculateCursorType(UiElementBase* self, void* /*dummy*/, int x, int y, int* a4)
{
    if (GetUIFilter().shouldIgnore(self->type))
        return 0;

    if (self->forced)
    {
        a4[0] = 0;
        a4[1] = 0;
        a4[2] = 0;

        self->forced->vtable->calculateCursorType(self->forced, x, y, a4);
        return 1;
    }

    if (x < 0 || x >= self->rightX - self->leftX + 1 ||
        y < 0 || y >= self->bottomY - self->topY + 1)
    {
        return 0;
    }

    a4[0] = 0;
    a4[1] = 0;
    a4[2] = 0;

    uint8_t* buffer = self->zoneBuffer;
    ZoneHandler* z = self->zoneList;
    uint8_t zoneId = buffer[y * self->stride + x];

    if (z)
    {
        while (z->zoneId != zoneId)
        {
            z = z->next;
            if (!z)
                return 1;
        }

        z->vtable->calculateCursorType(z, x, y, a4);
    }

    return 1;
}

// Event coordinates inside an area. Zoomed, the battlefield gets them where the stretched
// picture shows the mouse.
static void areaEventPoint(const int tag, const int left, const int top, int& x, int& y)
{
    if (tag == 'FILD')
        LiveZoom::ToView(x, y);

    x -= left;
    y -= top;
}

void GameDllHooks::dispatchMouseButtonEvent(const DispatchMouseButtonEventData& data)
{
    const int mouseX = data.mouseX;
    const int mouseY = data.mouseY;
    UiEventArea* const uiEventAreas = data.uiEventAreas;
    auto const writeEventToRingBuffer = data.writeEventToRingBuffer;

    for (UiEventArea* area = uiEventAreas; area; area = area->next)
    {
        if (area->flags & UI_DISABLED)
            continue;

        if (GetUIFilter().shouldIgnoreByTag(area->tag))
            continue;

        int left = area->x;
        int top = area->y;
        int right = left + area->width;
        int bottom = top + area->height;

        bool isInside =
            mouseX >= left &&
            mouseY >= top &&
            mouseX < right &&
            mouseY < bottom;

        if (!isInside)
            continue;

        if (area->flags & data.eventTag)
        {
            int x = mouseX;
            int y = mouseY;
            areaEventPoint(area->tag, left, top, x, y);

            writeEventToRingBuffer(
                area->tag,
                data.eventTag,
                x,
                y);

            // Stop propagation
            if (area->flags & UI_STOP_PROPAGATION)
                return;
        }
    }
}

void GameDllHooks::dispatchMouseMoveEvent(const DispatchMouseMoveEventData& data)
{
    UiEventArea* const uiEventAreas = data.uiEventAreas;
    auto const writeEventToRingBuffer = data.writeEventToRingBuffer;

    // MouseLeave
    for (UiEventArea* area = data.uiEventAreas; area; area = area->next)
    {
        if (area->flags & UI_DISABLED)
            continue;

        if (GetUIFilter().shouldIgnoreByTag(area->tag))
            continue;

        int left = area->x;
        int top = area->y;
        int right = left + area->width;
        int bottom = top + area->height;

        bool wasInside =
            data.prevMouseX >= left &&
            data.prevMouseY >= top &&
            data.prevMouseX < right &&
            data.prevMouseY < bottom;

        bool isInside =
            data.mouseX >= left &&
            data.mouseY >= top &&
            data.mouseX < right &&
            data.mouseY < bottom;

        if (wasInside && !isInside && (area->flags & UI_MOUSE_LEAVE))
        {
            int x = data.mouseX;
            int y = data.mouseY;
            areaEventPoint(area->tag, left, top, x, y);

            writeEventToRingBuffer(
                area->tag,
                UI_MOUSE_LEAVE,
                x,
                y);
        }
    }


    // MouseEnter + MouseMove
    bool propagateMove = true;

    for (UiEventArea* area = uiEventAreas; area; area = area->next)
    {
        if (area->flags & UI_DISABLED)
            continue;

        if (GetUIFilter().shouldIgnoreByTag(area->tag))
            continue;

        int left = area->x;
        int top = area->y;
        int right = left + area->width;
        int bottom = top + area->height;

        bool wasInside =
            data.prevMouseX >= left &&
            data.prevMouseY >= top &&
            data.prevMouseX < right &&
            data.prevMouseY < bottom;

        bool isInside =
            data.mouseX >= left &&
            data.mouseY >= top &&
            data.mouseX < right &&
            data.mouseY < bottom;

        if (!isInside)
            continue;

        // MouseEnter
        if (!wasInside && (area->flags & UI_MOUSE_ENTER))
        {
            int x = data.mouseX;
            int y = data.mouseY;
            areaEventPoint(area->tag, left, top, x, y);

            writeEventToRingBuffer(
                area->tag,
                UI_MOUSE_ENTER,
                x,
                y);
        }

        // MouseMove / Hover
        if (propagateMove)
        {
            if (area->flags & UI_MOUSE_MOVE)
            {
                int x = data.mouseX;
                int y = data.mouseY;
                areaEventPoint(area->tag, left, top, x, y);

                writeEventToRingBuffer(
                    area->tag,
                    UI_MOUSE_MOVE,
                    x,
                    y);
            }

            if (area->flags & UI_STOP_PROPAGATION)
            {
                propagateMove = false;
            }
        }
    }
}

// Key pressed with Alt to toggle the UI: [Game] UIToggleKey, a letter or digit.
// Anything else, or no line, keeps the default Alt + Y.
static int uiToggleKey()
{
    static const int key = []
    {
        const std::string value = GameIni::Read("Game", "UIToggleKey");
        if (value.size() == 1)
        {
            const char c = static_cast<char>(toupper(static_cast<unsigned char>(value[0])));
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
                return static_cast<int>(c);
        }
        return static_cast<int>('Y');
    }();
    return key;
}

int __declspec(noinline) __cdecl     GameDllHooks::dispatchWndMessage(const DispatchWndMessageData& data)
{
    const int a2 = data.a2;
    const int a3 = data.a3;
    const int a4 = data.a4;

    int* const dword_1106F6F0 = data.dword_1106F6F0;
    int* const mouseX = dword_1106F6F0 + 1;
    int* const mouseY = dword_1106F6F0 + 2;
    int* const dword_1106F6FC = dword_1106F6F0 + 3;
    int* const dword_1106F700 = dword_1106F6F0 + 4;
    int* const dword_11070710 = data.wndClickGlobals;
    int* const dword_11070714 = data.wndClickGlobals + 1;
    int* const dword_11070718 = data.wndClickGlobals + 2;
    int* const dword_1107071C = data.wndClickGlobals + 3;
    int* const dword_11070720 = data.wndClickGlobals + 4;
    int* const dword_11070724 = data.wndClickGlobals + 5;
    int* const dword_11070728 = data.wndClickGlobals + 6;

    auto const dispatchMouseButtonEvent = data.dispatchMouseButtonEvent;
    auto const dispatchMouseMoveEvent = data.dispatchMouseMoveEvent;
    auto const writeEventToRingBuffer = data.writeEventToRingBuffer;
    auto const multiByteToWideCharOr = data.multiByteToWideCharOr;

    static bool altPressed = false;

    DWORD tick;

    // Mouse
    if ((*dword_1106F6F0 & 1) != 0)
    {
        tick = *dword_11070710 ? GetTickCount() : data.a3;

        LiveZoom::OnMouseButton(a2, *mouseX, *mouseY);

        switch (a2)
        {
        case WM_MOUSEMOVE:
        {
            int prevY = *mouseY;
            int prevX = *mouseX;

            *mouseX = (unsigned short)a4;
            *mouseY = HIWORD(a4);
            LiveZoom::OnMouseMove();

            dispatchMouseMoveEvent(prevX, prevY, *mouseX, *mouseY);

            *dword_1106F6FC = a3 & 1;
            *dword_1106F700 = (a3 >> 1) & 1;
            break;
        }

        case WM_LBUTTONDOWN:
        {
            dispatchMouseButtonEvent(8);

            if (*dword_11070710)
            {
                if (tick - *dword_11070714 < GetDoubleClickTime() &&
                    abs(*mouseX - *dword_11070718) < 4 &&
                    abs(*mouseY - *dword_1107071C) < 4)
                {
                    dispatchMouseButtonEvent(128);
                }

                *dword_1107071C = *mouseY;
                *dword_11070714 = tick;
                *dword_11070718 = *mouseX;
                *dword_11070720 = -1000000;
                *dword_11070724 = -1000000;
            }

            *dword_1106F6FC = a3 & 1;
            *dword_1106F700 = (a3 >> 1) & 1;
            break;
        }

        case WM_LBUTTONUP:
            dispatchMouseButtonEvent(16);
            break;

        case WM_LBUTTONDBLCLK:
            dispatchMouseButtonEvent(128);
            break;

        case WM_RBUTTONDOWN:
        {
            dispatchMouseButtonEvent(32);

            if (*dword_11070710)
            {
                if (tick - *dword_11070714 < GetDoubleClickTime() &&
                    abs(*mouseX - *dword_11070720) < 4 &&
                    abs(*mouseY - *dword_11070724) < 4)
                {
                    dispatchMouseButtonEvent(256);
                }

                *dword_11070724 = *mouseY;
                *dword_11070714 = tick;
                *dword_11070720 = *mouseX;
                *dword_11070718 = -1000000;
                *dword_1107071C = -1000000;
            }
            break;
        }

        case WM_RBUTTONUP:
            dispatchMouseButtonEvent(64);
            break;

        case WM_RBUTTONDBLCLK:
            dispatchMouseButtonEvent(256);
            break;

        case WM_MOUSEWHEEL:
            LiveZoom::OnWheel(GET_WHEEL_DELTA_WPARAM(static_cast<WPARAM>(a3)));
            break;

        default:
            break;
        }
    }

    // Keyboard
    if ((*dword_1106F6F0 & 2) != 0)
    {
        switch (a2)
        {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        {
            writeEventToRingBuffer('/KBD', a3 + 256, *mouseX, *mouseY);
            if (data.multiByteToWideCharOr)
                writeEventToRingBuffer('/UTF', a3 + 0x1000000, *mouseX, *mouseY);

            // Alt + UIToggleKey toggles the UI
            if (a3 == VK_MENU)
                altPressed = true;

            if (altPressed && a3 == uiToggleKey())
            {
                bool newState = !GetUIFilter().isEnabled();
                GetUIFilter().setEnabled(newState);

                // There is some difference for SS v1.0. Since it doesn't have multiByte function, I use it to disable crew check
                if (!data.multiByteToWideCharOr)
                    GetUIFilter().setCrewCheck(false);

                const int screenHeight = data.screenHeight;
                const int screenWidth = data.screenWidth;

                auto const addUiEventArea = data.addUiEventArea;
                auto const removeUiEventAreaSafe = data.removeUiEventAreaSafe;
                auto const addUiElement = data.addUiElement;
                auto const removeUiElement = data.removeUiElement;

                UiEventArea* area = new UiEventArea();
                area->tag = UIFilter::getCustomTag();
                area->x = 0;
                area->y = 0;
                area->width = screenWidth;
                area->height = screenHeight;
                area->flags = 0x85FF;
                area->flags_2 = 0x8020;
                addUiEventArea(area);

                UiStrategicMapElement* fake = new UiStrategicMapElement();
                memset(fake, 0, sizeof(*fake));
                fake->vtable = data.strategicMapUiVtable;
                fake->rightX = screenWidth - 1;
                fake->bottomY = screenHeight - 1;
                fake->uiEventArea = area;
                fake->var_24 = -1;
                fake->sprites = new uint16_t[screenWidth * screenHeight];
                fake->stride = screenWidth;
                fake->clipRight = screenWidth - 1;
                fake->clipBottom = screenHeight - 1;
                fake->dstBuf = fake->sprites;
                // Need to save pointer into a separate variable since the field will be zeroed before deleting memory
                uint8_t* const zoneBuffer = new uint8_t[screenWidth * screenHeight * 2];
                fake->zoneBuffer = zoneBuffer;
                fake->isMapLoaded = true;
                fake->type = UIFilter::getCustomType();
                addUiElement(fake, fake->type);

                fake->zoneBuffer = nullptr;
                fake->dstBuf = nullptr;
                removeUiEventAreaSafe(area);
                removeUiElement(fake);

                delete[] fake->sprites;
                delete[] zoneBuffer;
                delete area;
                delete fake;
            }

            break;
        }

        case WM_KEYUP:
        case WM_SYSKEYUP:
        {
            writeEventToRingBuffer('/KBD', a3 + 512, *mouseX, *mouseY);
            if (data.multiByteToWideCharOr)
                writeEventToRingBuffer('/UTF', a3 + 0x2000000, *mouseX, *mouseY);

            if (a3 == VK_MENU)
                altPressed = false;

            break;
        }

        case WM_CHAR:
        case WM_SYSCHAR:
        {
            writeEventToRingBuffer('/KBD', a3, *mouseX, *mouseY);

            if (!data.multiByteToWideCharOr)
                break;

            if (IsDBCSLeadByte((BYTE)a3))
            {
                *dword_11070728 = (unsigned char)a3;
            }
            else
            {
                const int lead = *dword_11070728;
                const int ch = multiByteToWideCharOr(
                    lead ? (((a3 & 0xFF) << 8) | lead) : (a3 & 0xFF));
                writeEventToRingBuffer('/UTF', ch, *mouseX, *mouseY);
                if (lead)
                    *dword_11070728 = 0;
            }
            break;
        }

        default:
            break;
        }
    }

    // Timer
    if ((*dword_1106F6F0 & 4) != 0 && a2 == 275)
        writeEventToRingBuffer('/TIM', a3, *mouseX, *mouseY);

    return 1;
}
