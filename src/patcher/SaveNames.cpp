#include "pch.h"
#include "SaveNames.h"

#include "Log.h"

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <string>

// What pushad leaves at the top of the stack.
struct SavedRegisters
{
    U32 edi, esi, ebp, esp, ebx, edx, ecx, eax;
};

// One set per game dll build. The site copies the save's ID, then its name up to a zero,
// into two buffers on the stack; the name's is 256 bytes long.
struct NameReaderLayout
{
    uintptr_t site;
    uintptr_t accept;           // hands both to the save command
    uintptr_t skip;             // on to the next order in the packet

    U32 SavedRegisters::* position;     // in the packet
    size_t length;              // [esp+N]: bytes in the packet, right after the pointer to it
    size_t id;                  // [esp+N]
    size_t name;                // [esp+N]

    // 1.2, Gold and Gold HD convert the name from UTF-8 to open the file. The others
    // pass its bytes as they are.
    bool converted;
};

// Resource War v2.3 and v2.4, RWG, Black Sea and Europe 2015.
static constexpr NameReaderLayout kReaderRw
{
    0x000817A4, 0x000817E1, 0x00081823,
    &SavedRegisters::ebp, 0x1C8, 0x2C, 0xBC, false,
};

static constexpr NameReaderLayout kReaderBlackGold
{
    0x00081774, 0x000817B1, 0x000817F3,
    &SavedRegisters::ebp, 0x1C8, 0x2C, 0xBC, false,
};

// v2.2, Hidden Stroke 2, FMRM and Gulf War.
static constexpr NameReaderLayout kReaderSs2
{
    0x00084324, 0x00084361, 0x000843A3,
    &SavedRegisters::ebp, 0x1C8, 0x2C, 0xBC, false,
};

static constexpr NameReaderLayout kReaderSsV10
{
    0x0005041B, 0x00050443, 0x0005068B,
    &SavedRegisters::esi, 0x154, 0x38, 0x48, false,
};

static constexpr NameReaderLayout kReaderSsV12
{
    0x0005E9F7, 0x0005EA1F, 0x0005ED26,
    &SavedRegisters::esi, 0x154, 0x38, 0x48, true,
};

static constexpr NameReaderLayout kReaderGoldEn
{
    0x0005C5CD, 0x0005C5F5, 0x0005C8FC,
    &SavedRegisters::esi, 0x154, 0x38, 0x48, true,
};

static constexpr NameReaderLayout kReaderGoldDeRu
{
    0x0005EC29, 0x0005EC51, 0x0005EF58,
    &SavedRegisters::esi, 0x154, 0x38, 0x48, true,
};

static constexpr NameReaderLayout kReaderGoldFr
{
    0x0005ED1C, 0x0005ED47, 0x0005F051,
    &SavedRegisters::esi, 0x254, 0x38, 0x148, true,
};

static const NameReaderLayout* ReaderLayoutFor(const GameVersion version)
{
    switch (version)
    {
    case GameVersion::SS_RW_V2_3:
    case GameVersion::SS_RW_V2_4:
    case GameVersion::SS_BLACK_SEA:
    case GameVersion::SS_EUROPE_2015:
        return &kReaderRw;

    case GameVersion::SS_BLACK_GOLD:
        return &kReaderBlackGold;

    case GameVersion::SS_2:
    case GameVersion::HS_2:
    case GameVersion::FMRM_2_1_5_3:
        return &kReaderSs2;

    case GameVersion::SS_V1_0:
    case GameVersion::SS_HD_V1_1_RU:
    case GameVersion::SS_HD_V1_1_EN:
        return &kReaderSsV10;

    case GameVersion::SS_V1_2:
        return &kReaderSsV12;

    case GameVersion::SS_GOLD_EN:
    case GameVersion::SS_GOLD_HD_1_2_RU:
    case GameVersion::SS_GOLD_HD_1_2_INT:
        return &kReaderGoldEn;

    case GameVersion::SS_GOLD_DE:
    case GameVersion::SS_GOLD_RU:
        return &kReaderGoldDeRu;

    case GameVersion::SS_GOLD_FR:
        return &kReaderGoldFr;

    default:
        return nullptr;
    }
}

static constexpr size_t kIdSize        = 16;
static constexpr size_t kExtensionSize = 4;

// Longer than any name the games or AutoSave make. The path has to fit 252 bytes.
static constexpr size_t kMaxName = 128;

