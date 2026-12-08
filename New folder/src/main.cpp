#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <gdiplus.h>
#include <string>
#include <thread>
#include <chrono>
#include <cmath>
#include <ctime>
#include <vector>
#include <fstream>
#include <cstdio>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlobj.h>

#include "../include/auth.hpp"
#include "../include/skStr.h"
#include "../include/utils.hpp"
#include "../include/Injection.h"
#include "../include/GuestReset.h"
#include "../include/AntiCrack.h"
#include "../include/resource.h"
#include "../include/redx_logo_data.h"
#include "../include/discord_icon_data.h"
#include "../include/youtube_icon_data.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "msimg32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "libcurl.lib")
#pragma comment(lib, "library_x64.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "wldap32.lib")
#pragma comment(lib, "normaliz.lib")
#pragma comment(lib, "urlmon.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

using namespace Gdiplus;

// ============================================================
//  KeyAuth
// ============================================================
std::string name    = skCrypt("FFNOMAL").decrypt();
std::string ownerid = skCrypt("EsAD2y7lsn").decrypt();
std::string version = skCrypt("1.5").decrypt();
std::string url     = skCrypt("https://keyauth.win/api/1.3/").decrypt();
std::string path    = skCrypt("").decrypt();

KeyAuth::api KeyAuthApp(name, ownerid, version, url, path);

// ============================================================
//  Colors – dark liquid glass
// ============================================================
const wchar_t* APP_CLASS   = L"InjectAppClass";
const wchar_t* TOAST_CLASS = L"InjectToastClass";
const int WIN_W = 520;
const int WIN_H = 420;
const int TITLE_H = 42;

Color COL_BG(210, 10, 10, 12);
Color COL_PANEL(180, 20, 20, 24);
Color COL_TITLE(200, 14, 14, 16);
Color COL_TEXT(255, 235, 235, 240);
Color COL_TEXT_DIM(255, 150, 150, 160);
Color COL_INPUT_BG(200, 28, 28, 34);
Color COL_BORDER(180, 70, 70, 85);
Color COL_GREEN(255, 40, 200, 64);
Color COL_RED(255, 255, 95, 87);
Color COL_YELLOW(255, 255, 189, 46);
Color COL_BTN(200, 38, 38, 46);
Color COL_BTN_HOVER(220, 55, 55, 65);
Color COL_ACCENT(255, 90, 90, 200);
Color COL_LINK(255, 120, 160, 255);          // light blue/white link
Color COL_LINK_HOVER(255, 180, 210, 255);

// Auth panels
enum class Panel { 
    Login,          // Username + Password + Login
    RegisterKey,    // Add the given KEY
    RegisterAccount,// Username + Password + Create
    BuyKey,         // Discord / WhatsApp buttons
    UpdateDll,      // Update / Ignore for new DLL version
    Loading, 
    Injection 
};

RECT g_btnBuyDiscord{}, g_btnBuyWhatsapp{}, g_btnBuyClose{};
bool g_hoverBuyDiscord = false, g_hoverBuyWhatsapp = false, g_hoverBuyClose = false;

RECT g_btnUpdateYes{}, g_btnUpdateNo{};
bool g_hoverUpdateYes = false, g_hoverUpdateNo = false;
std::string g_pendingRemoteVer; // version from Update.txt when popup shown

HWND g_hwnd = nullptr;
HWND g_toastHwnd = nullptr;
ULONG_PTR g_gdiplusToken = 0;
Panel g_currentPanel = Panel::Login;
bool g_activated = false;
bool g_keyauthReady = false;

// Login / Register fields
std::wstring g_username, g_password, g_licenseKey;
bool g_editingUser = true;   // true = username field, false = password / key
float g_spinnerAngle = 0.0f;

// Hit rects
RECT g_btnClose{}, g_btnMin{}, g_btnMax{};
RECT g_btnLogin{}, g_btnInject{}, g_btnUninject{};
RECT g_btnDiscord{}, g_btnYoutube{};
RECT g_fieldUser{}, g_fieldPass{}, g_fieldKey{};
RECT g_btnNext{}, g_btnCreate{}, g_btnBack{};
RECT g_linkNoAccount{}, g_linkNoKey{};

// Hover states
bool g_hoverClose = false, g_hoverMin = false, g_hoverMax = false;
bool g_hoverLogin = false, g_hoverInject = false, g_hoverUninject = false;
bool g_hoverDiscord = false, g_hoverYoutube = false;
bool g_hoverNext = false, g_hoverCreate = false, g_hoverBack = false;
bool g_hoverNoAccount = false, g_hoverNoKey = false;

// Settings tab
int  g_sideTab = 0;
RECT g_btnSettingsNav{}, g_btnGuestReset{}, g_btnSettingsInject{}, g_chkKeepOpen{}, g_navInjectArea{};
bool g_hoverSettingsNav = false, g_hoverSettingsInject = false;
bool g_keepUiOpenAfterInject = false;
bool g_guestApplied = false;
bool g_guestBusy = false;

// Progress
volatile int g_downloadPercent = -2;
volatile bool g_injectBusy = false;
std::wstring g_statusText = L"Ready";

// Images
Image* g_imgLogo = nullptr;
Image* g_imgDiscord = nullptr;
Image* g_imgYoutube = nullptr;

// ============================================================
//  Shared Credentials (same as injected DLL)
//  Path: %LOCALAPPDATA%\REDXCHEATS!\RED-X\credentials.bin
// ============================================================
static std::string GetLoginCredentialsFilePath()
{
    char appData[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appData))) {
        const std::string blaze = std::string(appData) + "\\REDXCHEATS!";
        const std::string dir   = blaze + "\\RED-X";
        CreateDirectoryA(blaze.c_str(), nullptr);
        CreateDirectoryA(dir.c_str(), nullptr);
        return dir + "\\credentials.bin";
    }
    return "credentials.bin";
}

static void XorCredBuf(char* data, size_t len, unsigned char key = 0x5A)
{
    for (size_t i = 0; i < len; ++i)
        data[i] = (char)((unsigned char)data[i] ^ key);
}

static void SaveLoginCredentials(const char* user, const char* pass)
{
    if (!user || !user[0]) return;
    const std::string path = GetLoginCredentialsFilePath();
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "wb") != 0 || !f) return;

    char u[65] = {};
    char p[65] = {};
    strncpy_s(u, user, _TRUNCATE);
    if (pass && pass[0]) strncpy_s(p, pass, _TRUNCATE);

    XorCredBuf(u, sizeof(u));
    XorCredBuf(p, sizeof(p));
    fwrite(u, 1, sizeof(u), f);
    fwrite(p, 1, sizeof(p), f);
    fclose(f);
}

static bool LoadLoginCredentials(std::wstring& outUser, std::wstring& outPass)
{
    const std::string path = GetLoginCredentialsFilePath();
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "rb") != 0 || !f) return false;

    char u[65] = {};
    char p[65] = {};
    const bool ok = fread(u, 1, sizeof(u), f) == sizeof(u) && fread(p, 1, sizeof(p), f) == sizeof(p);
    fclose(f);
    if (!ok) return false;

    XorCredBuf(u, sizeof(u));
    XorCredBuf(p, sizeof(p));
    u[64] = '\0';
    p[64] = '\0';

    if (u[0]) {
        int len = MultiByteToWideChar(CP_UTF8, 0, u, -1, nullptr, 0);
        outUser.resize(len > 0 ? len - 1 : 0);
        if (len > 1) MultiByteToWideChar(CP_UTF8, 0, u, -1, &outUser[0], len);
    }
    if (p[0]) {
        int len = MultiByteToWideChar(CP_UTF8, 0, p, -1, nullptr, 0);
        outPass.resize(len > 0 ? len - 1 : 0);
        if (len > 1) MultiByteToWideChar(CP_UTF8, 0, p, -1, &outPass[0], len);
    }
    return !outUser.empty();
}

// ============================================================
//  Image helpers
// ============================================================
Image* ImageFromMemory(const unsigned char* data, size_t size) {
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!hMem) return nullptr;
    void* p = GlobalLock(hMem);
    if (!p) { GlobalFree(hMem); return nullptr; }
    memcpy(p, data, size);
    GlobalUnlock(hMem);
    IStream* stream = nullptr;
    if (CreateStreamOnHGlobal(hMem, TRUE, &stream) != S_OK) {
        GlobalFree(hMem);
        return nullptr;
    }
    Image* img = new Image(stream);
    stream->Release();
    if (!img || img->GetLastStatus() != Ok) {
        delete img;
        return nullptr;
    }
    return img;
}

