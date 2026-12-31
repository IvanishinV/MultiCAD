#pragma once

#include <functional>
#include <vector>
#include <string>

#include "types.h"

enum class DetectionStatus
{
    NotDetected,
    NotCalculated,
    UnsupportedHash,
    Supported
};

struct HookSpec
{
    uintptr_t targetRva;
    uintptr_t detour;
};

struct PatchSpec
{
    uintptr_t targetRva;
    std::vector<uint8_t> data{};
    uintptr_t srcRva{ 0 };
    size_t size{ 0 };

    template <typename T>
    static std::vector<uint8_t> to_bytes(const T& value)
    {
        static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
        const uint8_t* begin = reinterpret_cast<const uint8_t*>(&value);
        return std::vector<uint8_t>(begin, begin + sizeof(T));
    }

    template <typename... Parts>
    static std::vector<uint8_t> concat(std::initializer_list<uint8_t> prefix, Parts&&... parts)
    {
        std::vector<uint8_t> result(prefix);
        (append(result, std::forward<Parts>(parts)), ...);
        return result;
    }

private:
    static void append(std::vector<uint8_t>& dst, const std::vector<uint8_t>& src)
    {
        dst.insert(dst.end(), src.begin(), src.end());
    }

    static void append(std::vector<uint8_t>& dst, std::initializer_list<uint8_t> src)
    {
        dst.insert(dst.end(), src.begin(), src.end());
    }

    template <typename T>
    static void append(std::vector<uint8_t>& dst, const T& value)
    {
        auto bytes = to_bytes(value);
        dst.insert(dst.end(), bytes.begin(), bytes.end());
    }
};

struct RelocateGapSpec
{
    uintptr_t   startOffset;    // offset from the mobule base
    uintptr_t   endOffset;      // offset from the module base, not included
    size_t      newSize;
};

class CodeEdit;

// A fix or an addition the game can do without. It is checked against the game's code, left out
// on its own where that differs, and has its line in the log.
struct FeatureSpec
{
    const char* name;

    // Returns what to log: "on", or "off, " and why.
    std::function<const char*(CodeEdit& code)> install;
};

enum class DllType
{
    Game,
    Menu,
    GameGulfWar,
    MenuGulfWar,
    GameBlackGold,
    MenuBlackGold,
    GameEurope2015,
    MenuEurope2015,
    GameBlackSea,
    MenuBlackSea,
    Unknown
};

constexpr const wchar_t* ToDllName(DllType type)
{
    switch (type)
    {
    // Not "game_dll"/"menu_dll": FMRM loads n2Game_FMRM.dll, Truth of War game.dll and menu.dll.
    case DllType::Game: return L"game";
    case DllType::Menu: return L"menu";
    case DllType::GameGulfWar: return L"gulfwar_gm";
    case DllType::MenuGulfWar: return L"gulfwar_mn";
    case DllType::GameBlackGold: return L"gwbggm";
    case DllType::MenuBlackGold: return L"gwbgmn";
    case DllType::GameEurope2015: return L"eugm";
    case DllType::MenuEurope2015: return L"eumn";
    case DllType::GameBlackSea: return L"bsgm";
    case DllType::MenuBlackSea: return L"bsmn";
    default:            return L"";
    }
}

struct ModuleInfo
{
    uintptr_t   base{};
    size_t      imageSize{};  // from PE header
    uintptr_t   relocVA{};
    size_t      relocSize{};

    GameVersion version{ GameVersion::UNKNOWN };
    DllType     type{ DllType::Unknown };

    bool valid() const
    {
        return base != 0 && version != GameVersion::UNKNOWN;
    }
};