// Read by the stub, which reaches them by name.
static const NameReaderLayout* g_layout{ nullptr };
static void* g_acceptName{ nullptr };
static void* g_skipSave{ nullptr };

static bool IsForbidden(const wchar_t c)
{
    return c < 0x20 || std::wcschr(L"\\/:*?\"<>|", c) != nullptr;
}

// Whether the game can create a file with this name in this PC's code page.
static bool Opens(const std::string& name, const bool converted)
{
    std::string ansi = name;

    if (converted)
    {
        std::wstring wide(name.size(), L'\0');
        wide.resize(MultiByteToWideChar(CP_UTF8, 0, name.data(), static_cast<int>(name.size()),
                                        wide.data(), static_cast<int>(wide.size())));

        // The game's own call: a letter the code page lacks becomes "?" or the nearest one it has.
        ansi.resize(name.size() * 2);
        ansi.resize(WideCharToMultiByte(CP_ACP, WC_COMPOSITECHECK | WC_DISCARDNS | WC_DEFAULTCHAR,
                                        wide.data(), static_cast<int>(wide.size()),
                                        ansi.data(), static_cast<int>(ansi.size()), "?", nullptr));
    }

    std::wstring file(ansi.size(), L'\0');
    file.resize(MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, ansi.data(), static_cast<int>(ansi.size()),
                                    file.data(), static_cast<int>(file.size())));

    return !file.empty() && std::none_of(file.begin(), file.end(), IsForbidden);
}

static void ReplaceForbidden(std::string& name)
{
    for (char& c : name)
    {
        if (IsForbidden(static_cast<unsigned char>(c)))
            c = '_';
    }
}

// CON, NUL and the like are devices with any extension.
static bool IsDeviceName(const std::string& name)
{
    std::string base = name.substr(0, name.find('.'));
    base.resize(base.find_last_not_of(' ') + 1);

    for (const char* const device : { "CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$" })
    {
        if (_stricmp(base.c_str(), device) == 0)
            return true;
    }

    return base.size() == 4 && base[3] >= '1' && base[3] <= '9'
        && (_strnicmp(base.c_str(), "COM", 3) == 0 || _strnicmp(base.c_str(), "LPT", 3) == 0);
}

// False for bytes that are not a save's name: every version sends the extension with it.
static bool FitForFile(std::string& name, const bool converted)
{
    if (name.size() < kExtensionSize)
        return false;

    const std::string extension = name.substr(name.size() - kExtensionSize);
    if (_stricmp(extension.c_str(), ".sms") != 0 && _stricmp(extension.c_str(), ".sss") != 0)
        return false;

    std::string stem = name.substr(0, name.size() - kExtensionSize);
    ReplaceForbidden(stem);

    // The message about the save is drawn as UTF-8, which bytes of another kind can crash.
    const int  size = static_cast<int>(stem.size());
    const bool utf8 = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, stem.data(), size, nullptr, 0) > 0;

    if (!stem.empty() && (!utf8 || !Opens(stem, converted)))
    {
        stem = SaveNames::ToAscii(stem);
        ReplaceForbidden(stem);
    }

    if (IsDeviceName(stem))
        stem.insert(0, 1, '_');

    if (size_t end = kMaxName - kExtensionSize; stem.size() > end)
    {
        // Not in the middle of a letter.
        while (end > 0 && (static_cast<unsigned char>(stem[end]) & 0xC0) == 0x80)
            --end;

        stem.resize(end);
    }

    name = stem + extension;

    return true;
}

static __declspec(noinline) bool __cdecl ReadSaveName(SavedRegisters* const registers)
{
    const NameReaderLayout& layout = *g_layout;

    U8* const stack        = reinterpret_cast<U8*>(registers->esp);
    const S32 length       = *reinterpret_cast<const S32*>(stack + layout.length);
    const char* const data = *reinterpret_cast<const char* const*>(stack + layout.length - 4);
    U32& position          = registers->*layout.position;

    const char* const begin = data + position;
    const char* const end   = data + length;

    // The game reads on past the packet, which ends its loop just the same.
    if (end - begin <= static_cast<ptrdiff_t>(kIdSize))
    {
        position = static_cast<U32>(length);
        return false;
    }

    const char* const text = begin + kIdSize;
    const char* const zero = std::find(text, end, '\0');

    // The other PCs must go on from the same byte, whatever becomes of the name here.
    position = static_cast<U32>(zero == end ? length : zero + 1 - data);
    if (zero == end)
        return false;

    try
    {
        std::string name(text, zero);
        if (!FitForFile(name, layout.converted))
            return false;

        std::memcpy(stack + layout.id, begin, kIdSize);
        std::memcpy(stack + layout.name, name.c_str(), name.size() + 1);
    }
    catch (...)
    {
        return false;
    }

    return true;
}