void LoadImages() {
    g_imgLogo = ImageFromMemory(RedxCheats::logo_png_data, RedxCheats::logo_png_size);
    g_imgDiscord = ImageFromMemory(RedxIcons::discord_png_data, RedxIcons::discord_png_size);
    g_imgYoutube = ImageFromMemory(RedxIcons::youtube_png_data, RedxIcons::youtube_png_size);
}

void FreeImages() {
    if (g_imgLogo) { delete g_imgLogo; g_imgLogo = nullptr; }
    if (g_imgDiscord) { delete g_imgDiscord; g_imgDiscord = nullptr; }
    if (g_imgYoutube) { delete g_imgYoutube; g_imgYoutube = nullptr; }
}

void PlayStartupSound() {
    std::thread([] {
        char tempPath[MAX_PATH] = {};
        GetTempPathA(MAX_PATH, tempPath);
        std::string wav = std::string(tempPath) + "redx_startup.wav";
        URLDownloadToFileA(nullptr,
            "https://github.com/REDXCHEATS/redx/raw/refs/heads/main/0930.wav",
            wav.c_str(), 0, nullptr);
        PlaySoundA(wav.c_str(), nullptr, SND_FILENAME | SND_ASYNC);
    }).detach();
}

struct Toast {
    std::wstring message;
    bool success = true;
    int alpha = 0;
    int life = 0;
    bool active = false;
};
Toast g_toast;

// ============================================================
//  Helpers
// ============================================================
void CenterWindow(HWND hwnd) {
    RECT rc; GetWindowRect(hwnd, &rc);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    SetWindowPos(hwnd, nullptr,
        (GetSystemMetrics(SM_CXSCREEN) - w) / 2,
        (GetSystemMetrics(SM_CYSCREEN) - h) / 2,
        0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

void RoundRectPath(GraphicsPath& path, float x, float y, float w, float h, float r) {
    path.AddArc(x, y, r * 2, r * 2, 180, 90);
    path.AddArc(x + w - r * 2, y, r * 2, r * 2, 270, 90);
    path.AddArc(x + w - r * 2, y + h - r * 2, r * 2, r * 2, 0, 90);
    path.AddArc(x, y + h - r * 2, r * 2, r * 2, 90, 90);
    path.CloseFigure();
}

void DrawRoundedRect(Graphics& g, const RectF& r, float radius, const Color& fill,
                     const Color& border = Color(0,0,0,0), float borderWidth = 1.0f) {
    GraphicsPath path;
    RoundRectPath(path, r.X, r.Y, r.Width, r.Height, radius);
    SolidBrush br(fill);
    g.FillPath(&br, &path);
    if (border.GetA() > 0) {
        Pen pen(border, borderWidth);
        g.DrawPath(&pen, &path);
    }
}

void DrawTextG(Graphics& g, const std::wstring& text, float x, float y, float size, const Color& col, bool bold = false) {
    FontFamily ff(L"Segoe UI");
    Font font(&ff, size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush br(col);
    g.DrawString(text.c_str(), -1, &font, PointF(x, y), &br);
}

// Draw text + measure width (for underline)
float DrawTextMeasure(Graphics& g, const std::wstring& text, float x, float y, float size, const Color& col, bool bold = false) {
    FontFamily ff(L"Segoe UI");
    Font font(&ff, size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush br(col);
    g.DrawString(text.c_str(), -1, &font, PointF(x, y), &br);
    RectF bounds;
    g.MeasureString(text.c_str(), -1, &font, PointF(x, y), &bounds);
    return bounds.Width;
}

std::string WStringToString(const std::wstring& w) {
    if (w.empty()) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(size, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], size, nullptr, nullptr);
    return s;
}

std::wstring StringToWString(const std::string& s) {
    if (s.empty()) return {};
    int size = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(size, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], size);
    return w;
}

// ============================================================
//  Toast
// ============================================================
void ShowToast(const std::wstring& msg, bool success = true) {
    g_toast.message = msg;
    g_toast.success = success;
    g_toast.alpha = 0;
    g_toast.life = 220;
    g_toast.active = true;
    if (g_toastHwnd) {
        int sw = GetSystemMetrics(SM_CXSCREEN);
        int sh = GetSystemMetrics(SM_CYSCREEN);
        SetWindowPos(g_toastHwnd, HWND_TOPMOST, sw - 360, sh - 130, 340, 58, SWP_SHOWWINDOW);
        InvalidateRect(g_toastHwnd, nullptr, FALSE);
    }
}

LRESULT CALLBACK ToastProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        int w = rc.right, h = rc.bottom;
        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
        HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);
        Graphics g(memDC);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        Color bg(g_toast.alpha, 16, 16, 20);
        DrawRoundedRect(g, RectF(0, 0, (float)w, (float)h), 12, bg, Color(g_toast.alpha, 70, 70, 80), 1.2f);
        float cy = h / 2.0f;
        if (g_toast.success) {
            SolidBrush checkBg(Color(g_toast.alpha, 40, 180, 100));
            g.FillEllipse(&checkBg, RectF(16, cy - 13, 26, 26));
            Pen checkPen(Color(g_toast.alpha, 255, 255, 255), 2.4f);
            checkPen.SetStartCap(LineCapRound); checkPen.SetEndCap(LineCapRound);
            g.DrawLine(&checkPen, 22.5f, cy, 27.5f, cy + 6.0f);
            g.DrawLine(&checkPen, 27.5f, cy + 6.0f, 36.0f, cy - 6.0f);
        } else {
            SolidBrush errBg(Color(g_toast.alpha, 220, 55, 55));
            g.FillEllipse(&errBg, RectF(16, cy - 13, 26, 26));
            Pen xPen(Color(g_toast.alpha, 255, 255, 255), 2.4f);
            xPen.SetStartCap(LineCapRound); xPen.SetEndCap(LineCapRound);
            g.DrawLine(&xPen, 23.0f, cy - 6.0f, 35.0f, cy + 6.0f);
            g.DrawLine(&xPen, 35.0f, cy - 6.0f, 23.0f, cy + 6.0f);
        }
        FontFamily ff(L"Segoe UI");
        Font font(&ff, 14, FontStyleRegular, UnitPixel);
        SolidBrush textBr(Color(g_toast.alpha, 235, 235, 240));
        g.DrawString(g_toast.message.c_str(), -1, &font, PointF(52, cy - 9), &textBr);
        BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
        SelectObject(memDC, oldBmp); DeleteObject(memBmp); DeleteDC(memDC);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_ERASEBKGND) return 1;
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

void CreateToastWindow(HINSTANCE hInst) {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = ToastProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = TOAST_CLASS;
    RegisterClassExW(&wc);
    g_toastHwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE,
        TOAST_CLASS, L"", WS_POPUP, 0, 0, 340, 58, nullptr, nullptr, hInst, nullptr);
    SetLayeredWindowAttributes(g_toastHwnd, 0, 255, LWA_ALPHA);
    ShowWindow(g_toastHwnd, SW_HIDE);
}

// ============================================================
//  Title bar
// ============================================================
void DrawTitleBar(Graphics& g, int w) {
    SolidBrush titleBr(COL_TITLE);
    g.FillRectangle(&titleBr, 0, 0, w, TITLE_H);

    if (g_imgLogo) {
        float logoH = 32.0f;
        float logoW = (float)g_imgLogo->GetWidth() * (logoH / (float)g_imgLogo->GetHeight());
        if (logoW > w - 140.0f) {
            logoW = w - 140.0f;
            logoH = logoW * ((float)g_imgLogo->GetHeight() / (float)g_imgLogo->GetWidth());
        }
        float lx = (w - logoW) / 2.0f;
        float ly = (TITLE_H - logoH) / 2.0f;
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.DrawImage(g_imgLogo, lx, ly, logoW, logoH);
    }

    float bx = w - 70.0f, by = 13.0f, br = 6.8f;
    g_btnMin = { (LONG)bx, (LONG)(by - 2), (LONG)(bx + 17), (LONG)(by + 15) };
    SolidBrush grnBr(g_hoverMin ? Color(255, 80, 230, 110) : COL_GREEN);
    g.FillEllipse(&grnBr, RectF(bx, by, br * 2, br * 2));

    bx += 22.5f;
    g_btnMax = { (LONG)bx, (LONG)(by - 2), (LONG)(bx + 17), (LONG)(by + 15) };
    SolidBrush yelBr(g_hoverMax ? Color(255, 255, 215, 90) : COL_YELLOW);
    g.FillEllipse(&yelBr, RectF(bx, by, br * 2, br * 2));

    bx += 22.5f;
    g_btnClose = { (LONG)bx, (LONG)(by - 2), (LONG)(bx + 17), (LONG)(by + 15) };
    SolidBrush redBr(g_hoverClose ? Color(255, 255, 130, 120) : COL_RED);
    g.FillEllipse(&redBr, RectF(bx, by, br * 2, br * 2));
}

