#include "pch.h"
#include "Log.h"

#include "GameIni.h"
#include "version.h"

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <string>

namespace
{
    constexpr size_t kLineBytes    = 1024;
    constexpr size_t kRecentBytes  = 32 * 1024;     // a few hundred lines; a power of two, see Remember
    constexpr DWORD  kMaxFileBytes = 1024 * 1024;

    HANDLE              g_file{ INVALID_HANDLE_VALUE };
    char                g_recent[kRecentBytes];
    std::atomic<size_t> g_remembered{ 0 };          // bytes ever written; may wrap

    void Remember(const char* const text, const size_t length)
    {
        const size_t start = g_remembered.fetch_add(length);
        for (size_t i = 0; i < length; ++i)
            g_recent[(start + i) % kRecentBytes] = text[i];
    }

    // Only these: the ini also holds the game's own entries and the install id.
    constexpr const char* kSettings[] = {
        "Resolution", "FullScreen", "Borderless", "Scaling", "SmoothScaling", "UIToggleKey",
        "ScrollPacing", "ZoomIn", "ZoomOut", "ZoomSteps", "ZoomFilter", "AutoSaveMinutes",
        "StatsUrl", "LobbyUrl",
    };

    // A query can carry a key, and players post their logs in public.
    std::string WithoutQuery(const std::string& value)
    {
        const size_t query = value.find('?');
        return query == std::string::npos ? value : value.substr(0, query) + "?...";
    }

    std::string ModulePath(const HMODULE module)
    {
        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(module, path, MAX_PATH);
        return Log::Utf8(std::wstring(path));
    }

    // GetVersionEx reports Windows 8 to a program without a manifest.
    std::string SystemName()
    {
        const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        if (ntdll == nullptr)
            return "unknown Windows";

        std::string name = "Windows";

        using GetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
        if (const auto getVersion = reinterpret_cast<GetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion")))
        {
            OSVERSIONINFOW version{};
            version.dwOSVersionInfoSize = sizeof(version);
            getVersion(&version);

            char text[64];
            std::snprintf(text, sizeof(text), " %lu.%lu.%lu",
                          version.dwMajorVersion, version.dwMinorVersion, version.dwBuildNumber);
            name += text;
        }

        using GetWineVersionFn = const char*(__cdecl*)();
        if (const auto wineVersion = reinterpret_cast<GetWineVersionFn>(GetProcAddress(ntdll, "wine_get_version")))
            name += std::string(", Wine ") + wineVersion();

        return name;
    }

    void OpenFile()
    {
        const std::string dir = GameIni::Dir();
        if (dir.empty() || GameIni::Read("Game", "Log") != "1")
            return;

        const std::string path = dir + "\\multicad.log";

        WIN32_FILE_ATTRIBUTE_DATA found{};
        const bool full = GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &found)
            && (found.nFileSizeHigh != 0 || found.nFileSizeLow > kMaxFileBytes);

        // Append access writes each line whole at the end: two copies of the game can share a folder.
        g_file = CreateFileA(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                             full ? CREATE_ALWAYS : OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (g_file == INVALID_HANDLE_VALUE)
            Log::Write("multicad.log could not be opened, error %lu", GetLastError());
    }
}

namespace Log
{
    void Open()
    {
        OpenFile();

        SYSTEMTIME now{};
        GetLocalTime(&now);

        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&g_file), &self);

        Write("---- MultiCAD " MULTICAD_VERSION_STR " loaded on %04u-%02u-%02u, %s",
              now.wYear, now.wMonth, now.wDay, SystemName().c_str());
        Write("dll: %s", ModulePath(self).c_str());
        Write("exe: %s", ModulePath(nullptr).c_str());
        Write("ini: %s", Utf8(GameIni::Path()).c_str());

        for (const char* const key : kSettings)
        {
            const std::string value = GameIni::Read("Game", key);
            if (!value.empty())
                Write("setting %s=%s", key, Utf8(WithoutQuery(value)).c_str());
        }
    }

    void Close()
    {
        Write("MultiCAD unloaded");

        if (g_file != INVALID_HANDLE_VALUE)
            CloseHandle(g_file);
        g_file = INVALID_HANDLE_VALUE;
    }

    void Write(const char* const format, ...)
    {
        constexpr size_t kLineEnd = 3;   // "\r\n" and the terminator

        SYSTEMTIME now{};
        GetLocalTime(&now);

        char line[kLineBytes];
        size_t length = static_cast<size_t>(std::snprintf(line, sizeof(line), "%02u:%02u:%02u.%03u  ",
                                                          now.wHour, now.wMinute, now.wSecond, now.wMilliseconds));

        const size_t room = sizeof(line) - length - kLineEnd;

        va_list args;
        va_start(args, format);
        const int text = std::vsnprintf(line + length, room + 1, format, args);
        va_end(args);

        if (text > 0)
        {
            char* const begin = line + length;
            length += std::min(static_cast<size_t>(text), room);
            std::replace(begin, line + length, '\n', ' ');     // the error messages have several lines
        }

        line[length++] = '\r';
        line[length++] = '\n';
        line[length]   = '\0';

        Remember(line, length);

        if (g_file != INVALID_HANDLE_VALUE)
        {
            DWORD written = 0;
            WriteFile(g_file, line, static_cast<DWORD>(length), &written, nullptr);
        }

#ifdef _DEBUG
        char message[kLineBytes + 16];
        std::snprintf(message, sizeof(message), "[MultiCAD] %s", line);
        OutputDebugStringA(message);
#endif
    }

    void WriteRecent(const HANDLE file)
    {
        const size_t end = g_remembered.load();

        DWORD written = 0;
        if (end <= kRecentBytes)
        {
            WriteFile(file, g_recent, static_cast<DWORD>(end), &written, nullptr);
            return;
        }

        // The oldest line is partly overwritten: start after it.
        size_t start = end - kRecentBytes;
        while (start < end && g_recent[start % kRecentBytes] != '\n')
            ++start;
        ++start;

        const size_t first = start % kRecentBytes;
        const size_t last  = end % kRecentBytes;
        if (first >= last)
        {
            WriteFile(file, g_recent + first, static_cast<DWORD>(kRecentBytes - first), &written, nullptr);
            WriteFile(file, g_recent, static_cast<DWORD>(last), &written, nullptr);
        }
        else
        {
            WriteFile(file, g_recent + first, static_cast<DWORD>(last - first), &written, nullptr);
        }
    }

    std::string Utf8(const std::string& ansi)
    {
        const int size = MultiByteToWideChar(CP_ACP, 0, ansi.data(), static_cast<int>(ansi.size()), nullptr, 0);
        if (size <= 0)
            return {};

        std::wstring wide(static_cast<size_t>(size), L'\0');
        MultiByteToWideChar(CP_ACP, 0, ansi.data(), static_cast<int>(ansi.size()), wide.data(), size);
        return Utf8(wide);
    }

    std::string Utf8(const std::wstring& text)
    {
        const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                             nullptr, 0, nullptr, nullptr);
        if (size <= 0)
            return {};

        std::string utf8(static_cast<size_t>(size), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), utf8.data(), size,
                            nullptr, nullptr);
        return utf8;
    }
}
