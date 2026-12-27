#include "pch.h"
#include "CrashDump.h"

#include "GameIni.h"
#include "Log.h"
#include "version.h"

#include <dbghelp.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>

namespace
{
    constexpr DWORD kStartLimitMs = 2000;
    constexpr DWORD kWriteLimitMs = 15000;
    constexpr ULONG kSpareStack   = 16 * 1024;      // for OnCrash after a stack overflow
    constexpr int   kMaxReports   = 5;
    constexpr size_t kPathChars   = MAX_PATH + 64;

    // The dlls of the game save the current filter when they load and call it later, and the
    // game can unload MultiCAD in between. So the filter is this block, which is never freed.
    struct Stub
    {
        uint8_t                      code[16];
        LPTOP_LEVEL_EXCEPTION_FILTER handler;       // null once MultiCAD is gone
    };

    Stub*                        g_stub{ nullptr };
    LPTOP_LEVEL_EXCEPTION_FILTER g_previous{ nullptr };

    using IsShuttingDownFn = BOOLEAN(NTAPI*)();
    IsShuttingDownFn g_isShuttingDown{ nullptr };

    // Filled while the heap can still be trusted.
    wchar_t   g_reportDirs[2][kPathChars];
    wchar_t   g_gameDir[MAX_PATH];                  // of the exe, with the trailing slash
    ULONG_PTR g_ownBase{ 0 };
    bool      g_messageVisible{ true };

    volatile LONG g_crashedThread{ 0 };
    volatile LONG g_claimed{ 0 };                   // the report is written once, by either thread
    DWORD         g_writerThread{ 0 };
    HANDLE        g_started{ nullptr };
    HANDLE        g_written{ nullptr };

    LPTOP_LEVEL_EXCEPTION_FILTER Entry()
    {
        return reinterpret_cast<LPTOP_LEVEL_EXCEPTION_FILTER>(g_stub);
    }

    bool IsExecutable(const void* const code)
    {
        constexpr DWORD kExecutable = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;

        MEMORY_BASIC_INFORMATION memory{};
        return code != nullptr
            && VirtualQuery(code, &memory, sizeof(memory)) != 0
            && memory.State == MEM_COMMIT
            && (memory.Protect & kExecutable) != 0;
    }

    const char* CodeName(const DWORD code)
    {
        switch (code)
        {
        case EXCEPTION_ACCESS_VIOLATION:      return "access violation";
        case EXCEPTION_STACK_OVERFLOW:        return "stack overflow";
        case EXCEPTION_INT_DIVIDE_BY_ZERO:    return "division by zero";
        case EXCEPTION_ILLEGAL_INSTRUCTION:   return "illegal instruction";
        case EXCEPTION_PRIV_INSTRUCTION:      return "privileged instruction";
        case EXCEPTION_BREAKPOINT:            return "breakpoint";
        case EXCEPTION_IN_PAGE_ERROR:         return "read error on a mapped file";
        case 0xE06D7363:                      return "C++ exception";
        default:                              return "exception";
        }
    }

