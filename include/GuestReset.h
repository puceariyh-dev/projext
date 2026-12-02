#pragma once
#include <Windows.h>
#include <TlHelp32.h>
#include <vector>
#include <string>
#include <cstring>
#include <algorithm>



namespace GuestReset
{
   

    // -------------------- Public API --------------------
    inline bool Apply(std::wstring& msg)
    {
        DWORD pid = FindAnyEmulatorPid();
        if (!pid)
        {
            msg = L"Emulator not found";
            return false;
        }

        HANDLE h = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
        if (!h)
        {
            msg = L"OpenProcess failed - run as Administrator";
            return false;
        }

        bool ok = FindAndPatch(h, SearchBytes(), PatLen, PatchBytes(), PatLen);
        CloseHandle(h);

        msg = ok ? L"Guest Reset : Successfully applied" : L"Guest Reset : Pattern not found";
        return ok;
    }

    inline bool Remove(std::wstring& msg)
    {
        DWORD pid = FindAnyEmulatorPid();
        if (!pid)
        {
            msg = L"Emulator not found";
            return false;
        }

        HANDLE h = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
        if (!h)
        {
            msg = L"OpenProcess failed - run as Administrator";
            return false;
        }

        bool ok = FindAndPatch(h, PatchBytes(), PatLen, SearchBytes(), PatLen);
        CloseHandle(h);

        msg = ok ? L"Guest Reset : Successfully removed" : L"Guest Reset : Failed to remove";
        return ok;
    }

    inline bool Apply()  { std::wstring m; return Apply(m); }
    inline bool Remove() { std::wstring m; return Remove(m); }
}
