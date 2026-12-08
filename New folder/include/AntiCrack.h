#pragma once
#include <Windows.h>
#include <TlHelp32.h>
#include <string>
#include <vector>
#include <thread>
#include <filesystem>

// Light protection only:
// - Detect common crack / debug tools
// - Show message
// - Self-delete EXE and exit
// NO BSOD / NO process-critical / NO mass kill

namespace LightProtect {

inline void SelfDeleteAndExit()
{
    wchar_t path[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, path, MAX_PATH) == 0)
        ExitProcess(0);

    // cmd delayed delete so file is not locked
    std::wstring cmd = L"/C ping 127.0.0.1 -n 2 > nul & del /f /q \"";
    cmd += path;
    cmd += L"\"";

    STARTUPINFOW si{};
    PROCESS_INFORMATION pi{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    std::wstring cmdline = L"cmd.exe ";
    cmdline += cmd;

    if (CreateProcessW(nullptr, &cmdline[0], nullptr, nullptr, FALSE,
        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    ExitProcess(0);
}

inline void WarnAndDelete(const wchar_t* reason)
{
    MessageBoxW(nullptr,
        reason,
        L"REDXCHEATS",
        MB_OK | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);
    SelfDeleteAndExit();
}

inline bool ProcessExists(const wchar_t* name)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    bool found = false;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, name) == 0) {
                found = true;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

inline bool WindowExists(const char* title)
{
    return FindWindowA(nullptr, title) != nullptr;
}

// Common reverse / crack tools only (no system tools list of thousands)
inline bool DetectCrackTools()
{
    static const wchar_t* procs[] = {
        L"x64dbg.exe", L"x32dbg.exe", L"x96dbg.exe",
        L"ollydbg.exe", L"ida.exe", L"ida64.exe", L"idag.exe", L"idag64.exe",
        L"idaq.exe", L"idaq64.exe", L"idaw.exe", L"idaw64.exe",
        L"dnspy.exe", L"cheatengine-x86_64.exe", L"cheatengine-i386.exe",
        L"cheatengine-x86_64-SSE4-AVX2.exe", L"Cheat Engine.exe",
        L"ProcessHacker.exe", L"procexp.exe", L"procexp64.exe",
        L"httpdebuggerui.exe", L"Fiddler.exe", L"Fiddler.WebUi.exe",
        L"wireshark.exe", L"scylla.exe", L"scylla_x64.exe", L"scylla_x86.exe",
        L"HxD.exe", L"ghidra.exe", L"ReClass.NET.exe",
        L"Extreme Dumper x64.exe", L"MegaDumper.exe"
    };

    for (auto* p : procs) {
        if (ProcessExists(p))
            return true;
    }

    static const char* wins[] = {
        "x64dbg", "x32dbg", "OllyDbg", "IDA", "IDA Pro", "dnSpy",
        "Cheat Engine", "Process Hacker", "HTTP Debugger", "Fiddler",
        "Wireshark", "The Wireshark Network Analyzer"
    };
    for (auto* t : wins) {
        if (WindowExists(t))
            return true;
    }

    if (IsDebuggerPresent())
        return true;

    BOOL remote = FALSE;
    CheckRemoteDebuggerPresent(GetCurrentProcess(), &remote);
    if (remote)
        return true;

    return false;
}

// Call once at startup (and optionally in a light loop)
inline void RunStartupCheck()
{
    if (DetectCrackTools()) {
        WarnAndDelete(L"Don't try to crack my panel.\n\nThis application will now close and remove itself.");
    }
}

// Background scan — process/window names only (skip debugger APIs to reduce false closes)
inline bool DetectCrackToolsSoft()
{
    static const wchar_t* procs[] = {
        L"x64dbg.exe", L"x32dbg.exe", L"x96dbg.exe",
        L"ollydbg.exe", L"ida.exe", L"ida64.exe",
        L"dnspy.exe", L"cheatengine-x86_64.exe", L"cheatengine-i386.exe",
        L"cheatengine-x86_64-SSE4-AVX2.exe",
        L"httpdebuggerui.exe", L"scylla.exe", L"scylla_x64.exe",
        L"ghidra.exe", L"ReClass.NET.exe", L"MegaDumper.exe"
    };
    for (auto* p : procs) {
        if (ProcessExists(p)) return true;
    }
    static const char* wins[] = {
        "x64dbg", "x32dbg", "OllyDbg", "dnSpy", "Cheat Engine",
        "HTTP Debugger", "IDA: Quick start"
    };
    for (auto* t : wins) {
        if (WindowExists(t)) return true;
    }
    return false;
}

inline void StartBackgroundGuard()
{
    std::thread([] {
        for (;;) {
            if (DetectCrackToolsSoft()) {
                WarnAndDelete(L"Don't try to crack my panel.\n\nThis application will now close and remove itself.");
            }
            std::this_thread::sleep_for(std::chrono::seconds(10));
        }
    }).detach();
}

// Call after KeyAuthApp.init()
// If server says version is wrong / update required → delete EXE
template<typename TApi>
inline void CheckKeyAuthVersion(TApi& app)
{
    // KeyAuth typically sets response.success = false and message contains "version" / "update"
    if (!app.response.success) {
        std::string msg = app.response.message;
        std::string lower = msg;
        for (char& c : lower) c = (char)tolower((unsigned char)c);

        if (lower.find("version") != std::string::npos ||
            lower.find("update") != std::string::npos ||
            lower.find("outdated") != std::string::npos ||
            lower.find("invalidver") != std::string::npos) {
            WarnAndDelete(L"This version is outdated.\n\nPlease download the latest build.\nThe old file will be removed.");
        }
    }
}

} // namespace LightProtect
