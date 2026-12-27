#include "pch.h"
#include "RouterSearch.h"
#include "ImportHooks.h"
#include "Log.h"

#include <cstdint>
#include <cstring>

// dpwsockx.dll asks dpnathlp.dll for an IDirectPlayNATHelp and calls its GetCaps to search.
// When either fails it drops the helper and carries on without one.
static constexpr const char* kHelperDll    = "dpnathlp.dll";
static constexpr const char* kHelperCreate = "DirectPlayNATHelpCreate";
static constexpr size_t      kGetCapsSlot  = 5;

// DPNHCAPS
struct HelperCaps
{
    DWORD size;
    DWORD flags;
    DWORD registeredPorts;
    DWORD minLeaseTimeRemaining;
    DWORD recommendedGetCapsInterval;
};

static constexpr DWORD kFirewallPresent = 0x1;
static constexpr DWORD kGatewayPresent  = 0x2;

// A quick "no" costs nothing to ask again, and the network may come up meanwhile.
static constexpr ULONGLONG kSlowSearchMs = 1000;

using GetProcAddressFn = FARPROC(WINAPI*)(HMODULE module, LPCSTR name);
using CreateFn         = HRESULT(WINAPI*)(const GUID* iid, void** helper);
using GetCapsFn        = HRESULT(WINAPI*)(void* helper, HelperCaps* caps, DWORD flags);

static bool             g_noRouter{ false };
static GetProcAddressFn g_getProcAddress{ nullptr };
static CreateFn         g_create{ nullptr };
static GetCapsFn        g_getCaps{ nullptr };

static void** GetCapsSlot(void* const helper)
{
    return *static_cast<void***>(helper) + kGetCapsSlot;
}

static bool WriteSlot(void** const slot, void* const value)
{
    DWORD oldProtect{};
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &oldProtect))
        return false;

    *slot = value;
    VirtualProtect(slot, sizeof(void*), oldProtect, &oldProtect);

    return true;
}

static HRESULT WINAPI OnGetCaps(void* const helper, HelperCaps* const caps, const DWORD flags)
{
    // Only the first call is watched: later ones come from DirectPlay's own threads.
    WriteSlot(GetCapsSlot(helper), reinterpret_cast<void*>(g_getCaps));

    const ULONGLONG start  = GetTickCount64();
    const HRESULT   result = g_getCaps(helper, caps, flags);

    if (FAILED(result) || (caps->flags & (kFirewallPresent | kGatewayPresent)) != 0
        || GetTickCount64() - start < kSlowSearchMs)
        return result;

    // A helper that found nothing would search again every 20 s or so, and closing the
    // connection waits for that search.
    g_noRouter = true;
    return E_FAIL;
}

static HRESULT WINAPI OnCreate(const GUID* const iid, void** const helper)
{
    if (g_noRouter)
        return E_FAIL;

    const HRESULT result = g_create(iid, helper);
    if (FAILED(result) || helper == nullptr || *helper == nullptr)
        return result;

    void** const slot = GetCapsSlot(*helper);
    if (*slot != reinterpret_cast<void*>(&OnGetCaps))
    {
        g_getCaps = reinterpret_cast<GetCapsFn>(*slot);
        WriteSlot(slot, reinterpret_cast<void*>(&OnGetCaps));
    }

    return result;
}

static FARPROC WINAPI OnGetProcAddress(const HMODULE module, const LPCSTR name)
{
    const FARPROC found = g_getProcAddress(module, name);

    if (found == nullptr || IS_INTRESOURCE(name) || std::strcmp(name, kHelperCreate) != 0
        || module != GetModuleHandleA(kHelperDll))
        return found;

    g_create = reinterpret_cast<CreateFn>(found);
    return reinterpret_cast<FARPROC>(&OnCreate);
}

namespace RouterSearch
{
    bool Install(const uintptr_t dpwsockx)
    {
        void* const previous = ImportHooks::Replace(
            dpwsockx, "kernel32.dll", "GetProcAddress", reinterpret_cast<void*>(&OnGetProcAddress));

        // A table already patched would chain the hook to itself.
        if (previous != nullptr && previous != reinterpret_cast<void*>(&OnGetProcAddress))
            g_getProcAddress = reinterpret_cast<GetProcAddressFn>(previous);

        if (previous == nullptr)
            Log::Write("shorter router search: off, the DirectPlay code does not match");

        return previous != nullptr;
    }

    // The game can unload MultiCAD while DirectPlay is connected, when a match starts in another
    // video mode.
    void Uninstall(const uintptr_t dpwsockx)
    {
        if (g_getProcAddress != nullptr)
            ImportHooks::Replace(dpwsockx, "kernel32.dll", "GetProcAddress",
                                 reinterpret_cast<void*>(g_getProcAddress));
    }
}
