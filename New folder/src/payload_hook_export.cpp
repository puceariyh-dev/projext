// ============================================================
// Example export required by InjectViaHook
// Compile this (or equivalent) into your payload DLL.
// ============================================================
#include <Windows.h>

// Spawn real work on a new thread – never do heavy work under loader lock
static DWORD WINAPI PayloadWorker(LPVOID)
{
    // Your cheat initialization here
    // e.g. hooks, overlays, feature threads, etc.
    return 0;
}

extern "C" __declspec(dllexport)
LRESULT CALLBACK AcmeHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    static LONG s_done = 0;
    if (InterlockedCompareExchange(&s_done, 1, 0) == 0)
    {
        // First call only – start payload work
        HANDLE h = CreateThread(nullptr, 0, PayloadWorker, nullptr, 0, nullptr);
        if (h) CloseHandle(h);
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(hInst);
    return TRUE;
}
