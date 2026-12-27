#include "pch.h"
#include "SaveMessage.h"

#include "Log.h"

#include <cstring>

// `mov eax, [edx+0E0h]` in the save command's handler: message 56 of intrtext.dat. Nothing else
// shows it, the results of a match are messages 33 to 36.
constexpr uintptr_t kMessageLoad = 0x7623E;

// cp1251, ~...~ are the game's own tags.
static constexpr char kWrong[] =
    "~plrcname V1~ \xe7\xe0\xea\xee\xed\xf7\xe8\xeb \xe8\xe3\xf0\xf3 \xf1\xee \xf1\xf7\xe5\xf2\xee\xec ~pushclr clr 5 \x01 V9 popclr~.";
static constexpr char kRight[] =
    "~plrcname V1~ \xf1\xee\xf5\xf0\xe0\xed\xe8\xeb \xe8\xe3\xf0\xf3 ~pushclr clr 5 \x01 V9 popclr~.";
static_assert(sizeof(kRight) <= sizeof(kWrong));

// The text is the game's own copy, read from the archive when the match starts.
static void __cdecl CorrectMessage(char* const text)
{
    if (std::strcmp(text, kWrong) == 0)
        std::memcpy(text, kRight, sizeof(kRight));
}

static __declspec(naked) void MessageStub()
{
    __asm
    {
        mov     eax, [edx + 0xE0]
        push    eax
        push    eax
        call    CorrectMessage
        add     esp, 4
        pop     eax
        ret
    }
}

namespace SaveMessage
{
    bool Install(GameGlobals& globals, const GameVersion version)
    {
        if (version != GameVersion::SS_V1_0
            && version != GameVersion::SS_HD_V1_1_RU
            && version != GameVersion::SS_HD_V1_1_EN)
        {
            Log::Write("save message fix: off, not needed in this game version");
            return false;
        }

        static constexpr U8 kExpected[]{ 0x8B, 0x82, 0xE0, 0x00, 0x00, 0x00 };

        U8* const site = globals.getPtr<U8>(kMessageLoad);
        if (std::memcmp(site, kExpected, sizeof(kExpected)) != 0)
        {
            Log::Write("save message fix: off, the game code does not match");
            return false;
        }

        DWORD oldProtect{};
        if (!VirtualProtect(site, sizeof(kExpected), PAGE_EXECUTE_READWRITE, &oldProtect))
            return false;

        site[0] = 0xE8;
        *reinterpret_cast<int32_t*>(site + 1) = static_cast<int32_t>(
            reinterpret_cast<intptr_t>(&MessageStub) - reinterpret_cast<intptr_t>(site) - 5);
        site[5] = 0x90;

        VirtualProtect(site, sizeof(kExpected), oldProtect, &oldProtect);
        FlushInstructionCache(GetCurrentProcess(), site, sizeof(kExpected));

        return true;
    }
}