// ============================================================
//  LOGIN PAGE
// ============================================================
void DrawLogin(Graphics& g, int w, int h) {
    float panelX = 22, panelY = TITLE_H + 14;
    float panelW = w - 44, panelH = h - TITLE_H - 28;
    DrawRoundedRect(g, RectF(panelX, panelY, panelW, panelH), 14, COL_PANEL, COL_BORDER, 1.3f);

    DrawTextG(g, L"Authorization", panelX + 24, panelY + 20, 19, COL_TEXT, true);

    // Username
    DrawTextG(g, L"Username", panelX + 24, panelY + 72, 13, COL_TEXT_DIM);
    RectF userRc(panelX + 130, panelY + 66, panelW - 160, 36);
    g_fieldUser = { (LONG)userRc.X, (LONG)userRc.Y, (LONG)(userRc.X + userRc.Width), (LONG)(userRc.Y + userRc.Height) };
    DrawRoundedRect(g, userRc, 8, COL_INPUT_BG, g_editingUser ? COL_ACCENT : COL_BORDER, 1.3f);
    DrawTextG(g, g_username, userRc.X + 14, userRc.Y + 9, 14, COL_TEXT);

    // Password
    DrawTextG(g, L"Password", panelX + 24, panelY + 124, 13, COL_TEXT_DIM);
    RectF passRc(panelX + 130, panelY + 118, panelW - 160, 36);
    g_fieldPass = { (LONG)passRc.X, (LONG)passRc.Y, (LONG)(passRc.X + passRc.Width), (LONG)(passRc.Y + passRc.Height) };
    DrawRoundedRect(g, passRc, 8, COL_INPUT_BG, !g_editingUser ? COL_ACCENT : COL_BORDER, 1.3f);
    std::wstring dots(g_password.size(), L'•');
    DrawTextG(g, dots, passRc.X + 14, passRc.Y + 9, 14, COL_TEXT);

    // Login button
    float btnW = 150, btnH = 40;
    float btnX = panelX + (panelW - btnW) / 2.0f;
    float btnY = panelY + panelH - 100;
    g_btnLogin = { (LONG)btnX, (LONG)btnY, (LONG)(btnX + btnW), (LONG)(btnY + btnH) };
    DrawRoundedRect(g, RectF(btnX, btnY, btnW, btnH), 10, g_hoverLogin ? COL_BTN_HOVER : COL_BTN, COL_BORDER, 1.2f);
    DrawTextG(g, L"Login", btnX + 52, btnY + 10, 15, COL_TEXT, true);

    // "Don't have account?" link with underline on hover
    std::wstring linkText = L"Don't have account?";
    float linkX = panelX + (panelW - 140) / 2.0f;
    float linkY = btnY + btnH + 18;
    Color linkCol = g_hoverNoAccount ? COL_LINK_HOVER : COL_LINK;
    float linkW = DrawTextMeasure(g, linkText, linkX, linkY, 13, linkCol, false);
    g_linkNoAccount = { (LONG)linkX, (LONG)linkY, (LONG)(linkX + linkW + 4), (LONG)(linkY + 20) };
    if (g_hoverNoAccount) {
        Pen under(linkCol, 1.2f);
        g.DrawLine(&under, linkX, linkY + 17, linkX + linkW, linkY + 17);
    }

    // Social icons
    float iconSize = 34;
    float iconX = panelX + 20;
    float iconY = panelY + panelH - 52;
    auto drawIconBtn = [&](RECT& rc, Image* img, bool hover, float x) {
        rc = { (LONG)x, (LONG)iconY, (LONG)(x + iconSize), (LONG)(iconY + iconSize) };
        Color bg = hover ? Color(220, 50, 50, 60) : Color(180, 32, 32, 38);
        DrawRoundedRect(g, RectF(x, iconY, iconSize, iconSize), 8, bg, Color(0,0,0,0), 0);
        if (img) {
            float pad = 6.0f;
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.DrawImage(img, x + pad, iconY + pad, iconSize - pad * 2, iconSize - pad * 2);
        }
    };
    drawIconBtn(g_btnDiscord, g_imgDiscord, g_hoverDiscord, iconX);
    drawIconBtn(g_btnYoutube, g_imgYoutube, g_hoverYoutube, iconX + iconSize + 12);
}

// ============================================================
//  REGISTER KEY PAGE
// ============================================================
// blinking caret state
static bool g_caretVisible = true;
static DWORD g_lastCaretToggle = 0;

void DrawRegisterKey(Graphics& g, int w, int h) {
    // Disable social icons on this page (prevent Back hitting YouTube)
    g_btnDiscord = {};
    g_btnYoutube = {};

    float panelX = 22, panelY = TITLE_H + 14;
    float panelW = w - 44, panelH = h - TITLE_H - 28;
    DrawRoundedRect(g, RectF(panelX, panelY, panelW, panelH), 14, COL_PANEL, COL_BORDER, 1.3f);

    // Title
    DrawTextG(g, L"Add the given KEY", panelX + 24, panelY + 28, 18, COL_TEXT, true);

    // KEY label + field
    DrawTextG(g, L"KEY", panelX + 24, panelY + 90, 13, COL_TEXT_DIM);
    RectF keyRc(panelX + 80, panelY + 84, panelW - 110, 40);
    g_fieldKey = { (LONG)keyRc.X, (LONG)keyRc.Y, (LONG)(keyRc.X + keyRc.Width), (LONG)(keyRc.Y + keyRc.Height) };
    DrawRoundedRect(g, keyRc, 8, COL_INPUT_BG, COL_ACCENT, 1.3f);
    DrawTextG(g, g_licenseKey, keyRc.X + 14, keyRc.Y + 11, 14, COL_TEXT);

    // Blinking caret
    if (g_caretVisible) {
        FontFamily ff(L"Segoe UI");
        Font font(&ff, 14, FontStyleRegular, UnitPixel);
        RectF bounds;
        g.MeasureString(g_licenseKey.c_str(), -1, &font, PointF(keyRc.X + 14, keyRc.Y + 11), &bounds);
        float caretX = keyRc.X + 14 + (g_licenseKey.empty() ? 0 : bounds.Width);
        Pen caretPen(COL_TEXT, 1.5f);
        g.DrawLine(&caretPen, caretX, keyRc.Y + 10, caretX, keyRc.Y + 30);
    }

    // Next button
    float btnW = 140, btnH = 40;
    float btnX = panelX + (panelW - btnW) / 2.0f;
    float btnY = panelY + 160;
    g_btnNext = { (LONG)btnX, (LONG)btnY, (LONG)(btnX + btnW), (LONG)(btnY + btnH) };
    DrawRoundedRect(g, RectF(btnX, btnY, btnW, btnH), 10, g_hoverNext ? COL_BTN_HOVER : COL_BTN, COL_BORDER, 1.2f);
    DrawTextG(g, L"Next", btnX + 50, btnY + 10, 15, COL_TEXT, true);

    // "Don't have a key?" link
    std::wstring linkText = L"Don't have a key?";
    float linkX = panelX + (panelW - 120) / 2.0f;
    float linkY = btnY + btnH + 22;
    Color linkCol = g_hoverNoKey ? COL_LINK_HOVER : COL_LINK;
    float linkW = DrawTextMeasure(g, linkText, linkX, linkY, 13, linkCol, false);
    g_linkNoKey = { (LONG)linkX, (LONG)linkY, (LONG)(linkX + linkW + 4), (LONG)(linkY + 20) };
    if (g_hoverNoKey) {
        Pen under(linkCol, 1.2f);
        g.DrawLine(&under, linkX, linkY + 17, linkX + linkW, linkY + 17);
    }

    // Back arrow (bottom left) - larger hit area
    float backX = panelX + 24;
    float backY = panelY + panelH - 48;
    g_btnBack = { (LONG)backX, (LONG)backY, (LONG)(backX + 80), (LONG)(backY + 30) };
    Color backCol = g_hoverBack ? COL_TEXT : COL_TEXT_DIM;
    Pen arrowPen(backCol, 2.0f);
    arrowPen.SetStartCap(LineCapRound); arrowPen.SetEndCap(LineCapRound);
    g.DrawLine(&arrowPen, backX + 18, backY + 14, backX + 6, backY + 14);
    g.DrawLine(&arrowPen, backX + 6, backY + 14, backX + 12, backY + 8);
    g.DrawLine(&arrowPen, backX + 6, backY + 14, backX + 12, backY + 20);
    DrawTextG(g, L"Back", backX + 26, backY + 6, 13, backCol);
}

