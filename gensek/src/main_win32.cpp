// main_win32.cpp - GENSEK on Windows: a Win32 window drawn with DirectX 11, calling GenApp::frame() once per frame.
// Adapted from Dear ImGui's example_win32_directx11, as Rezidentura's own main_win32.cpp is.
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "gfx.h"
#include "ui.h"
#include "audio.h"
#include <d3d11.h>
#include <filesystem>
#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>

static ID3D11Device* g_dev = nullptr;
static ID3D11DeviceContext* g_ctx = nullptr;
static IDXGISwapChain* g_swap = nullptr;
static ID3D11RenderTargetView* g_rtv = nullptr;
static bool g_occluded = false;
static UINT g_resizeW = 0, g_resizeH = 0;
static int g_wake = 0;
static GenApp* g_app = nullptr;

static void createRenderTarget() {
    ID3D11Texture2D* back = nullptr;
    g_swap->GetBuffer(0, IID_PPV_ARGS(&back));
    if (back) { g_dev->CreateRenderTargetView(back, nullptr, &g_rtv); back->Release(); }
}
static void cleanupRenderTarget() { if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; } }
static bool createDevice(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd; ZeroMemory(&sd, sizeof sd);
    sd.BufferCount = 2; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60; sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd; sd.SampleDesc.Count = 1; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL level;
    const D3D_FEATURE_LEVEL levels[2] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    HRESULT r = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd, &g_swap, &g_dev, &level, &g_ctx);
    if (r == DXGI_ERROR_UNSUPPORTED)
        r = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd, &g_swap, &g_dev, &level, &g_ctx);
    if (r != S_OK) return false;
    createRenderTarget();
    return true;
}
static void cleanupDevice() {
    cleanupRenderTarget();
    if (g_swap) { g_swap->Release(); g_swap = nullptr; }
    if (g_ctx) { g_ctx->Release(); g_ctx = nullptr; }
    if (g_dev) { g_dev->Release(); g_dev = nullptr; }
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static LRESULT WINAPI wndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    g_wake = 4;
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return true;
    switch (msg) {
        case WM_SIZE:
            if (wParam == SIZE_MINIMIZED) return 0;
            g_resizeW = (UINT)LOWORD(lParam); g_resizeH = (UINT)HIWORD(lParam);
            return 0;
        case WM_GETMINMAXINFO: { MINMAXINFO* m = (MINMAXINFO*)lParam; m->ptMinTrackSize.x = 1100; m->ptMinTrackSize.y = 650; return 0; }
        case WM_SYSCOMMAND: if ((wParam & 0xfff0) == SC_KEYMENU) return 0; break;
        case WM_CLOSE: if (g_app) g_app->autosave(); break;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static std::string utf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

static void setFullscreen(HWND hwnd, bool on) {
    static WINDOWPLACEMENT before = {sizeof(WINDOWPLACEMENT)};
    DWORD style = (DWORD)GetWindowLongW(hwnd, GWL_STYLE);
    if (on) {
        MONITORINFO mi = {sizeof(mi)};
        if (!GetWindowPlacement(hwnd, &before) || !GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) return;
        SetWindowLongW(hwnd, GWL_STYLE, (LONG)(style & ~(DWORD)(WS_OVERLAPPEDWINDOW | WS_MAXIMIZE)));
        SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        SetWindowLongW(hwnd, GWL_STYLE, (LONG)(style | WS_OVERLAPPEDWINDOW));
        SetWindowPlacement(hwnd, &before);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    ImGui_ImplWin32_EnableDpiAwareness();
    WNDCLASSEXW wc = {sizeof(wc), CS_CLASSDC, wndProc, 0L, 0L, hInst, LoadIcon(nullptr, IDI_APPLICATION), LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"GensekWindow", nullptr};
    RegisterClassExW(&wc);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;

    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dirW(exe);
    dirW = dirW.substr(0, dirW.find_last_of(L"\\/"));
    std::string dir = utf8(dirW);

    GenApp app;
    // saved games go to "Saved Games\Gensek"; a portable.txt beside the program keeps them in a saves folder beside it
    app.saveDir = dir + "\\saves";
    if (GetFileAttributesW((dirW + L"\\portable.txt").c_str()) == INVALID_FILE_ATTRIBUTES) {
        PWSTR known = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_SavedGames, KF_FLAG_CREATE, nullptr, &known)) && known) {
            app.saveDir = utf8(std::wstring(known) + L"\\Gensek");
            CoTaskMemFree(known);
        }
    }
    g_app = &app;

    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    float sw = (float)(mi.rcWork.right - mi.rcWork.left), sh = (float)(mi.rcWork.bottom - mi.rcWork.top);
    float scale = std::max(0.6f, std::min(2.6f, std::min(sw / 1600.f, (sh - 30) / 1000.f)));
    app.S = scale;

    HWND hwnd = CreateWindowW(wc.lpszClassName, L"Gensek", WS_OVERLAPPEDWINDOW, mi.rcWork.left, mi.rcWork.top, (int)sw, (int)sh, nullptr, nullptr, wc.hInstance, nullptr);
    if (!createDevice(hwnd)) {
        cleanupDevice();
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        MessageBoxW(nullptr, L"DirectX 11 could not be started on this computer.", L"Gensek", MB_ICONERROR);
        return 1;
    }
    ShowWindow(hwnd, SW_SHOWMAXIMIZED);
    UpdateWindow(hwnd);

    wchar_t winDir[MAX_PATH];
    GetWindowsDirectoryW(winDir, MAX_PATH);
    // the fonts folder beside the program, or gensek/fonts one folder up when run from dist
    std::string fonts = dir + "\\fonts";
    if (GetFileAttributesW((dirW + L"\\fonts").c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW((dirW + L"\\..\\fonts").c_str()) != INVALID_FILE_ATTRIBUTES) fonts = dir + "\\..\\fonts";
    gfx::loadFonts(fonts, scale, utf8(std::wstring(winDir) + L"\\Fonts\\georgia.ttf"));
    gfx::texApi.create = [](const Img& im) -> ImTextureID {
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = (UINT)im.w; td.Height = (UINT)im.h; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA sd = {};
        sd.pSysMem = im.px.data(); sd.SysMemPitch = (UINT)im.w * 4;
        ID3D11Texture2D* t = nullptr;
        if (im.w <= 0 || im.h <= 0 || FAILED(g_dev->CreateTexture2D(&td, &sd, &t))) return (ImTextureID)0;
        D3D11_SHADER_RESOURCE_VIEW_DESC vd = {};
        vd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; vd.Texture2D.MipLevels = 1;
        ID3D11ShaderResourceView* v = nullptr;
        g_dev->CreateShaderResourceView(t, &vd, &v);
        t->Release();
        return (ImTextureID)v;
    };
    gfx::texApi.destroy = [](ImTextureID id) { if (id) ((ID3D11ShaderResourceView*)id)->Release(); };
    for (const wchar_t* up : {L"", L"\\.."}) {
        std::wstring d = dirW + up; std::string du = utf8(d);
        if (app.soundDir.empty() && GetFileAttributesW((d + L"\\sounds\\click.wav").c_str()) != INVALID_FILE_ATTRIBUTES) app.soundDir = du + "\\sounds";
        if (app.musicPath.empty() && GetFileAttributesW((d + L"\\music\\title.mp3").c_str()) != INVALID_FILE_ATTRIBUTES) app.musicPath = du + "\\music\\title.mp3";
    }
    app.init();

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_dev, g_ctx);

    bool done = false, full = false;
    while (!done) {
        if (g_wake <= 0) MsgWaitForMultipleObjects(0, nullptr, FALSE, 250, QS_ALLINPUT);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            g_wake = 10;
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;
        if (g_occluded && g_swap->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED) { Sleep(10); continue; }
        g_occluded = false;
        if (g_resizeW != 0 && g_resizeH != 0) {
            cleanupRenderTarget();
            g_swap->ResizeBuffers(0, g_resizeW, g_resizeH, DXGI_FORMAT_UNKNOWN, 0);
            g_resizeW = g_resizeH = 0;
            createRenderTarget();
        }
        if (app.fullscreen != full) { full = app.fullscreen; setFullscreen(hwnd, full); }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        app.frame();
        ImGui::Render();
        const float clear[4] = {0.16f, 0.12f, 0.09f, 1.0f};
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_ctx->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        HRESULT hr = g_swap->Present(1, 0);
        g_occluded = (hr == DXGI_STATUS_OCCLUDED);
        if (g_wake > 0) g_wake--;
        if (io.WantTextInput) g_wake = 2;
        if (app.wantQuit) { app.autosave(); done = true; }
    }
    audio::shutdown();
    gfx::forgetTextures("");
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    cleanupDevice();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
