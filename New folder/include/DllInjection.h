#include <windows.h>
#include <wininet.h>
#include <iostream>
#include <string>
#include <sstream>
#include <TlHelp32.h>
#include <codecvt>
#include <locale>
#include <shlwapi.h> // For checking file existence
#include "imgui_settings.h"
#include "memory"
#include <filesystem> // C++17 required

#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "shlwapi.lib") // For PathFileExists function

#include <fstream>

#pragma comment(lib, "urlmon.lib")



// Get process ID by name (UNICODE safe)
DWORD GetProcId(const char* procName) {
    DWORD procId = 0;
    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W procEntry;
        procEntry.dwSize = sizeof(procEntry);

        // Convert narrow name -> wide
        wchar_t wName[MAX_PATH] = {};
        MultiByteToWideChar(CP_ACP, 0, procName, -1, wName, MAX_PATH);

        if (Process32FirstW(hSnap, &procEntry)) {
            do {
                if (_wcsicmp(procEntry.szExeFile, wName) == 0) {
                    procId = procEntry.th32ProcessID;
                    break;
                }
            } while (Process32NextW(hSnap, &procEntry));
        }
        CloseHandle(hSnap);
    }
    return procId;
}

// Check if file exists
bool FileExists(const char* path) {
    DWORD fileAttr = GetFileAttributesA(path);
    return (fileAttr != INVALID_FILE_ATTRIBUTES && !(fileAttr & FILE_ATTRIBUTE_DIRECTORY));
}

DWORD GetProcessId(const char* processName)
{
    return GetProcId(processName); // reuse the UNICODE-safe version
}


namespace fs = std::filesystem;

bool RenameFile(const std::string& oldName, const std::string& newName) {
    try {
        if (fs::exists(newName)) fs::remove(newName); // Remove existing if needed
        fs::rename(oldName, newName);
        return true;
    }
    catch (const fs::filesystem_error& e) {
        std::cerr << "Rename failed: " << e.what() << '\n';
        return false;
    }
}

bool DownloadFile(const char* url, const char* filePath)
{
    HRESULT hr = URLDownloadToFile(NULL, url, filePath, 0, NULL);
    return SUCCEEDED(hr);
}

