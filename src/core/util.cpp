#include "pch.h"
#include "util.h"
#include "Log.h"
#include <thread>

static void LogError(const std::string_view& message)
{
    Log::Write("error: %.*s", static_cast<int>(message.size()), message.data());
}

static void ShowError(const std::string_view& message, bool isCritical)
{
    MessageBoxA(NULL, message.data(), "MultiCAD error", MB_OK | MB_ICONERROR);
    if (isCritical)
        ExitProcess(EXIT_FAILURE);
}

void ShowErrorNow(const std::string_view& message, bool isCritical)
{
    LogError(message);
    ShowError(message, isCritical);
}

void ShowErrorAsync(const std::string_view& message, bool isCritical)
{
    LogError(message);
    std::thread([message, isCritical]() {
        ShowError(message, isCritical);
        }).detach();
}
