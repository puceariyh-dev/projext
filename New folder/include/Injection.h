#pragma once
#include <windows.h>
#include <TlHelp32.h>
#include <string>
#include <urlmon.h>
#include <shlwapi.h>
#include <wininet.h>

#pragma comment(lib, "urlmon.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "wininet.lib")

namespace Injector {

// ---------- Version file (Update.txt) based update check ----------
// GitHub: Update.txt  (content e.g. V.2 / V.3)
// Local installed version: C:\Windows\Temp\REDX_Update.txt
// Local checker (fresh from GitHub each inject): C:\Windows\Temp\REDX_Update_Checker.txt

inline const char* GetVersionUrl() {
    return "https://raw.githubusercontent.com/puceariyh-dev/2026c-/main/Update.txt";
}
inline const char* GetLocalVersionPath() {
    return "C:\\Windows\\Temp\\REDX_Update.txt";
}
inline const char* GetCheckerPath() {
    return "C:\\Windows\\Temp\\REDX_Update_Checker.txt";
}
inline const char* GetDllUrl() {
    return "https://raw.githubusercontent.com/puceariyh-dev/2026c-/main/REDXCHEATS!.dll";
}

inline std::string TrimVersion(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}

inline std::string ReadTextFile(const char* path) {
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb") != 0 || !f) return "";
    char buf[64] = {};
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    return TrimVersion(std::string(buf, n));
}

inline bool WriteTextFile(const char* path, const std::string& content) {
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") != 0 || !f) return false;
    fwrite(content.data(), 1, content.size(), f);
    fclose(f);
    return true;
}

inline std::string ReadLocalVersion() {
    return ReadTextFile(GetLocalVersionPath());
}

inline bool SaveLocalVersion(const std::string& ver) {
    return WriteTextFile(GetLocalVersionPath(), ver);
}

// Download GitHub Update.txt -> REDX_Update_Checker.txt, return its content
inline bool DownloadCheckerVersion(std::string& outVer) {
    outVer.clear();
    DeleteFileA(GetCheckerPath());
    HRESULT hr = URLDownloadToFileA(NULL, GetVersionUrl(), GetCheckerPath(), 0, NULL);
    if (FAILED(hr)) {
        hr = URLDownloadToFileA(NULL,
            "https://github.com/puceariyh-dev/2026c-/raw/main/Update.txt",
            GetCheckerPath(), 0, NULL);
        if (FAILED(hr)) return false;
    }
    outVer = ReadTextFile(GetCheckerPath());
    return !outVer.empty();
}

inline bool FileExists(const char* path) {
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
}

// true = show Update/Ignore popup
// Downloads checker from GitHub every call, compares to REDX_Update.txt
inline bool IsVersionUpdateAvailable(std::string& remoteVerOut) {
    remoteVerOut.clear();
    if (!DownloadCheckerVersion(remoteVerOut))
        return false; // network fail → don't block inject

    std::string localVer = ReadLocalVersion();
    bool hasDll = FileExists("C:\\Windows\\Temp\\REDXCHEATS.dll") ||
                  FileExists("C:\\Windows\\Temp\\REDXCHEATS!.dll");

    if (!hasDll) return true;
    if (localVer.empty()) return true;
    return localVer != remoteVerOut;
}

// Call on app startup
inline void ClearCheckerOnStartup() {
    DeleteFileA(GetCheckerPath());
}

// Works in both UNICODE and ANSI projects
inline DWORD GetProcessIdByName(const char* processName) {
    DWORD pid = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return 0;

    PROCESSENTRY32W pe;
    ZeroMemory(&pe, sizeof(pe));
    pe.dwSize = sizeof(PROCESSENTRY32W);

    // Convert narrow name -> wide so it works with UNICODE build
    wchar_t wName[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, processName, -1, wName, MAX_PATH);

    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, wName) == 0) {
                pid = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }

    CloseHandle(snap);
    return pid;
}