    // As dll+offset: the offset is the same in every run, and in the disassembler.
    void DescribeAddress(const void* const address, char* const out, const size_t size)
    {
        HMODULE module = nullptr;
        wchar_t path[MAX_PATH]{};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                static_cast<LPCWSTR>(address), &module)
            || GetModuleFileNameW(module, path, MAX_PATH) == 0)
        {
            std::snprintf(out, size, "0x%08lX, outside every dll", static_cast<unsigned long>(reinterpret_cast<ULONG_PTR>(address)));
            return;
        }

        const wchar_t* const slash = wcsrchr(path, L'\\');

        char name[3 * MAX_PATH]{};
        WideCharToMultiByte(CP_UTF8, 0, slash != nullptr ? slash + 1 : path, -1, name, sizeof(name), nullptr, nullptr);

        std::snprintf(out, size, "%s+0x%lX", name,
                      static_cast<unsigned long>(reinterpret_cast<ULONG_PTR>(address) - reinterpret_cast<ULONG_PTR>(module)));
    }

    void LogCrash(const EXCEPTION_POINTERS& info)
    {
        const EXCEPTION_RECORD& record  = *info.ExceptionRecord;
        const CONTEXT&          context = *info.ContextRecord;

        char where[1024];
        DescribeAddress(record.ExceptionAddress, where, sizeof(where));

        char access[64] = "";
        if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2)
        {
            const ULONG_PTR kind = record.ExceptionInformation[0];
            std::snprintf(access, sizeof(access), " %s 0x%08lX",
                          kind == 0 ? "reading" : kind == 1 ? "writing" : "executing",
                          static_cast<unsigned long>(record.ExceptionInformation[1]));
        }

        SYSTEMTIME now{};
        GetLocalTime(&now);

        Log::Write("---- crash on %04u-%02u-%02u, MultiCAD " MULTICAD_VERSION_STR, now.wYear, now.wMonth, now.wDay);
        Log::Write("%s (0x%08lX)%s at %s, thread %lu", CodeName(record.ExceptionCode),
                   record.ExceptionCode, access, where, static_cast<DWORD>(g_crashedThread));
        Log::Write("eax=%08lX ebx=%08lX ecx=%08lX edx=%08lX esi=%08lX edi=%08lX ebp=%08lX esp=%08lX eip=%08lX",
                   context.Eax, context.Ebx, context.Ecx, context.Edx, context.Esi, context.Edi,
                   context.Ebp, context.Esp, context.Eip);
    }

    // The game's data is wanted, the system's is not, and MultiCAD's is 50 MB of screen buffers.
    bool WantsData(const MINIDUMP_MODULE_CALLBACK& module)
    {
        return module.BaseOfImage != g_ownBase
            && module.FullPath != nullptr
            && _wcsnicmp(module.FullPath, g_gameDir, wcslen(g_gameDir)) == 0;
    }

    BOOL CALLBACK ChooseContents(PVOID, const PMINIDUMP_CALLBACK_INPUT input, const PMINIDUMP_CALLBACK_OUTPUT output)
    {
        switch (input->CallbackType)
        {
        case IncludeThreadCallback:
            return input->IncludeThread.ThreadId != g_writerThread;

        case ModuleCallback:
            if (!WantsData(input->Module))
                output->ModuleWriteFlags &= ~static_cast<ULONG>(ModuleWriteDataSeg);
            return TRUE;

        case IncludeModuleCallback:
        case ThreadCallback:
        case ThreadExCallback:
            return TRUE;

        default:
            return FALSE;
        }
    }

    // Zero, or why there is no dump.
    DWORD WriteDump(const wchar_t* const path, EXCEPTION_POINTERS* const info)
    {
        // By full path: games ship their own old copies of system dlls.
        wchar_t library[MAX_PATH + 16]{};
        if (GetSystemDirectoryW(library, MAX_PATH) == 0)
            return GetLastError();
        wcscat_s(library, L"\\dbghelp.dll");

        const HMODULE dbghelp = LoadLibraryExW(library, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (dbghelp == nullptr)
            return GetLastError();

        const auto writeDump = reinterpret_cast<decltype(&MiniDumpWriteDump)>(GetProcAddress(dbghelp, "MiniDumpWriteDump"));
        const auto symInitialize = reinterpret_cast<decltype(&SymInitializeW)>(GetProcAddress(dbghelp, "SymInitializeW"));
        if (writeDump == nullptr)
            return ERROR_PROC_NOT_FOUND;

        const HANDLE file = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return GetLastError();

        MINIDUMP_EXCEPTION_INFORMATION exception{};
        exception.ThreadId          = static_cast<DWORD>(g_crashedThread);
        exception.ExceptionPointers = info;
        exception.ClientPointers    = FALSE;

        MINIDUMP_CALLBACK_INFORMATION callback{};
        callback.CallbackRoutine = &ChooseContents;

        constexpr auto kFull = static_cast<MINIDUMP_TYPE>(
            MiniDumpWithDataSegs | MiniDumpWithIndirectlyReferencedMemory
            | MiniDumpWithUnloadedModules | MiniDumpWithThreadInfo);

        const HANDLE process = GetCurrentProcess();

        const auto write = [&](const MINIDUMP_TYPE type, MINIDUMP_CALLBACK_INFORMATION* const contents)
        {
            SetFilePointer(file, 0, nullptr, FILE_BEGIN);
            SetEndOfFile(file);
            return writeDump(process, GetCurrentProcessId(), file, type, &exception, nullptr, contents) != FALSE;
        };

        // Wine's cannot always start the symbol handler it needs by itself. Stacks and registers
        // alone survive more kinds of damage.
        const bool written = write(kFull, &callback)
            || (symInitialize != nullptr && symInitialize(process, nullptr, FALSE) && write(kFull, &callback))
            || write(MiniDumpNormal, nullptr);
        const DWORD error = written ? ERROR_SUCCESS : GetLastError();

        CloseHandle(file);
        if (!written)
            DeleteFileW(path);

        // The last error may not be set.
        return written || error != ERROR_SUCCESS ? error : ERROR_GEN_FAILURE;
    }

    // The names sort by date.
    void DeleteOldReports(const wchar_t* const dir)
    {
        for (;;)
        {
            wchar_t path[2 * kPathChars];
            std::swprintf(path, std::size(path), L"%ls\\crash *.txt", dir);

            WIN32_FIND_DATAW found{};
            const HANDLE search = FindFirstFileW(path, &found);
            if (search == INVALID_HANDLE_VALUE)
                return;

            int     count = 0;
            wchar_t oldest[MAX_PATH]{};
            do
            {
                if (count++ == 0 || wcscmp(found.cFileName, oldest) < 0)
                    wcscpy_s(oldest, found.cFileName);
            }
            while (FindNextFileW(search, &found));
            FindClose(search);

            if (count <= kMaxReports)
                return;

            std::swprintf(path, std::size(path), L"%ls\\%ls", dir, oldest);
            if (!DeleteFileW(path))
                return;

            wcscpy_s(wcsrchr(path, L'.'), 5, L".dmp");
            DeleteFileW(path);
        }
    }

    void ShowMessage(const wchar_t* const base, const bool dumped)
    {
        wchar_t text[2 * kPathChars + 512];
        std::swprintf(text, std::size(text),
                      L"The game crashed. MultiCAD saved a report:\n\n%ls.txt%ls%ls\n\n"
                      L"To help fix it, attach %ls to an issue at\nhttps://github.com/IvanishinV/MultiCAD/issues",
                      base, dumped ? L"\n" : L"", dumped ? L"and the .dmp file beside it" : L"",
                      dumped ? L"both files" : L"the file");

        ClipCursor(nullptr);
        MessageBoxW(nullptr, text, L"MultiCAD", MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND);
    }

    void WriteReport(EXCEPTION_POINTERS* const info)
    {
        LogCrash(*info);

        SYSTEMTIME now{};
        GetLocalTime(&now);

        for (const wchar_t* const dir : g_reportDirs)
        {
            if (dir[0] == L'\0')
                continue;

            CreateDirectoryW(dir, nullptr);

            wchar_t base[kPathChars + 64];
            std::swprintf(base, std::size(base), L"%ls\\crash %04u-%02u-%02u %02u-%02u-%02u %lu", dir,
                          now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, GetCurrentProcessId());

            wchar_t path[kPathChars + 72];
            std::swprintf(path, std::size(path), L"%ls.txt", base);

            const HANDLE text = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (text == INVALID_HANDLE_VALUE)
                continue;   // a game folder that cannot be written to

            // Before the dump, which is likelier to fail.
            Log::WriteRecent(text);

            std::swprintf(path, std::size(path), L"%ls.dmp", base);
            const DWORD error = WriteDump(path, info);
            if (error != ERROR_SUCCESS)
            {
                char note[64];
                const int length = std::snprintf(note, sizeof(note), "No dump, error %lu\r\n", error);
                DWORD written = 0;
                WriteFile(text, note, static_cast<DWORD>(length), &written, nullptr);
            }
            CloseHandle(text);

            SetEvent(g_written);

            DeleteOldReports(dir);
            if (g_messageVisible)
                ShowMessage(base, error == ERROR_SUCCESS);
            return;
        }

        SetEvent(g_written);
    }

    bool Claim()
    {
        return InterlockedExchange(&g_claimed, 1) == 0;
    }

    DWORD WINAPI WriterThread(void* const info)
    {
        g_writerThread = GetCurrentThreadId();
        if (Claim())
        {
            SetEvent(g_started);
            WriteReport(static_cast<EXCEPTION_POINTERS*>(info));
        }
        return 0;
    }

    // On another thread: the crashed one may have no stack left, and a dump of the thread that
    // writes it is unreliable. A new thread needs the loader lock, though. If it does not start,
    // the crashed thread probably holds that lock and has to write the report itself.
    void Report(EXCEPTION_POINTERS* const info)
    {
        const HANDLE thread  = CreateThread(nullptr, 0, &WriterThread, info, 0, nullptr);
        const bool   started = thread != nullptr && WaitForSingleObject(g_started, kStartLimitMs) == WAIT_OBJECT_0;

        if (!started && Claim())
        {
            WriteReport(info);
        }
        else if (WaitForSingleObject(g_written, kWriteLimitMs) == WAIT_OBJECT_0)
        {
            // The writer stays until the player has closed the message.
            WaitForSingleObject(thread, INFINITE);
        }

        if (thread != nullptr)
            CloseHandle(thread);
    }

    LONG WINAPI OnCrash(EXCEPTION_POINTERS* const info)
    {
        // A crash while the game closes: no new thread can run, and nobody misses the game.
        if (g_isShuttingDown != nullptr && g_isShuttingDown())
            return EXCEPTION_CONTINUE_SEARCH;

        const LONG self  = static_cast<LONG>(GetCurrentThreadId());
        const LONG first = InterlockedCompareExchange(&g_crashedThread, self, 0);

        // Back from a previous filter that calls this one, or the writer itself crashed.
        if (first == self || static_cast<DWORD>(self) == g_writerThread)
            return EXCEPTION_CONTINUE_SEARCH;

        // Another thread crashed first. Returning would end the process during its report.
        if (first != 0)
        {
            Sleep(INFINITE);
            return EXCEPTION_CONTINUE_SEARCH;
        }

        Report(info);

        return IsExecutable(reinterpret_cast<const void*>(g_previous)) ? g_previous(info) : EXCEPTION_CONTINUE_SEARCH;
    }

    Stub* CreateStub()
    {
        auto* const stub = static_cast<Stub*>(
            VirtualAlloc(nullptr, sizeof(Stub), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (stub == nullptr)
            return nullptr;

        const auto slot = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&stub->handler));

        uint8_t* code = stub->code;
        *code++ = 0xA1;                                         // mov  eax, [handler]
        std::memcpy(code, &slot, sizeof(slot));
        code += sizeof(slot);

        static constexpr uint8_t kCallIfSet[]{ 0x85, 0xC0,          // test eax, eax
                                               0x74, 0x02,          // jz   +2
                                               0xFF, 0xE0,          // jmp  eax
                                               0xC2, 0x04, 0x00 };  // ret  4, with eax = EXCEPTION_CONTINUE_SEARCH
        std::memcpy(code, kCallIfSet, sizeof(kCallIfSet));

        stub->handler = &OnCrash;
        FlushInstructionCache(GetCurrentProcess(), stub, sizeof(Stub));

        return stub;
    }

    void ResolvePaths()
    {
        GetModuleFileNameW(nullptr, g_gameDir, MAX_PATH);
        if (wchar_t* const slash = wcsrchr(g_gameDir, L'\\'))
            slash[1] = L'\0';

        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&g_ownBase), &self);
        g_ownBase = reinterpret_cast<ULONG_PTR>(self);

        static constexpr wchar_t kDirName[] = L"multicad_crashes";

        const std::string iniDir = GameIni::Dir();
        wchar_t wideIniDir[MAX_PATH]{};
        if (!iniDir.empty() && MultiByteToWideChar(CP_ACP, 0, iniDir.c_str(), -1, wideIniDir, MAX_PATH) != 0)
            std::swprintf(g_reportDirs[0], kPathChars, L"%ls\\%ls", wideIniDir, kDirName);

        // Ends with a slash.
        wchar_t temp[MAX_PATH + 1]{};
        if (GetTempPathW(MAX_PATH, temp) != 0)
            std::swprintf(g_reportDirs[1], kPathChars, L"%ls%ls", temp, kDirName);
    }
}