bool InjectDLL(DWORD processId, const char* dllPath)
{
    HANDLE hProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, processId);
    if (hProcess == NULL)
        return false;

    LPVOID pDllPath = VirtualAllocEx(hProcess, NULL, (strlen(dllPath) + 1) * sizeof(char), MEM_COMMIT, PAGE_READWRITE);
    if (pDllPath == NULL)
    {
        CloseHandle(hProcess);
        return false;
    }

    if (!WriteProcessMemory(hProcess, pDllPath, (LPVOID)dllPath, (strlen(dllPath) + 1) * sizeof(char), NULL))
    {
        VirtualFreeEx(hProcess, pDllPath, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return false;
    }

    HANDLE hThread = CreateRemoteThread(hProcess, NULL, 0, (LPTHREAD_START_ROUTINE)LoadLibraryA, pDllPath, 0, NULL);
    if (hThread == NULL)
    {
        VirtualFreeEx(hProcess, pDllPath, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return false;
    }

    WaitForSingleObject(hThread, INFINITE);

    VirtualFreeEx(hProcess, pDllPath, 0, MEM_RELEASE);
    CloseHandle(hThread);
    CloseHandle(hProcess);

    return true;
}

std::string wstring_to_string(const std::wstring& wstr)
{
    std::wstring_convert<std::codecvt_utf8<wchar_t>> converter;
    return converter.to_bytes(wstr);
}

#include <filesystem> // Required for std::filesystem
namespace fs = std::filesystem;




void Chamstransparent()
{
    std::string url = "https://github.com/REDXCHEATS/redx/raw/refs/heads/main/white-red%20by%20itachi%20cheats%20modified.dll";
    std::string dllPath = "C:\\Windows\\System32\\white-red%20by%20itachi%20cheats%20modified.dll";

    if (!FileExists(dllPath.c_str()))  // Check if file already exists
    {
        if (DownloadFile(url.c_str(), dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Successfully downloaded DLL.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Failed to download DLL.", main_color);
            return;
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "DLL already exists, skipping download.", main_color);
    }

    std::wstring processName = L"HD-Player.exe";
    std::string processNameStr = wstring_to_string(processName);
    DWORD processId = GetProcessId(processNameStr.c_str());

    if (processId)
    {
        std::wcout << L"Process ID: " << processId << std::endl;

        if (InjectDLL(processId, dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Chams Texture Injected Successfully.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Injection failed.", main_color);
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "Process not found.", main_color);
    }
}


void ChamsMenu()
{
    std::string url = "https://github.com/REDXCHEATS/redx/raw/refs/heads/main/windows1290123.dll";
    std::string dllPath = "C:\\Windows\\System32\\windows1290123.dll";

    if (!FileExists(dllPath.c_str()))  // Check if file already exists
    {
        if (DownloadFile(url.c_str(), dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Successfully downloaded DLL.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Failed to download DLL.", main_color);
            return;
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "DLL already exists, skipping download.", main_color);
    }

    std::wstring processName = L"HD-Player.exe";
    std::string processNameStr = wstring_to_string(processName);
    DWORD processId = GetProcessId(processNameStr.c_str());

    if (processId)
    {
        std::wcout << L"Process ID: " << processId << std::endl;

        if (InjectDLL(processId, dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Injected Successfully.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Injection failed.", main_color);
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "Process not found.", main_color);
    }
}


void ChamsLine()
{
    std::string url = "https://files.catbox.moe/xdgioy.text";
    std::string dllPath = "C:\\Windows\\System32\\m1.dll";


    if (!FileExists(dllPath.c_str()))  // Check if file already exists
    {
        if (DownloadFile(url.c_str(), dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Successfully downloaded DLL.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Failed to download DLL.", main_color);
            return;
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "DLL already exists, skipping download.", main_color);
    }

    std::wstring processName = L"HD-Player.exe";
    std::string processNameStr = wstring_to_string(processName);
    DWORD processId = GetProcessId(processNameStr.c_str());

    if (processId)
    {
        std::wcout << L"Process ID: " << processId << std::endl;

        if (InjectDLL(processId, dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Injected Successfully.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Injection failed.", main_color);
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "Process not found.", main_color);
    }
}



void ChamsRed()
{
    std::string url = "https://files.catbox.moe/rrrao1.dll";
    std::string dllPath = "C:\\Windows\\System32\\m2.dll";

    if (!FileExists(dllPath.c_str()))  // Check if file already exists
    {
        if (DownloadFile(url.c_str(), dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Successfully downloaded DLL.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Failed to download DLL.", main_color);
            return;
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "DLL already exists, skipping download.", main_color);
    }

    std::wstring processName = L"HD-Player.exe";
    std::string processNameStr = wstring_to_string(processName);
    DWORD processId = GetProcessId(processNameStr.c_str());

    if (processId)
    {
        std::wcout << L"Process ID: " << processId << std::endl;

        if (InjectDLL(processId, dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Injected Successfully.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Injection failed.", main_color);
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "Process not found.", main_color);
    }
}



void ChamsBlueBOX()
{
    std::string url = "https://files.catbox.moe/5jyzwv.dll";
    std::string dllPath = "C:\\Windows\\System32\\m3.dll";

    if (!FileExists(dllPath.c_str()))  // Check if file already exists
    {
        if (DownloadFile(url.c_str(), dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Successfully downloaded DLL.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Failed to download DLL.", main_color);
            return;
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "DLL already exists, skipping download.", main_color);
    }

    std::wstring processName = L"HD-Player.exe";
    std::string processNameStr = wstring_to_string(processName);
    DWORD processId = GetProcessId(processNameStr.c_str());

    if (processId)
    {
        std::wcout << L"Process ID: " << processId << std::endl;

        if (InjectDLL(processId, dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Injected Successfully.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Injection failed.", main_color);
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "Process not found.", main_color);
    }
}


void ChamsWallFix()
{
    std::string url = "https://files.catbox.moe/7uwuq1.dll";
    std::string dllPath = "C:\\Windows\\System32\\m4.dll";

    if (!FileExists(dllPath.c_str()))  // Check if file already exists
    {
        if (DownloadFile(url.c_str(), dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Successfully downloaded DLL.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Failed to download DLL.", main_color);
            return;
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "DLL already exists, skipping download.", main_color);
    }

    std::wstring processName = L"HD-Player.exe";
    std::string processNameStr = wstring_to_string(processName);
    DWORD processId = GetProcessId(processNameStr.c_str());

    if (processId)
    {
        std::wcout << L"Process ID: " << processId << std::endl;

        if (InjectDLL(processId, dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Injected Successfully.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Injection failed.", main_color);
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "Process not found.", main_color);
    }
}

void ChamsBox()
{
    std::string url = "https://files.catbox.moe/4gtxot.dll";
    std::string dllPath = "C:\\Windows\\System32\\m5.dll";

    if (!FileExists(dllPath.c_str()))  // Check if file already exists
    {
        if (DownloadFile(url.c_str(), dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Successfully downloaded DLL.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Failed to download DLL.", main_color);
            return;
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "DLL already exists, skipping download.", main_color);
    }

    std::wstring processName = L"HD-Player.exe";
    std::string processNameStr = wstring_to_string(processName);
    DWORD processId = GetProcessId(processNameStr.c_str());

    if (processId)
    {
        std::wcout << L"Process ID: " << processId << std::endl;

        if (InjectDLL(processId, dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Injected Successfully.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Injection failed.", main_color);
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "Process not found.", main_color);
    }
}

void ChamsMoco()
{
    std::string url = "https://files.catbox.moe/9ll0jb.dll";
    std::string dllPath = "C:\\Windows\\System32\\m6.dll";

    if (!FileExists(dllPath.c_str()))  // Check if file already exists
    {
        if (DownloadFile(url.c_str(), dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Successfully downloaded DLL.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Failed to download DLL.", main_color);
            return;
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "DLL already exists, skipping download.", main_color);
    }

    std::wstring processName = L"HD-Player.exe";
    std::string processNameStr = wstring_to_string(processName);
    DWORD processId = GetProcessId(processNameStr.c_str());

    if (processId)
    {
        std::wcout << L"Process ID: " << processId << std::endl;

        if (InjectDLL(processId, dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Injected Successfully.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Injection failed.", main_color);
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "Process not found.", main_color);
    }
}

void ChamsRgb()
{
    std::string url = "https://github.com/REDXCHEATS/redx/raw/refs/heads/main/blue-green%20by%20itachi%20cheats.dll";
    std::string dllPath = "C:\\Windows\\System32\\blue-green%20by%20itachi%20cheats.dll";

    if (!FileExists(dllPath.c_str()))  // Check if file already exists
    {
        if (DownloadFile(url.c_str(), dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Successfully downloaded DLL.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Failed to download DLL.", main_color);
            return;
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "DLL already exists, skipping download.", main_color);
    }

    std::wstring processName = L"HD-Player.exe";
    std::string processNameStr = wstring_to_string(processName);
    DWORD processId = GetProcessId(processNameStr.c_str());

    if (processId)
    {
        std::wcout << L"Process ID: " << processId << std::endl;

        if (InjectDLL(processId, dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Injected Successfully.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Injection failed.", main_color);
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "Process not found.", main_color);
    }
}

void DLLHead()
{
    std::string url = "https://files.catbox.moe/zcuxnh.dll";
    std::string dllPath = "C:\\Windows\\System32\\AimbotHead.dll";

    if (!FileExists(dllPath.c_str()))  // Check if file already exists
    {
        if (DownloadFile(url.c_str(), dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Successfully downloaded DLL.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Failed to download DLL.", main_color);
            return;
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "DLL already exists, skipping download.", main_color);
    }

    std::wstring processName = L"HD-Player.exe";
    std::string processNameStr = wstring_to_string(processName);
    DWORD processId = GetProcessId(processNameStr.c_str());

    if (processId)
    {
        std::wcout << L"Process ID: " << processId << std::endl;
        notificationSystem.Notification("Notification", "Applying DLL Aimbot", main_color);
        if (InjectDLL(processId, dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Injected Successfully.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Injection failed.", main_color);
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "Process not found.", main_color);
    }
}

bool EjectDLL(DWORD processId, const char* dllPath) {
    HANDLE processHandle = OpenProcess(PROCESS_ALL_ACCESS, FALSE, processId);
    if (!processHandle) {
        std::cerr << "Failed to open process." << std::endl;
        return false;
    }

    HMODULE hModule = GetModuleHandleA(dllPath);
    if (!hModule) {
        std::cerr << "DLL not loaded in target process." << std::endl;
        CloseHandle(processHandle);
        return false;
    }

    HANDLE threadHandle = CreateRemoteThread(processHandle, nullptr, 0,
        (LPTHREAD_START_ROUTINE)FreeLibrary, hModule, 0, nullptr);

    if (!threadHandle) {
        std::cerr << "Failed to create remote thread for FreeLibrary." << std::endl;
        CloseHandle(processHandle);
        return false;
    }

    WaitForSingleObject(threadHandle, INFINITE);
    CloseHandle(threadHandle);
    CloseHandle(processHandle);
    return true;
}

void RemoveAimbotDLL() {
    std::string dllPath = "C:\\Windows\\System32\\AimbotHead.dll";
    std::wstring processName = L"HD-Player.exe";
    std::string processNameStr = wstring_to_string(processName);
    DWORD processId = GetProcessId(processNameStr.c_str());

    if (processId) {
        if (EjectDLL(processId, dllPath.c_str())) {
            std::cout << "DLL removed successfully." << std::endl;
        }
        else {
            std::cout << "DLL removal failed." << std::endl;
        }
    }
    else {
        std::cout << "Process not found." << std::endl;
    }
}



void Hologram()
{
    std::string url = "https://files.catbox.moe/a1z5ds.dll";
    std::string dllPath = "C:\\Windows\\System32\\m8.dll";

    if (!FileExists(dllPath.c_str()))  // Check if file already exists
    {
        if (DownloadFile(url.c_str(), dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Successfully downloaded DLL.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Failed to download DLL.", main_color);
            return;
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "DLL already exists, skipping download.", main_color);
    }

    std::wstring processName = L"HD-Player.exe";
    std::string processNameStr = wstring_to_string(processName);
    DWORD processId = GetProcessId(processNameStr.c_str());

    if (processId)
    {
        std::wcout << L"Process ID: " << processId << std::endl;

        if (InjectDLL(processId, dllPath.c_str()))
        {
            notificationSystem.Notification("Notification", "Injected Successfully.", main_color);
        }
        else
        {
            notificationSystem.Notification("Notification", "Injection failed.", main_color);
        }
    }
    else
    {
        notificationSystem.Notification("Notification", "Process not found.", main_color);
    }
}


void msi64()
{
    Beep(100, 300);
    notificationSystem.Notification("Notification", "Downloading DLL...", main_color);

    HRESULT result;
    const char* url = "https://files.catbox.moe/ze3zx9.dll";
    const char* localPath = "C:\\Program Files\\BlueStacks_msi5\\opengl32.dll";

    result = URLDownloadToFileA(NULL, url, localPath, 0, NULL);

    if (SUCCEEDED(result)) {
        notificationSystem.Notification("Notification", "Injecting DLL...", main_color);
       

        // Simulate some delay or perform injection logic here
        Sleep(1000);  // Optional: fake loading time

        sndPlaySound("C:\\Windows\\Activated.wav", SND_ASYNC | SND_FILENAME);
        notificationSystem.Notification("Notification", "Injection Successful!", main_color);
        
    }
    else
    {
        sndPlaySound("C:\\Windows\\Media\\Windows Error.wav", SND_ASYNC | SND_FILENAME);
        notificationSystem.Notification("Notification", "Download Failed!", main_color);
    }
     
    
}

void BlueStacks64()
{
    Beep(100, 300);
    notificationSystem.Notification("Notification", "Downloading DLL...", main_color);

    HRESULT result;
    const char* url = "https://files.catbox.moe/ze3zx9.dll";
    const char* localPath = "C:\Program Files\BlueStacks_nxt\opengl32.dll";

    result = URLDownloadToFileA(NULL, url, localPath, 0, NULL);

    if (SUCCEEDED(result)) {
        notificationSystem.Notification("Notification", "Injecting DLL...", main_color);


        // Simulate some delay or perform injection logic here
        Sleep(1000);  // Optional: fake loading time

        sndPlaySound("C:\\Windows\\Activated.wav", SND_ASYNC | SND_FILENAME);
        notificationSystem.Notification("Notification", "Injection Successful!", main_color);

    }
    else
    {
        sndPlaySound("C:\\Windows\\Media\\Windows Error.wav", SND_ASYNC | SND_FILENAME);
        notificationSystem.Notification("Notification", "Download Failed!", main_color);
    }


}

void RemoveDLLs() {
    // List of DLLs to remove (same as download list)
    const char* dllPaths[] = {
        "C:\\Windows\\Temp\\Client.dll",
        "C:\\Windows\\System32\\AotBst.dll",
        "C:\\Windows\\System32\\cimgui.dll"
    };

    for (const char* path : dllPaths) {
        if (DeleteFileA(path)) {
            Beep(800, 150);
            notificationSystem.Notification("Notification", (std::string("Removed: ") + path).c_str(), main_color);
        }
        else {
            DWORD error = GetLastError();
            if (error == ERROR_FILE_NOT_FOUND) {
                notificationSystem.Notification("Notification", (std::string("File not found: ") + path).c_str(), main_color);
            }
            else {
                notificationSystem.Notification("Notification", (std::string("Failed to remove: ") + path).c_str(), main_color);
            }
        }
    }

    Beep(400, 300);
    notificationSystem.Notification("Notification", "Cleanup completed", main_color);
}





void ESPMenu() {
    // //Show warning message box first
    //MessageBoxA(NULL, "WARNING:Only use the VISUAL menu !\nUsing cheats can result in account bans.", "Security Warning", MB_ICONWARNING | MB_OK);

    Beep(400, 150);
    notificationSystem.Notification("Notification", "Checking/Downloading DLLs...", main_color);

    // List of DLLs
    struct DLLItem {
        const char* url;
        const char* localPath;
        const char* name;
        int beepFreq;
        int beepDur;
    };

    DLLItem dlls[] = {
         { "https://github.com/ravidu0831/red123/raw/refs/heads/main/Client.dll", "C:\\Windows\\Temp\\Client.dll", "Client.dll", 500, 200 },
        { "https://github.com/ravidu0831/red123/raw/refs/heads/main/AotBst.dll",  "C:\\Windows\\Temp\\AotBst.dll",  "AotBst.dll",  700, 250 },
        { "https://github.com/ravidu0831/red123/raw/refs/heads/main/cimgui.dll",  "C:\\Windows\\Temp\\cimgui.dll",  "cimgui.dll",  900, 300 },
    };

    // Download missing DLLs
    for (const DLLItem& item : dlls) {
        if (!FileExists(item.localPath)) {
            HRESULT hr = URLDownloadToFileA(NULL, item.url, item.localPath, 0, NULL);
            if (SUCCEEDED(hr)) {
                Beep(item.beepFreq, item.beepDur);
                notificationSystem.Notification("Notification", (std::string("Downloaded: ") + item.name).c_str(), main_color);
            }
            else {
                notificationSystem.Notification("Notification", (std::string("Failed to download: ") + item.name).c_str(), main_color);
            }
        }
        else {
            notificationSystem.Notification("Notification", (std::string("Already downloaded: ") + item.name).c_str(), main_color);
        }
    }

    Beep(200, 200);
    notificationSystem.Notification("Notification", "Injecting DLLs...", main_color);

    // Inject if process is found
    DWORD procID = GetProcId("HD-Player.exe");
    if (procID != 0) {
        InjectDLL(procID, "C:\\Windows\\Temp\\cimgui.dll");
        InjectDLL(procID, "C:\\Windows\\Temp\\AotBst.dll");

        Beep(1000, 300);
        notificationSystem.Notification("Notification", "Injection completed successfully!", main_color);
    }
    else {
        notificationSystem.Notification("Notification", "HD-Player.exe not found!", main_color);
    }
}