// ============================================================
//  REGISTER ACCOUNT PAGE (Username + Password + Create)
// ============================================================
void DrawRegisterAccount(Graphics& g, int w, int h) {
    // Disable social icons on this page (prevent Back hitting YouTube)
    g_btnDiscord = {};
    g_btnYoutube = {};

    float panelX = 22, panelY = TITLE_H + 14;
    float panelW = w - 44, panelH = h - TITLE_H - 28;
    DrawRoundedRect(g, RectF(panelX, panelY, panelW, panelH), 14, COL_PANEL, COL_BORDER, 1.3f);

    // No logo inside panel — title bar already has it
    DrawTextG(g, L"Create Account", panelX + 24, panelY + 28, 18, COL_TEXT, true);

    // Username
    DrawTextG(g, L"Username", panelX + 24, panelY + 85, 13, COL_TEXT_DIM);
    RectF userRc(panelX + 130, panelY + 79, panelW - 160, 36);
    g_fieldUser = { (LONG)userRc.X, (LONG)userRc.Y, (LONG)(userRc.X + userRc.Width), (LONG)(userRc.Y + userRc.Height) };
    DrawRoundedRect(g, userRc, 8, COL_INPUT_BG, g_editingUser ? COL_ACCENT : COL_BORDER, 1.3f);
    DrawTextG(g, g_username, userRc.X + 14, userRc.Y + 9, 14, COL_TEXT);

    // Password
    DrawTextG(g, L"Password", panelX + 24, panelY + 135, 13, COL_TEXT_DIM);
    RectF passRc(panelX + 130, panelY + 129, panelW - 160, 36);
    g_fieldPass = { (LONG)passRc.X, (LONG)passRc.Y, (LONG)(passRc.X + passRc.Width), (LONG)(passRc.Y + passRc.Height) };
    DrawRoundedRect(g, passRc, 8, COL_INPUT_BG, !g_editingUser ? COL_ACCENT : COL_BORDER, 1.3f);
    std::wstring dots(g_password.size(), L'•');
    DrawTextG(g, dots, passRc.X + 14, passRc.Y + 9, 14, COL_TEXT);

    // Create button
    float btnW = 140, btnH = 40;
    float btnX = panelX + (panelW - btnW) / 2.0f;
    float btnY = panelY + 195;
    g_btnCreate = { (LONG)btnX, (LONG)btnY, (LONG)(btnX + btnW), (LONG)(btnY + btnH) };
    DrawRoundedRect(g, RectF(btnX, btnY, btnW, btnH), 10, g_hoverCreate ? COL_BTN_HOVER : COL_BTN, COL_BORDER, 1.2f);
    DrawTextG(g, L"Create", btnX + 42, btnY + 10, 15, COL_TEXT, true);

    // Back arrow
    float backX = panelX + 24;
    float backY = panelY + panelH - 48;
    g_btnBack = { (LONG)backX, (LONG)backY, (LONG)(backX + 80), (LONG)(backY + 30) };
    Color backCol = g_hoverBack ? COL_TEXT : COL_TEXT_DIM;
    Pen arrowPen(backCol, 2.0f);
    arrowPen.SetStartCap(LineCapRound); arrowPen.SetEndCap(LineCapRound);
    g.DrawLine(&arrowPen, backX + 18, backY + 14, backX + 6, backY + 14);
    g.DrawLine(&arrowPen, backX + 6, backY + 14, backX + 12, backY + 8);
    g.DrawLine(&arrowPen, backX + 6, backY + 14, backX + 12, backY + 20);
    DrawTextG(g, L"Back", backX + 26, backY + 6, 13, backCol);
}

// ============================================================
//  Loading + Injection (kept from original)
// ============================================================
void DrawLoading(Graphics& g, int w, int h) {
    DrawTextG(g, L"Loading", 28, TITLE_H + 22, 16, COL_TEXT);
    float cx = w / 2.0f, cy = h / 2.0f + 8, radius = 24.0f;
    Pen spinPen(Color(230, 230, 235), 3.8f);
    spinPen.SetStartCap(LineCapRound); spinPen.SetEndCap(LineCapRound);
    g.DrawArc(&spinPen, RectF(cx - radius, cy - radius, radius * 2, radius * 2), g_spinnerAngle, 270.0f);
}

// KeyAuth time helpers
static bool ParseKeyAuthTime(const std::string& s, time_t& out)
{
    out = 0;
    if (s.empty()) return false;
    bool digits = true;
    for (char c : s) {
        if (c < '0' || c > '9') { digits = false; break; }
    }
    if (digits) {
        try {
            unsigned long long v = std::stoull(s);
            if (v > 100000000000ull) v /= 1000ull;
            out = static_cast<time_t>(v);
            return out > 0;
        } catch (...) { return false; }
    }
    return false;
}

static std::wstring FormatDateNice(time_t t)
{
    if (t <= 0) return L"—";
    struct tm tm {};
    localtime_s(&tm, &t);
    static const wchar_t* months[] = {
        L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
        L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"
    };
    wchar_t buf[64];
    swprintf_s(buf, L"%d %s %02d", tm.tm_year + 1900, months[tm.tm_mon], tm.tm_mday);
    return buf;
}

static std::wstring FormatCountdown(time_t expiry)
{
    if (expiry <= 0) return L"—";
    time_t now = time(nullptr);
    long long diff = static_cast<long long>(expiry) - static_cast<long long>(now);
    if (diff <= 0) return L"Expired";
    long long days = diff / 86400;
    long long hours = (diff % 86400) / 3600;
    long long mins = (diff % 3600) / 60;
    long long secs = diff % 60;
    wchar_t buf[96];
    if (days > 0)
        swprintf_s(buf, L"%lldd %lldh %lldm %llds", days, hours, mins, secs);
    else if (hours > 0)
        swprintf_s(buf, L"%lldh %lldm %llds", hours, mins, secs);
    else
        swprintf_s(buf, L"%lldm %llds", mins, secs);
    return buf;
}

void DrawSettingsContent(Graphics& g, int w, int h, float sideW)
{
    float mx = sideW + 18.0f;
    float contentW = w - mx - 22.0f;

    DrawTextG(g, L"Settings", mx, TITLE_H + 22, 16, COL_TEXT, true);

    float boxY = TITLE_H + 52.0f;
    float boxH = 168.0f;
    DrawRoundedRect(g, RectF(mx, boxY, contentW, boxH), 10, COL_PANEL, COL_BORDER, 1.2f);

    std::wstring user = g_username;
    if (user.empty() && !KeyAuthApp.user_data.username.empty())
        user = StringToWString(KeyAuthApp.user_data.username);
    if (user.empty()) user = L"—";

    time_t createdT = 0, expiryT = 0;
    if (!KeyAuthApp.user_data.createdate.empty())
        ParseKeyAuthTime(KeyAuthApp.user_data.createdate, createdT);
    if (!KeyAuthApp.user_data.subscriptions.empty() &&
        !KeyAuthApp.user_data.subscriptions[0].expiry.empty())
        ParseKeyAuthTime(KeyAuthApp.user_data.subscriptions[0].expiry, expiryT);

    std::wstring created = FormatDateNice(createdT);
    std::wstring expiry  = FormatDateNice(expiryT);
    std::wstring remain  = FormatCountdown(expiryT);

    float ly = boxY + 16.0f;
    auto row = [&](const wchar_t* label, const std::wstring& value, const Color& valCol = COL_TEXT) {
        DrawTextG(g, label, mx + 18, ly, 13, COL_TEXT_DIM);
        DrawTextG(g, value, mx + 120, ly, 13, valCol);
        ly += 28.0f;
    };
    row(L"User", user);
    row(L"Created", created);
    row(L"Expires", expiry);
    row(L"Remaining", remain,
        remain == L"Expired" ? COL_RED : Color(255, 70, 210, 130));

    // Guest ID Reset label
    float textY = boxY + boxH + 20.0f;
    g_btnGuestReset = {};
    Color guestCol = g_guestApplied
        ? Color(255, 255, 255, 255)
        : Color(255, 220, 220, 230);
    DrawTextG(g, L"Guest ID Reset", mx + 18, textY, 15, guestCol, g_guestApplied);

    float btnW = 108.0f, btnH = 30.0f;
    float btnX = mx + contentW - btnW;
    float btnY = textY - 4.0f;
    g_btnSettingsInject = {
        (LONG)btnX, (LONG)btnY,
        (LONG)(btnX + btnW), (LONG)(btnY + btnH)
    };
    DrawRoundedRect(g,
        RectF((float)g_btnSettingsInject.left, (float)g_btnSettingsInject.top, btnW, btnH), 8,
        g_hoverSettingsInject ? COL_BTN_HOVER : COL_BTN, COL_BORDER, 1.1f);
    const wchar_t* btnLabel = g_guestApplied ? L"Unload" : L"Inject";
    float labelX = g_guestApplied
        ? (float)g_btnSettingsInject.left + 28.0f
        : (float)g_btnSettingsInject.left + 32.0f;
    DrawTextG(g, btnLabel, labelX, g_btnSettingsInject.top + 6, 13, COL_TEXT);

    // Keep UI open checkbox
    float chkY = (float)(h - 52);
    float chkX = mx;
    float box = 16.0f;
    g_chkKeepOpen = { (LONG)chkX, (LONG)chkY, (LONG)(chkX + 240), (LONG)(chkY + 22) };

    Color chkFill = g_keepUiOpenAfterInject
        ? Color(255, 90, 90, 200)
        : Color(200, 28, 28, 34);
    DrawRoundedRect(g, RectF(chkX, chkY + 2, box, box), 4, chkFill, COL_BORDER, 1.0f);
    if (g_keepUiOpenAfterInject) {
        Pen p(COL_TEXT, 1.8f);
        g.DrawLine(&p, chkX + 4, chkY + 10, chkX + 7, chkY + 14);
        g.DrawLine(&p, chkX + 7, chkY + 14, chkX + 13, chkY + 6);
    }
    DrawTextG(g, L"Keep UI open after inject", chkX + 24, chkY + 2, 12, COL_TEXT_DIM);

    g_btnInject = {};
    g_btnUninject = {};
}

