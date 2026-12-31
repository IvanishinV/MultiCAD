#pragma once

#include "PatchTypes.h"
#include "types.h"

#include <string>

// A multiplayer save travels as an order, and every PC writes the file under the name in it.
// The game checks that name only where it is typed: one the PC cannot create a file with
// (cut short, CON, Russian on a non-Russian Windows) puts up an error box and stops the match.
namespace SaveNames
{
    // What pushad leaves at the top of the stack.
    struct SavedRegisters
    {
        U32 edi, esi, ebp, esp, ebx, edx, ecx, eax;
    };

    // The site copies the save's ID, then its name up to a zero, into two buffers on the
    // stack; the name's is 256 bytes long.
    struct Layout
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

    // Replaces the reader's copy of the name: makes it fit for a file on this PC, or skips
    // the save if the packet holds no name.
    FeatureSpec Feature(const Layout& layout);

    // UTF-8, or the local code page if it is not UTF-8, spelled in Latin letters.
    std::string ToAscii(const std::string& text);
}
