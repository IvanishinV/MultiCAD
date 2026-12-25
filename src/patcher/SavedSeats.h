#pragma once

#include "GameGlobals.h"
#include "types.h"

// When this machine hosts a saved game, a returning player gets the seat saved under their
// name, else the seat their own save was written from, else any free seat of the save. So a
// copy of anyone's save will do, and only the host needs MultiCAD.
namespace SavedSeats
{
    // At every menu dll load. Guarded on the version and the code it hooks.
    bool Install(GameGlobals& globals, GameVersion version);
}