namespace CrashDump
{
    void Install()
    {
        ResolvePaths();

        if (const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll"))
            g_isShuttingDown = reinterpret_cast<IsShuttingDownFn>(GetProcAddress(ntdll, "RtlDllShutdownInProgress"));

        g_started = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        g_written = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        g_stub    = CreateStub();
        if (g_started == nullptr || g_written == nullptr || g_stub == nullptr)
        {
            Log::Write("crash reports: off, error %lu", GetLastError());
            return;
        }

        ULONG spare = kSpareStack;
        SetThreadStackGuarantee(&spare);

        Rearm();
    }

    void Rearm()
    {
        if (g_stub == nullptr)
            return;

        const LPTOP_LEVEL_EXCEPTION_FILTER current = SetUnhandledExceptionFilter(Entry());
        if (current != Entry())
            g_previous = current;
    }

    void Uninstall()
    {
        if (g_stub == nullptr)
            return;

        // Anyone who saved the stub meanwhile still gets a working filter.
        g_stub->handler = nullptr;

        const LPTOP_LEVEL_EXCEPTION_FILTER previous =
            IsExecutable(reinterpret_cast<const void*>(g_previous)) ? g_previous : nullptr;
        const LPTOP_LEVEL_EXCEPTION_FILTER current = SetUnhandledExceptionFilter(previous);
        if (current != Entry())
            SetUnhandledExceptionFilter(current);

        g_stub = nullptr;

        if (g_started != nullptr)
            CloseHandle(g_started);
        if (g_written != nullptr)
            CloseHandle(g_written);
    }

    void SetMessageVisible(const bool visible)
    {
        g_messageVisible = visible;
    }
}