static __declspec(naked) void NameReaderStub()
{
    __asm
    {
        pushad
        push    esp
        call    ReadSaveName
        add     esp, 4
        test    al, al
        popad
        jz      skip
        jmp     dword ptr [g_acceptName]
    skip:
        jmp     dword ptr [g_skipSave]
    }
}

namespace SaveNames
{
    bool Install(GameGlobals& globals, const GameVersion version)
    {
        const NameReaderLayout* const layout = ReaderLayoutFor(version);
        if (layout == nullptr)
        {
            Log::Write("save name check: off, not available for this game version");
            return false;
        }

        // mov edx, [esp+1C4h]; lea ecx, [esp+2Ch]
        static constexpr U8 kExpectedSs2[]{ 0x8B, 0x94, 0x24, 0xC4, 0x01, 0x00, 0x00, 0x8D, 0x4C, 0x24, 0x2C };
        // lea ecx, [esp+38h]; mov edx, 10h
        static constexpr U8 kExpectedSs1[]{ 0x8D, 0x4C, 0x24, 0x38, 0xBA, 0x10, 0x00, 0x00, 0x00 };

        U8* const site = globals.getPtr<U8>(layout->site);
        if (std::memcmp(site, kExpectedSs2, sizeof(kExpectedSs2)) != 0
            && std::memcmp(site, kExpectedSs1, sizeof(kExpectedSs1)) != 0)
        {
            Log::Write("save name check: off, the game code does not match");
            return false;
        }

        g_layout     = layout;
        g_acceptName = globals.getPtr<void>(layout->accept);
        g_skipSave   = globals.getPtr<void>(layout->skip);

        constexpr size_t kJumpSize = 5;

        DWORD oldProtect{};
        if (!VirtualProtect(site, kJumpSize, PAGE_EXECUTE_READWRITE, &oldProtect))
            return false;

        site[0] = 0xE9;
        *reinterpret_cast<int32_t*>(site + 1) = static_cast<int32_t>(
            reinterpret_cast<intptr_t>(&NameReaderStub) - reinterpret_cast<intptr_t>(site) - static_cast<intptr_t>(kJumpSize));

        VirtualProtect(site, kJumpSize, oldProtect, &oldProtect);
        FlushInstructionCache(GetCurrentProcess(), site, kJumpSize);

        return true;
    }

    // The games draw text as UTF-8, and most crash on bytes that are not, but open files
    // by the same bytes as ANSI. Only ASCII is right for both.
    std::string ToAscii(const std::string& text)
    {
        // U+0430 to U+044F
        static constexpr const char* kCyrillic[]
        {
            "a", "b", "v", "g", "d", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p",
            "r", "s", "t", "u", "f", "x", "ts", "ch", "sh", "shch", "", "y", "", "e", "yu", "ya",
        };

        const int size = static_cast<int>(text.size());
        std::wstring wide(text.size(), L'\0');

        int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, wide.data(), size);
        if (length <= 0)
            length = MultiByteToWideChar(CP_ACP, 0, text.data(), size, wide.data(), size);

        wide.resize(static_cast<size_t>(std::max(length, 0)));

        std::string ascii;
        for (const wchar_t c : wide)
        {
            const bool    upper = c >= 0x0410 && c < 0x0430;
            const wchar_t lower = upper ? static_cast<wchar_t>(c + 0x20) : c;

            if (lower >= 0x0430 && lower < 0x0450)
            {
                std::string latin = kCyrillic[lower - 0x0430];
                if (upper && !latin.empty())
                    latin[0] = static_cast<char>(latin[0] - 'a' + 'A');

                ascii += latin;
            }
            else
            {
                constexpr UINT kUsAscii = 20127;

                char fit = '_';
                if (WideCharToMultiByte(kUsAscii, 0, &c, 1, &fit, 1, "_", nullptr) != 1)
                    fit = '_';

                ascii += fit;
            }
        }

        return ascii;
    }
}
