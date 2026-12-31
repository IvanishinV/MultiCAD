#pragma once

#include "PatchTypes.h"
#include "types.h"

// When this machine hosts a saved game, a returning player gets the seat saved under their
// name, else the seat their own save was written from, else any free seat of the save. So a
// copy of anyone's save will do, and only the host needs MultiCAD.
namespace SavedSeats
{
    // Data, and an operand in the code that names it, which vouches for it.
    struct DataRef
    {
        uintptr_t operand;
        uintptr_t address;
    };

    struct Layout
    {
        // The host's packet dispatch: a call, or in Gold EN and FR a jump, to join.
        uintptr_t joinCall;
        uintptr_t join;             // cdecl; seats a player where their packet asks

        DataRef savedGame;          // byte, hosting a save
        DataRef slots;              // the lobby's: DPID at +0, 0 = free
        DataRef seatMask;           // the save's: bit n = seat n may be taken again
        DataRef names;              // the save's, by seat
        DataRef colours;            // RGB, by lobby colour index
        DataRef savedGameFile;      // where the menu unpacks the save when the host opens it

        S32  forces;                // in a player's record in the save
        bool joinTakesLength;
    };

    FeatureSpec Feature(const Layout& layout);
}