void DrawInjection(Graphics& g, int w, int h) {
    // Sidebar
    float sideW = 130;
    SolidBrush sideBr(Color(180, 16, 16, 20));
    g.FillRectangle(&sideBr, 0, TITLE_H, (int)sideW, h - TITLE_H);

    auto drawNavItem = [&](RECT& rc, float y, const std::wstring& label, bool selected, bool hover) {
        rc = { 8, (LONG)y, (LONG)(sideW - 8), (LONG)(y + 34) };
        if (selected || hover) {
            DrawRoundedRect(g, RectF(8.0f, y, sideW - 16.0f, 34.0f), 8,
                Color(180, 32, 32, 40), Color(0, 0, 0, 0), 0);
        }
        Color col = selected ? COL_TEXT : (hover ? COL_TEXT : COL_TEXT_DIM);
        DrawTextG(g, label, 22, y + 8, 13, col, selected);
    };

    g_navInjectArea = {};
    g_btnSettingsNav = {};
    drawNavItem(g_navInjectArea, (float)(TITLE_H + 28), L"Injection", g_sideTab == 0, false);
    drawNavItem(g_btnSettingsNav, (float)(TITLE_H + 68), L"Settings",
        g_sideTab == 1, g_hoverSettingsNav && g_sideTab != 1);

    float mx = sideW + 18;

    if (g_sideTab == 1) {
        DrawSettingsContent(g, w, h, sideW);
    } else {
        DrawTextG(g, L"Inject", mx, TITLE_H + 22, 16, COL_TEXT, true);
        float boxY = TITLE_H + 52, boxH = 165;
        DrawRoundedRect(g, RectF(mx, boxY, w - mx - 22, boxH), 10, COL_PANEL, COL_BORDER, 1.2f);

        float ly = boxY + 20;
        auto row = [&](const wchar_t* label, const std::wstring& value, bool green = false) {
            DrawTextG(g, label, mx + 18, ly, 13, COL_TEXT_DIM);
            DrawTextG(g, value, mx + 112, ly, 13, green ? Color(255, 70, 210, 130) : COL_TEXT);
            ly += 28;
        };
        row(L"DLL", L"REDXCHEATS.dll");
        row(L"Status", g_statusText, true);
        row(L"Target", L"HD-Player.exe");
        row(L"Path", L"C:\\Windows\\Temp\\REDXCHEATS.dll");
        row(L"Author", L"REDXCHEATS");

        float contentW = w - mx - 22;
        float btnW = 112, btnH = 36, gap = 16;
        float totalBtnW = btnW * 2 + gap;
        float btnStartX = mx + (contentW - totalBtnW) / 2.0f;
        float btnY = h - 68;

        if (g_downloadPercent >= 0 && g_downloadPercent <= 100) {
            float barX = mx;
            float barW = contentW - 36;
            float barH = 10.0f;
            float barY = btnY - 28.0f;
            DrawRoundedRect(g, RectF(barX, barY, barW, barH), 5, Color(200, 40, 40, 48), Color(0,0,0,0), 0);
            float fillW = barW * (g_downloadPercent / 100.0f);
            if (fillW > 2.0f)
                DrawRoundedRect(g, RectF(barX, barY, fillW, barH), 5, Color(255, 40, 200, 90), Color(0,0,0,0), 0);
            wchar_t pct[32];
            swprintf_s(pct, L"%d%%", g_downloadPercent);
            DrawTextG(g, pct, barX + barW + 8, barY - 2, 12, COL_TEXT);
        }

        g_btnInject = { (LONG)btnStartX, (LONG)btnY, (LONG)(btnStartX + btnW), (LONG)(btnY + btnH) };
        g_btnUninject = { (LONG)(btnStartX + btnW + gap), (LONG)btnY, (LONG)(btnStartX + btnW * 2 + gap), (LONG)(btnY + btnH) };

        DrawRoundedRect(g, RectF((float)g_btnInject.left, (float)g_btnInject.top, btnW, btnH), 8,
            g_hoverInject ? COL_BTN_HOVER : COL_BTN, COL_BORDER, 1.1f);
        DrawTextG(g, L"Inject", g_btnInject.left + 36, g_btnInject.top + 9, 14, COL_TEXT);

        DrawRoundedRect(g, RectF((float)g_btnUninject.left, (float)g_btnUninject.top, btnW, btnH), 8,
            g_hoverUninject ? COL_BTN_HOVER : COL_BTN, COL_BORDER, 1.1f);
        DrawTextG(g, L"Clean", g_btnUninject.left + 36, g_btnUninject.top + 9, 14, COL_TEXT);
    }

    // Social icons
    float iconY = (float)(h - 70);
    float iconSize = 34;
    float iconX = 18;
    auto drawIconBtn = [&](RECT& rc, Image* img, bool hover, float x) {
        rc = { (LONG)x, (LONG)iconY, (LONG)(x + iconSize), (LONG)(iconY + iconSize) };
        Color bg = hover ? Color(220, 50, 50, 60) : Color(180, 32, 32, 38);
        DrawRoundedRect(g, RectF(x, iconY, iconSize, iconSize), 8, bg, Color(0,0,0,0), 0);
        if (img) {
            float pad = 6.0f;
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.DrawImage(img, x + pad, iconY + pad, iconSize - pad * 2, iconSize - pad * 2);
        }
    };
    drawIconBtn(g_btnDiscord, g_imgDiscord, g_hoverDiscord, iconX);
    drawIconBtn(g_btnYoutube, g_imgYoutube, g_hoverYoutube, iconX + iconSize + 12);
}

void DrawBuyKey(Graphics& g, int w, int h); // forward declaration
void DrawUpdateDll(Graphics& g, int w, int h);

void Paint(HWND hwnd) {
    PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);

    Graphics g(memDC);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

    SolidBrush bg(COL_BG);
    g.FillRectangle(&bg, 0, 0, w, h);

    if (g_currentPanel == Panel::Login)           DrawLogin(g, w, h);
    else if (g_currentPanel == Panel::RegisterKey) DrawRegisterKey(g, w, h);
    else if (g_currentPanel == Panel::RegisterAccount) DrawRegisterAccount(g, w, h);
    else if (g_currentPanel == Panel::BuyKey) {
        DrawRegisterKey(g, w, h); // background
        DrawBuyKey(g, w, h);
    }
    else if (g_currentPanel == Panel::UpdateDll) {
        DrawInjection(g, w, h); // background
        DrawUpdateDll(g, w, h);
    }
    else if (g_currentPanel == Panel::Loading)    DrawLoading(g, w, h);
    else                                         DrawInjection(g, w, h);

    DrawTitleBar(g, w);
    Pen glowPen(Color(60, 120, 100, 200), 1.5f);
    g.DrawRectangle(&glowPen, 0, 0, w - 1, h - 1);

    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp); DeleteObject(memBmp); DeleteDC(memDC);
    EndPaint(hwnd, &ps);
}