inline bool DownloadFile(const char* url, const char* localPath) {
    HRESULT hr = URLDownloadToFileA(NULL, url, localPath, 0, NULL);
    return SUCCEEDED(hr);
}

// Progress callback type: (percent 0-100)
using ProgressFn = void(*)(int percent);

// Download with progress via IBindStatusCallback
class DownloadCallback : public IBindStatusCallback {
public:
    ProgressFn cb = nullptr;
    ULONG ref = 1;
    STDMETHOD(QueryInterface)(REFIID riid, void** ppv) {
        if (riid == IID_IUnknown || riid == IID_IBindStatusCallback) {
            *ppv = this; AddRef(); return S_OK;
        }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    STDMETHOD_(ULONG, AddRef)() { return InterlockedIncrement(&ref); }
    STDMETHOD_(ULONG, Release)() {
        ULONG r = InterlockedDecrement(&ref);
        if (!r) delete this;
        return r;
    }
    STDMETHOD(OnStartBinding)(DWORD, IBinding*) { return S_OK; }
    STDMETHOD(GetPriority)(LONG* p) { if (p) *p = 0; return S_OK; }
    STDMETHOD(OnLowResource)(DWORD) { return S_OK; }
    STDMETHOD(OnProgress)(ULONG ulProgress, ULONG ulProgressMax, ULONG, LPCWSTR) {
        if (cb && ulProgressMax > 0) {
            int pct = (int)((ulProgress * 100ULL) / ulProgressMax);
            if (pct > 100) pct = 100;
            cb(pct);
        } else if (cb && ulProgressMax == 0) {
            cb(-1); // indeterminate
        }
        return S_OK;
    }
    STDMETHOD(OnStopBinding)(HRESULT, LPCWSTR) { return S_OK; }
    STDMETHOD(GetBindInfo)(DWORD* grf, BINDINFO*) { if (grf) *grf = 0; return S_OK; }
    STDMETHOD(OnDataAvailable)(DWORD, DWORD, FORMATETC*, STGMEDIUM*) { return S_OK; }
    STDMETHOD(OnObjectAvailable)(REFIID, IUnknown*) { return S_OK; }
};

inline bool DownloadFileWithProgress(const char* url, const char* localPath, ProgressFn progress) {
    DownloadCallback* cb = new DownloadCallback();
    cb->cb = progress;
    HRESULT hr = URLDownloadToFileA(NULL, url, localPath, 0, cb);
    cb->Release();
    return SUCCEEDED(hr);
}

inline bool InjectDLL(DWORD pid, const char* dllPath) {
    HANDLE hProc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!hProc)
        return false;

    size_t len = strlen(dllPath) + 1;
    LPVOID remote = VirtualAllocEx(hProc, NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) {
        CloseHandle(hProc);
        return false;
    }

    if (!WriteProcessMemory(hProc, remote, (LPCVOID)dllPath, len, NULL)) {
        VirtualFreeEx(hProc, remote, 0, MEM_RELEASE);
        CloseHandle(hProc);
        return false;
    }

    HMODULE hKernel = GetModuleHandleA("kernel32.dll");
    if (!hKernel) {
        VirtualFreeEx(hProc, remote, 0, MEM_RELEASE);
        CloseHandle(hProc);
        return false;
    }

    LPTHREAD_START_ROUTINE pLoadLibrary = (LPTHREAD_START_ROUTINE)GetProcAddress(hKernel, "LoadLibraryA");
    if (!pLoadLibrary) {
        VirtualFreeEx(hProc, remote, 0, MEM_RELEASE);
        CloseHandle(hProc);
        return false;
    }

    HANDLE hThread = CreateRemoteThread(hProc, NULL, 0, pLoadLibrary, remote, 0, NULL);
    if (!hThread) {
        VirtualFreeEx(hProc, remote, 0, MEM_RELEASE);
        CloseHandle(hProc);
        return false;
    }

