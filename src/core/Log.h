#pragma once

#include <string>

// What MultiCAD did, for bug reports. [Game] Log=1 writes it to multicad.log beside the
// game ini. The newest lines are kept in memory either way.
namespace Log
{
    // From DllMain, before anything else is logged: reading the ini takes the loader lock,
    // which a thread logging later must not wait for.
    void Open();
    void Close();

    // printf format, UTF-8, one line without its end. No lock and no heap, so it cannot hang
    // in a process that is closing or has crashed.
    void Write(const char* format, ...);

    // The lines kept in memory, oldest first, for a crash report.
    void WriteRecent(HANDLE file);

    // For Write: paths and ini values come in the local code page or as UTF-16.
    std::string Utf8(const std::string& ansi);
    std::string Utf8(const std::wstring& text);
}