// ============================================================
//  Login / Register logic
// ============================================================
void DoLogin() {
    if (g_username.empty() || g_password.empty()) {
        ShowToast(L"Enter username & password", false);
        return;
    }
    g_currentPanel = Panel::Loading;
    InvalidateRect(g_hwnd, nullptr, FALSE);

    std::thread([] {
        try {
            std::string user = WStringToString(g_username);
            std::string pass = WStringToString(g_password);
            for (int i = 0; i < 40 && !g_keyauthReady; ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));

            KeyAuthApp.login(user, pass);

            if (KeyAuthApp.response.success) {
                g_activated = true;
                SaveLoginCredentials(user.c_str(), pass.c_str());
                ShowToast(L"Login successful", true);
                std::this_thread::sleep_for(std::chrono::milliseconds(1000));
                g_currentPanel = Panel::Injection;
            } else {
                std::wstring msg = L"Login failed";
                if (!KeyAuthApp.response.message.empty())
                    msg = StringToWString(KeyAuthApp.response.message);
                ShowToast(msg, false);
                g_currentPanel = Panel::Login;
            }
        } catch (...) {
            ShowToast(L"Auth error – check credentials", false);
            g_currentPanel = Panel::Login;
        }
        InvalidateRect(g_hwnd, nullptr, FALSE);
    }).detach();
}

void DoRegister() {
    if (g_username.empty() || g_password.empty() || g_licenseKey.empty()) {
        ShowToast(L"Fill all fields", false);
        return;
    }

    // Confirmation popup
    std::wstring confirmMsg = L"Username : " + g_username + L"\nPassword : " + g_password + L"\n\nAre you sure? Press OK to create.";
    int choice = MessageBoxW(g_hwnd, confirmMsg.c_str(), L"Confirm Account", MB_OKCANCEL | MB_ICONQUESTION | MB_TOPMOST);
    if (choice != IDOK) return;

    g_currentPanel = Panel::Loading;
    InvalidateRect(g_hwnd, nullptr, FALSE);

    std::thread([] {
        try {
            std::string user = WStringToString(g_username);
            std::string pass = WStringToString(g_password);
            std::string key  = WStringToString(g_licenseKey);

            for (int i = 0; i < 40 && !g_keyauthReady; ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));

            KeyAuthApp.regstr(user, pass, key);   // KeyAuth register

            if (KeyAuthApp.response.success) {
                g_activated = true;
                SaveLoginCredentials(user.c_str(), pass.c_str());
                ShowToast(L"Account created successfully", true);
                std::this_thread::sleep_for(std::chrono::milliseconds(1000));
                g_currentPanel = Panel::Injection;
            } else {
                std::wstring msg = L"Registration failed";
                if (!KeyAuthApp.response.message.empty())
                    msg = StringToWString(KeyAuthApp.response.message);
                ShowToast(msg, false);
                g_currentPanel = Panel::RegisterAccount;
            }
        } catch (...) {
            ShowToast(L"Register error", false);
            g_currentPanel = Panel::RegisterAccount;
        }
        InvalidateRect(g_hwnd, nullptr, FALSE);
    }).detach();
}

void ShowBuyKeyPopup() {
    // Custom panel with real Discord / WhatsApp buttons (not Yes/No)
    g_currentPanel = Panel::BuyKey;
    if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
}

void DrawBuyKey(Graphics& g, int w, int h) {
    g_btnDiscord = {};
    g_btnYoutube = {};

    // Dim backdrop
    SolidBrush dim(Color(160, 0, 0, 0));
    g.FillRectangle(&dim, 0, TITLE_H, w, h - TITLE_H);

    float boxW = 320, boxH = 180;
    float boxX = (w - boxW) / 2.0f;
    float boxY = TITLE_H + (h - TITLE_H - boxH) / 2.0f;
    DrawRoundedRect(g, RectF(boxX, boxY, boxW, boxH), 12, COL_PANEL, COL_BORDER, 1.5f);

    // Title
    DrawTextG(g, L"Please buy a key", boxX + 24, boxY + 28, 16, COL_TEXT, true);

    // Close X (top right of box)
    float cx = boxX + boxW - 36, cy = boxY + 14;
    g_btnBuyClose = { (LONG)cx, (LONG)cy, (LONG)(cx + 24), (LONG)(cy + 24) };
    Color xCol = g_hoverBuyClose ? COL_RED : COL_TEXT_DIM;
    Pen xPen(xCol, 2.0f);
    g.DrawLine(&xPen, cx + 6, cy + 6, cx + 18, cy + 18);
    g.DrawLine(&xPen, cx + 18, cy + 6, cx + 6, cy + 18);

    // Discord + WhatsApp buttons
    float btnW = 120, btnH = 38;
    float gap = 16;
    float total = btnW * 2 + gap;
    float startX = boxX + (boxW - total) / 2.0f;
    float btnY = boxY + boxH - 70;

    g_btnBuyDiscord = { (LONG)startX, (LONG)btnY, (LONG)(startX + btnW), (LONG)(btnY + btnH) };
    g_btnBuyWhatsapp = { (LONG)(startX + btnW + gap), (LONG)btnY, (LONG)(startX + btnW * 2 + gap), (LONG)(btnY + btnH) };

    DrawRoundedRect(g, RectF(startX, btnY, btnW, btnH), 8,
        g_hoverBuyDiscord ? COL_BTN_HOVER : COL_BTN, COL_BORDER, 1.1f);
    DrawTextG(g, L"Discord", startX + 32, btnY + 10, 14, COL_TEXT, true);

    DrawRoundedRect(g, RectF(startX + btnW + gap, btnY, btnW, btnH), 8,
        g_hoverBuyWhatsapp ? COL_BTN_HOVER : COL_BTN, COL_BORDER, 1.1f);
    DrawTextG(g, L"WhatsApp", startX + btnW + gap + 24, btnY + 10, 14, COL_TEXT, true);
}

// Do NOT call KeyAuthApp.license() here — that CONSUMES the key.
// Only regstr(user, pass, key) should use the key (on Create).
void VerifyKeyAndContinue() {
    if (g_licenseKey.empty()) {
        ShowToast(L"Enter a license key", false);
        return;
    }
    if (g_licenseKey.size() < 8) {
        ShowToast(L"Key looks too short", false);
        return;
    }
    g_currentPanel = Panel::RegisterAccount;
    g_editingUser = true;
    if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
}

// forceUpdate: true = download new DLL; false = use existing
static void RunInjectThread(bool forceUpdate = false)
{
    if (g_injectBusy) return;
    g_injectBusy = true;
    std::string verCopy = g_pendingRemoteVer;
    std::thread([forceUpdate, verCopy] {
        auto onProgress = [](int pct) {
            g_downloadPercent = pct;
            if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
        };
        auto onStatus = [](const char* msg, bool ok) {
            g_statusText = StringToWString(msg);
            ShowToast(g_statusText, ok);
            if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
        };
        std::string msg;
        bool ok = Injector::InjectExampleDLL(msg, onProgress, onStatus, forceUpdate, verCopy);
        g_downloadPercent = -2;
        g_injectBusy = false;
        if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
        if (ok && !g_keepUiOpenAfterInject) {
            Sleep(1200);
            if (g_hwnd) PostMessage(g_hwnd, WM_CLOSE, 0, 0);
        }
    }).detach();
}

// Called when Inject is pressed:
// 1) Download GitHub Update.txt -> REDX_Update_Checker.txt
// 2) Compare with REDX_Update.txt
// 3) Different → Update/Ignore popup; same → inject
static void OnInjectPressed()
{
    if (g_injectBusy) return;
    ShowToast(L"Checking for updates...", true);

    std::thread([] {
        std::string remoteVer;
        bool needUpdate = Injector::IsVersionUpdateAvailable(remoteVer);
        std::string localVer = Injector::ReadLocalVersion();

        if (needUpdate) {
            g_pendingRemoteVer = remoteVer.empty() ? "new" : remoteVer;
            g_currentPanel = Panel::UpdateDll;
            if (g_hwnd) {
                InvalidateRect(g_hwnd, nullptr, FALSE);
                std::wstring tip = L"Update available: ";
                tip += StringToWString(localVer.empty() ? "?" : localVer);
                tip += L" -> ";
                tip += StringToWString(remoteVer.empty() ? "?" : remoteVer);
                ShowToast(tip, true);
            }
        } else {
            if (!remoteVer.empty()) {
                std::wstring tip = L"DLL version OK (";
                tip += StringToWString(remoteVer);
                tip += L")";
                ShowToast(tip, true);
            }
            RunInjectThread(false);
        }
    }).detach();
}

