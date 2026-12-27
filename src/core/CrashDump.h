#pragma once

// When the game crashes, saves a minidump and the newest log lines to multicad_crashes\
// beside the game ini. Nothing is sent anywhere.
namespace CrashDump
{
    // When MultiCAD loads.
    void Install();

    // When a game or menu dll loads: one that was loaded before MultiCAD puts an older filter
    // back when it unloads.
    void Rearm();

    // When MultiCAD unloads.
    void Uninstall();

    // Whether to tell the player where the report is. Not in exclusive fullscreen, where the
    // message could be hidden behind the game.
    void SetMessageVisible(bool visible);
}
