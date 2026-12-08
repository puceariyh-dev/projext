#pragma once
#include <Windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string>

// ============================================================
//  Trace – always-flush diagnostic log for bisect
//  File: %LOCALAPPDATA%\SysHelper\RED-X\inject_trace.log
// ============================================================
namespace TraceLog
{
    inline FILE* g_pTrace = nullptr;
    inline int   g_stepLimit = 99;   // command-line --step=N controls how far we go

    inline std::string GetTracePath()
    {
        char appData[MAX_PATH] = {};
        if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appData)))
        {
            std::string dir = std::string(appData) + "\\SysHelper\\RED-X";
            CreateDirectoryA((std::string(appData) + "\\SysHelper").c_str(), nullptr);
            CreateDirectoryA(dir.c_str(), nullptr);
            return dir + "\\inject_trace.log";
        }
        return "inject_trace.log";
    }

    inline void Init()
    {
        if (g_pTrace) return;
        const std::string path = GetTracePath();
        fopen_s(&g_pTrace, path.c_str(), "a");
        if (g_pTrace)
        {
            SYSTEMTIME st{}; GetLocalTime(&st);
            fprintf(g_pTrace, "\n===== TRACE START %04u-%02u-%02u %02u:%02u:%02u =====\n",
                st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
            fflush(g_pTrace);
        }
    }

    inline void Close()
    {
        if (g_pTrace) { fclose(g_pTrace); g_pTrace = nullptr; }
    }

    inline void Trace(const char* fmt, ...)
    {
        if (!g_pTrace) Init();
        if (!g_pTrace) return;

        SYSTEMTIME st{}; GetLocalTime(&st);
        fprintf(g_pTrace, "[%02u:%02u:%02u.%03u] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
        va_list ap; va_start(ap, fmt); vfprintf(g_pTrace, fmt, ap); va_end(ap);
        fprintf(g_pTrace, "\n");
        fflush(g_pTrace);
    }

    // Returns true if current step is allowed under --step=N limit
    inline bool AllowStep(int step)
    {
        if (step > g_stepLimit)
        {
            Trace("STEP %d blocked by --step=%d limit – stopping here for bisect", step, g_stepLimit);
            return false;
        }
        return true;
    }
}

#define TRACE(...) TraceLog::Trace(__VA_ARGS__)
#define ALLOW_STEP(n) TraceLog::AllowStep(n)