void DrawUpdateDll(Graphics& g, int w, int h) {
    g_btnDiscord = {};
    g_btnYoutube = {};

    SolidBrush dim(Color(160, 0, 0, 0));
    g.FillRectangle(&dim, 0, TITLE_H, w, h - TITLE_H);

    float boxW = 340, boxH = 190;
    float boxX = (w - boxW) / 2.0f;
    float boxY = TITLE_H + (h - TITLE_H - boxH) / 2.0f;
    DrawRoundedRect(g, RectF(boxX, boxY, boxW, boxH), 12, COL_PANEL, COL_BORDER, 1.5f);

    DrawTextG(g, L"New version detected", boxX + 24, boxY + 24, 16, COL_TEXT, true);
    DrawTextG(g, L"Please Update THE PANEL", boxX + 24, boxY + 52, 13, COL_TEXT_DIM);

    std::wstring verLine = L"Remote: ";
    verLine += StringToWString(g_pendingRemoteVer.empty() ? "?" : g_pendingRemoteVer);
    DrawTextG(g, verLine, boxX + 24, boxY + 78, 12, COL_TEXT_DIM);

    float btnW = 120, btnH = 38, gap = 16;
    float total = btnW * 2 + gap;
    float startX = boxX + (boxW - total) / 2.0f;
    float btnY = boxY + boxH - 64;

    g_btnUpdateYes = { (LONG)startX, (LONG)btnY, (LONG)(startX + btnW), (LONG)(btnY + btnH) };
    g_btnUpdateNo  = { (LONG)(startX + btnW + gap), (LONG)btnY, (LONG)(startX + btnW * 2 + gap), (LONG)(btnY + btnH) };

    DrawRoundedRect(g, RectF(startX, btnY, btnW, btnH), 8,
        g_hoverUpdateYes ? COL_BTN_HOVER : COL_BTN, COL_BORDER, 1.1f);
    DrawTextG(g, L"Update", startX + 36, btnY + 10, 14, COL_TEXT, true);

    DrawRoundedRect(g, RectF(startX + btnW + gap, btnY, btnW, btnH), 8,
        g_hoverUpdateNo ? COL_BTN_HOVER : COL_BTN, COL_BORDER, 1.1f);
    DrawTextG(g, L"Ignore", startX + btnW + gap + 38, btnY + 10, 14, COL_TEXT, true);
}

