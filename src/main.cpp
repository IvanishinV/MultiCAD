#include "pch.h"
#include "types.h"
#include "CrashDump.h"
#include "Log.h"
#include "ResolutionVerifier.h"
#include "DllMonitor.h"
#include "PatchInstallers.h"

static std::unique_ptr<DllMonitor> g_dllMonitor;

// With Windows display scaling, a process that declares no DPI awareness is told the
// monitor is smaller than it is (1707x960 for 2560x1440 at 150%), and DWM enlarges its
// window with smoothing. The picture is rendered at the real resolution, so it was
// squeezed into the smaller size and enlarged again: a third of the pixels lost, the
// rest blurred. Declared as soon as MultiCAD loads; a window created before follows it
// too. A manifest or compatibility setting that already declared one keeps it.
static void DeclareDpiAwareness()
{
    using SetContextFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);

    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    const auto setContext = user32
        ? reinterpret_cast<SetContextFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"))
        : nullptr;

    // V2 needs Windows 10 1703.
    if (setContext && (setContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)
                       || setContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE)))
        return;

    SetProcessDPIAware();
}

bool APIENTRY DllMain(HMODULE hModule, DWORD fwdReason, LPVOID lpvReserved)
{
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF |
        _CRTDBG_CHECK_ALWAYS_DF |
        _CRTDBG_LEAK_CHECK_DF);
    
    DllMonitor& monitor = GetDllMonitor();

    switch (fwdReason)
    {
    case DLL_PROCESS_ATTACH:
    {
        Log::Open();
        CrashDump::Install();
        DeclareDpiAwareness();

        for (auto& target : CreatePatchTargets())
            monitor.RegisterTarget(std::move(target));

        if (!monitor.Init())
            ShowErrorAsync("Couldn't init dll monitor. HD mod is not working correctly.");

        break;
    }
    case DLL_PROCESS_DETACH:
    {
        monitor.Shutdown();
        CrashDump::Uninstall();
        Log::Close();

        break;
    }
    };
    return true;
}