    WaitForSingleObject(hThread, INFINITE);
    VirtualFreeEx(hProc, remote, 0, MEM_RELEASE);
    CloseHandle(hThread);
    CloseHandle(hProc);
    return true;
}

// Status callback for UI toasts: (message, isSuccessHint)
using StatusFn = void(*)(const char* msg, bool ok);

// forceUpdate=true → delete DLL + version texts, re-download DLL + version, write REDX_Update.txt
// forceUpdate=false → use existing DLL if present, else download
inline bool InjectExampleDLL(std::string& outMsg, ProgressFn progress = nullptr, StatusFn status = nullptr,
    bool forceUpdate = false, const std::string& remoteVer = "") {
    std::string dllPath = "C:\\Windows\\Temp\\REDXCHEATS.dll";
    const char* url = GetDllUrl();

    bool needDownload = forceUpdate ||
        (!FileExists(dllPath.c_str()) && !FileExists("C:\\Windows\\Temp\\REDXCHEATS!.dll"));

    if (forceUpdate) {
        // Delete DLL and both version text files
        DeleteFileA("C:\\Windows\\Temp\\REDXCHEATS.dll");
        DeleteFileA("C:\\Windows\\Temp\\REDXCHEATS!.dll");
        DeleteFileA(GetLocalVersionPath());
        DeleteFileA(GetCheckerPath());
    } else if (FileExists("C:\\Windows\\Temp\\REDXCHEATS!.dll") && !FileExists(dllPath.c_str())) {
        dllPath = "C:\\Windows\\Temp\\REDXCHEATS!.dll";
    }

    if (needDownload) {
        if (status) status(forceUpdate ? "Updating DLL..." : "Downloading DLL...", true);
        if (progress) progress(0);
        bool dlOk = DownloadFileWithProgress(url, dllPath.c_str(), progress);
        if (!dlOk) {
            dllPath = "C:\\Windows\\Temp\\REDXCHEATS!.dll";
            dlOk = DownloadFileWithProgress(url, dllPath.c_str(), progress);
        }
        if (!dlOk) {
            outMsg = "Failed to download DLL (check internet / firewall)";
            if (status) status(outMsg.c_str(), false);
            if (progress) progress(-2);
            return false;
        }
        if (progress) progress(100);
        Sleep(200);
        if (progress) progress(-2);

        // Create local REDX_Update.txt = current GitHub version
        std::string ver = remoteVer;
        if (ver.empty()) {
            DownloadCheckerVersion(ver);
        }
        if (!ver.empty()) {
            SaveLocalVersion(ver);
            WriteTextFile(GetCheckerPath(), ver);
        }
    }

    // 2) Looking for emulator
    if (status) status("Looking for emulator...", true);
    Sleep(150);
    DWORD pid = GetProcessIdByName("HD-Player.exe");
    if (pid == 0) {
        outMsg = "HD-Player.exe not found ";
        if (status) status(outMsg.c_str(), false);
        return false;
    }

    // 3) Injecting
    if (status) status("Injecting...", true);
    Sleep(100);
    if (!InjectDLL(pid, dllPath.c_str())) {
        outMsg = "Injection failed (try run as admin)";
        if (status) status(outMsg.c_str(), false);
        return false;
    }

    outMsg = "Inject successful";
    if (status) status("Inject successful", true);
    return true;
}

inline bool UninjectExample(std::string& outMsg) {
    bool removed = false;
    if (DeleteFileA("C:\\Windows\\Temp\\REDXCHEATS.dll")) removed = true;
    if (DeleteFileA("C:\\Windows\\Temp\\REDXCHEATS!.dll")) removed = true;

    if (removed) {
        outMsg = "DLL removed from C:\\Windows\\Temp";
        return true;
    }
    outMsg = "DLL already removed or not found";
    return false;
}

} // namespace Injector