// ============================================================
//  Window Proc
// ============================================================
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        CenterWindow(hwnd);
        SetTimer(hwnd, 1, 16, nullptr);
        return 0;

    case WM_TIMER:
        // Blinking caret on Key page
        if (g_currentPanel == Panel::RegisterKey) {
            DWORD now = GetTickCount();
            if (now - g_lastCaretToggle > 500) {
                g_caretVisible = !g_caretVisible;
                g_lastCaretToggle = now;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        if (g_currentPanel == Panel::Loading) {
            g_spinnerAngle += 8.0f;
            if (g_spinnerAngle >= 360.0f) g_spinnerAngle -= 360.0f;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        if (g_injectBusy || (g_downloadPercent >= 0 && g_downloadPercent <= 100)) {
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        // Refresh Settings countdown ~1/sec
        if (g_currentPanel == Panel::Injection && g_sideTab == 1) {
            static int s_cdTick = 0;
            if (++s_cdTick >= 60) {
                s_cdTick = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        if (g_toast.active) {
            if (g_toast.life > 170) g_toast.alpha = min(255, g_toast.alpha + 20);
            else if (g_toast.life < 40) g_toast.alpha = max(0, g_toast.alpha - 12);
            g_toast.life--;
            if (g_toast.life <= 0) {
                g_toast.active = false;
                ShowWindow(g_toastHwnd, SW_HIDE);
            } else {
                ShowWindow(g_toastHwnd, SW_SHOWNOACTIVATE);
                InvalidateRect(g_toastHwnd, nullptr, FALSE);
            }
        }
        return 0;

    case WM_PAINT: Paint(hwnd); return 0;
    case WM_ERASEBKGND: return 1;

    case WM_LBUTTONDOWN: {
        POINT pt = { LOWORD(lParam), HIWORD(lParam) };
        if (PtInRect(&g_btnClose, pt)) { PostMessage(hwnd, WM_CLOSE, 0, 0); return 0; }
        if (PtInRect(&g_btnMin, pt)) { ShowWindow(hwnd, SW_MINIMIZE); return 0; }
        if (PtInRect(&g_btnMax, pt)) {
            WINDOWPLACEMENT wp{ sizeof(wp) };
            GetWindowPlacement(hwnd, &wp);
            ShowWindow(hwnd, wp.showCmd == SW_MAXIMIZE ? SW_RESTORE : SW_MAXIMIZE);
            return 0;
        }

        // Social icons only on Login / Injection (disabled on Register pages)
        if (g_currentPanel == Panel::Login || g_currentPanel == Panel::Injection) {
            if (PtInRect(&g_btnDiscord, pt)) {
                ShellExecuteA(nullptr, "open", "https://discord.gg/jkAYJGfV4J", nullptr, nullptr, SW_SHOWNORMAL);
                return 0;
            }
            if (PtInRect(&g_btnYoutube, pt)) {
                ShellExecuteA(nullptr, "open", "https://www.youtube.com/@REDXCHEATS-1", nullptr, nullptr, SW_SHOWNORMAL);
                return 0;
            }
        }

        // ========== BUY KEY PANEL ==========
        if (g_currentPanel == Panel::BuyKey) {
            if (PtInRect(&g_btnBuyClose, pt)) {
                g_currentPanel = Panel::RegisterKey;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (PtInRect(&g_btnBuyDiscord, pt)) {
                ShellExecuteA(nullptr, "open", "https://discord.gg/jkAYJGfV4J", nullptr, nullptr, SW_SHOWNORMAL);
                return 0;
            }
            if (PtInRect(&g_btnBuyWhatsapp, pt)) {
                ShellExecuteA(nullptr, "open", "https://chat.whatsapp.com/JdECnhZDIba3WLen1fNwY4", nullptr, nullptr, SW_SHOWNORMAL);
                return 0;
            }
            return 0;
        }

        // ========== UPDATE DLL PANEL ==========
        if (g_currentPanel == Panel::UpdateDll) {
            if (PtInRect(&g_btnUpdateYes, pt)) {
                g_currentPanel = Panel::Injection;
                InvalidateRect(hwnd, nullptr, FALSE);
                RunInjectThread(true);  // Update = re-download
                return 0;
            }
            if (PtInRect(&g_btnUpdateNo, pt)) {
                g_currentPanel = Panel::Injection;
                InvalidateRect(hwnd, nullptr, FALSE);
                RunInjectThread(false); // Ignore = existing DLL
                return 0;
            }
            return 0;
        }

        // ========== LOGIN ==========
        if (g_currentPanel == Panel::Login) {
            if (PtInRect(&g_fieldUser, pt)) { g_editingUser = true; InvalidateRect(hwnd, nullptr, FALSE); }
            else if (PtInRect(&g_fieldPass, pt)) { g_editingUser = false; InvalidateRect(hwnd, nullptr, FALSE); }
            else if (PtInRect(&g_btnLogin, pt)) DoLogin();
            else if (PtInRect(&g_linkNoAccount, pt)) {
                g_currentPanel = Panel::RegisterKey;
                g_licenseKey.clear();
                g_editingUser = true;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        // ========== REGISTER KEY ==========
        if (g_currentPanel == Panel::RegisterKey) {
            // Back first (highest priority)
            if (PtInRect(&g_btnBack, pt)) {
                g_currentPanel = Panel::Login;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (PtInRect(&g_fieldKey, pt)) {
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            else if (PtInRect(&g_btnNext, pt)) {
                VerifyKeyAndContinue();   // verify key then go to Create Account
            }
            else if (PtInRect(&g_linkNoKey, pt)) {
                ShowBuyKeyPopup();
            }
            return 0;
        }

        // ========== REGISTER ACCOUNT ==========
        if (g_currentPanel == Panel::RegisterAccount) {
            // Back first
            if (PtInRect(&g_btnBack, pt)) {
                g_currentPanel = Panel::RegisterKey;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (PtInRect(&g_fieldUser, pt)) { g_editingUser = true; InvalidateRect(hwnd, nullptr, FALSE); }
            else if (PtInRect(&g_fieldPass, pt)) { g_editingUser = false; InvalidateRect(hwnd, nullptr, FALSE); }
            else if (PtInRect(&g_btnCreate, pt)) DoRegister();
            return 0;
        }

        // ========== INJECTION ==========
        if (g_currentPanel == Panel::Injection) {
            if (PtInRect(&g_btnSettingsNav, pt)) {
                g_sideTab = 1;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (PtInRect(&g_navInjectArea, pt)) {
                g_sideTab = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (g_sideTab == 1) {
                if (PtInRect(&g_chkKeepOpen, pt)) {
                    g_keepUiOpenAfterInject = !g_keepUiOpenAfterInject;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (PtInRect(&g_btnSettingsInject, pt)) {
                    if (g_guestBusy) return 0;
                    g_guestBusy = true;
                    const bool unloading = g_guestApplied;
                    ShowToast(unloading ? L"Guest Reset removing..." : L"Guest Reset injecting...", true);
                    std::thread([unloading] {
                        std::wstring msg;
                        bool ok = unloading ? GuestReset::Remove(msg) : GuestReset::Apply(msg);
                        if (ok) {
                            g_guestApplied = !unloading;
                            Beep(500, 500);
                        } else {
                            Beep(2000, 500);
                        }
                        ShowToast(msg, ok);
                        g_guestBusy = false;
                        if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
                    }).detach();
                    return 0;
                }
                return 0;
            }
            if (g_sideTab == 0) {
                if (PtInRect(&g_btnInject, pt)) OnInjectPressed();
                else if (PtInRect(&g_btnUninject, pt)) {
                    std::thread([] {
                        std::string msg;
                        bool ok = Injector::UninjectExample(msg);
                        ShowToast(StringToWString(msg), ok);
                    }).detach();
                }
            }
        }
        return 0;
    }

    case WM_MOUSEMOVE: {
        POINT pt = { LOWORD(lParam), HIWORD(lParam) };
        bool hc = PtInRect(&g_btnClose, pt), hm = PtInRect(&g_btnMin, pt), hx = PtInRect(&g_btnMax, pt);
        bool hl = PtInRect(&g_btnLogin, pt), hi = PtInRect(&g_btnInject, pt), hu = PtInRect(&g_btnUninject, pt);
        bool hd = PtInRect(&g_btnDiscord, pt), hy = PtInRect(&g_btnYoutube, pt);
        bool hn = PtInRect(&g_btnNext, pt), hcr = PtInRect(&g_btnCreate, pt), hb = PtInRect(&g_btnBack, pt);
        bool hna = PtInRect(&g_linkNoAccount, pt), hnk = PtInRect(&g_linkNoKey, pt);
        bool hs = PtInRect(&g_btnSettingsNav, pt);
        bool hsi = PtInRect(&g_btnSettingsInject, pt);
        bool hbd = PtInRect(&g_btnBuyDiscord, pt), hbw = PtInRect(&g_btnBuyWhatsapp, pt);
        bool hbx = PtInRect(&g_btnBuyClose, pt);
        bool huy = PtInRect(&g_btnUpdateYes, pt), hun = PtInRect(&g_btnUpdateNo, pt);

        if (hc != g_hoverClose || hm != g_hoverMin || hx != g_hoverMax ||
            hl != g_hoverLogin || hi != g_hoverInject || hu != g_hoverUninject ||
            hd != g_hoverDiscord || hy != g_hoverYoutube ||
            hn != g_hoverNext || hcr != g_hoverCreate || hb != g_hoverBack ||
            hna != g_hoverNoAccount || hnk != g_hoverNoKey ||
            hs != g_hoverSettingsNav || hsi != g_hoverSettingsInject ||
            hbd != g_hoverBuyDiscord || hbw != g_hoverBuyWhatsapp || hbx != g_hoverBuyClose ||
            huy != g_hoverUpdateYes || hun != g_hoverUpdateNo) {
            g_hoverClose = hc; g_hoverMin = hm; g_hoverMax = hx;
            g_hoverLogin = hl; g_hoverInject = hi; g_hoverUninject = hu;
            g_hoverDiscord = hd; g_hoverYoutube = hy;
            g_hoverNext = hn; g_hoverCreate = hcr; g_hoverBack = hb;
            g_hoverNoAccount = hna; g_hoverNoKey = hnk;
            g_hoverSettingsNav = hs;
            g_hoverSettingsInject = hsi;
            g_hoverBuyDiscord = hbd; g_hoverBuyWhatsapp = hbw; g_hoverBuyClose = hbx;
            g_hoverUpdateYes = huy; g_hoverUpdateNo = hun;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }

    case WM_CHAR: {
        if (g_currentPanel == Panel::Login || g_currentPanel == Panel::RegisterAccount) {
            wchar_t ch = (wchar_t)wParam;
            if (ch == VK_BACK) {
                if (g_editingUser && !g_username.empty()) g_username.pop_back();
                else if (!g_editingUser && !g_password.empty()) g_password.pop_back();
            } else if (ch == VK_RETURN) {
                if (g_currentPanel == Panel::Login) DoLogin();
                else DoRegister();
            } else if (ch >= 32) {
                if (g_editingUser) g_username += ch;
                else g_password += ch;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (g_currentPanel == Panel::RegisterKey) {
            wchar_t ch = (wchar_t)wParam;
            if (ch == VK_BACK) {
                if (!g_licenseKey.empty()) g_licenseKey.pop_back();
            } else if (ch == VK_RETURN) {
                VerifyKeyAndContinue();
            } else if (ch >= 32) {
                g_licenseKey += ch;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        return 0;
    }

    case WM_KEYDOWN:
        if (wParam == VK_TAB) {
            if (g_currentPanel == Panel::Login || g_currentPanel == Panel::RegisterAccount) {
                g_editingUser = !g_editingUser;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        // Ctrl+V paste support
        if (wParam == 'V' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            if (!OpenClipboard(hwnd)) return 0;
            HANDLE hData = GetClipboardData(CF_UNICODETEXT);
            if (hData) {
                wchar_t* text = (wchar_t*)GlobalLock(hData);
                if (text) {
                    std::wstring clip = text;
                    // strip newlines / spaces edges
                    while (!clip.empty() && (clip.back() == L'\r' || clip.back() == L'\n' || clip.back() == L' '))
                        clip.pop_back();
                    if (g_currentPanel == Panel::RegisterKey) {
                        g_licenseKey = clip;
                    } else if (g_currentPanel == Panel::Login || g_currentPanel == Panel::RegisterAccount) {
                        if (g_editingUser) g_username = clip;
                        else g_password = clip;
                    }
                    GlobalUnlock(hData);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            CloseClipboard();
            return 0;
        }
        return 0;

    case WM_NCHITTEST: {
        LRESULT hit = DefWindowProc(hwnd, msg, wParam, lParam);
        if (hit == HTCLIENT) {
            POINT pt{ LOWORD(lParam), HIWORD(lParam) };
            ScreenToClient(hwnd, &pt);
            if (pt.y < TITLE_H && !PtInRect(&g_btnClose, pt) && !PtInRect(&g_btnMin, pt) && !PtInRect(&g_btnMax, pt))
                return HTCAPTION;
        }
        return hit;
    }

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        if (g_toastHwnd) DestroyWindow(g_toastHwnd);
        FreeImages();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int nCmdShow) {
    // Light anti-crack at startup only (background guard disabled — was closing EXE)
    LightProtect::RunStartupCheck();
    Injector::ClearCheckerOnStartup();
    // LightProtect::StartBackgroundGuard(); // enable later if needed

    GdiplusStartupInput gdiplusStartupInput;
    GdiplusStartup(&g_gdiplusToken, &gdiplusStartupInput, nullptr);

    // Load shared credentials
    std::wstring savedUser, savedPass;
    if (LoadLoginCredentials(savedUser, savedPass)) {
        g_username = savedUser;
        g_password = savedPass;
    }

    LoadImages();
    PlayStartupSound();

    try {
        KeyAuthApp.init();
        // If KeyAuth reports outdated version → message + delete EXE
        LightProtect::CheckKeyAuthVersion(KeyAuthApp);
    } catch (...) {}
    g_keyauthReady = true;

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = APP_CLASS;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APPICON));
    wc.hIconSm = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APPICON));
    RegisterClassExW(&wc);

    g_hwnd = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_LAYERED | WS_EX_WINDOWEDGE,
        APP_CLASS, L"REDXCHEATS", WS_POPUP | WS_VISIBLE | WS_MINIMIZEBOX | WS_MAXIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, WIN_W, WIN_H, nullptr, nullptr, hInstance, nullptr);

    SetLayeredWindowAttributes(g_hwnd, 0, 245, LWA_ALPHA);

    HICON hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APPICON));
    if (hIcon) {
        SendMessageW(g_hwnd, WM_SETICON, ICON_BIG, (LPARAM)hIcon);
        SendMessageW(g_hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hIcon);
    }

    HMODULE hDwm = LoadLibraryW(L"dwmapi.dll");
    if (hDwm) {
        auto DwmSet = (HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD))GetProcAddress(hDwm, "DwmSetWindowAttribute");
        if (DwmSet) { int corner = 2; DwmSet(g_hwnd, 33, &corner, sizeof(corner)); }
    }

    CreateToastWindow(hInstance);
    CenterWindow(g_hwnd);
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    GdiplusShutdown(g_gdiplusToken);
    return (int)msg.wParam;
}
