#include "pch.h"
#include "LeavePause.h"
#include "Log.h"
#include "types.h"

#include <algorithm>
#include <cstring>
#include <iterator>

// push 2500; call [Sleep]
static constexpr U8 kClosePause[]{ 0x68, 0xC4, 0x09, 0x00, 0x00, 0xFF, 0x15 };

// Not zero: dpwsockx.dll closes its sockets right after, with a zero linger time, which throws
// away whatever has not reached the other players yet.
static constexpr DWORD kShortPauseMs = 500;

namespace LeavePause
{
    // Changes the number and hooks nothing: the game can unload MultiCAD while DirectPlay is
    // connected, when a match starts in another video mode.
    bool Install(const uintptr_t dplayx)
    {
        const auto* const dos  = reinterpret_cast<const IMAGE_DOS_HEADER*>(dplayx);
        const auto* const nt   = reinterpret_cast<const IMAGE_NT_HEADERS*>(dplayx + dos->e_lfanew);
        const auto* const text = IMAGE_FIRST_SECTION(nt);

        U8* const begin = reinterpret_cast<U8*>(dplayx + text->VirtualAddress);
        U8* const end   = begin + text->Misc.VirtualSize;

        U8* const pause = std::search(begin, end, std::begin(kClosePause), std::end(kClosePause));
        if (pause == end
            || std::search(pause + 1, end, std::begin(kClosePause), std::end(kClosePause)) != end)
        {
            Log::Write("shorter pause when leaving: off, the pause was not found or is already short");
            return false;
        }

        DWORD oldProtect{};
        if (!VirtualProtect(pause + 1, sizeof(kShortPauseMs), PAGE_EXECUTE_READWRITE, &oldProtect))
            return false;

        std::memcpy(pause + 1, &kShortPauseMs, sizeof(kShortPauseMs));
        VirtualProtect(pause + 1, sizeof(kShortPauseMs), oldProtect, &oldProtect);

        return true;
    }
}
