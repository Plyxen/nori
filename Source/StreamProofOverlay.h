#pragma once

#if defined(_MSC_VER)
#pragma comment(lib, "d3d9.lib")
#endif

#include <windows.h>
#include <d3d9.h>
#include <shlobj.h>
#include <cstring>
#include <filesystem>

#if defined(_MSC_VER)
#pragma comment(lib, "shell32.lib")
#endif

#include <imgui/imgui.h>
#include <imgui/imgui_impl_dx9.h>
#include <imgui/imgui_impl_win32.h>
#include "Helpers.h"

// true while the stream-proof overlay is rendering/presenting its own device (bypasses the shared-vtable Present/Reset hooks)
extern bool g_streamProofOverlayFrame;

// A click-through, capture-excluded overlay window (WDA_EXCLUDEFROMCAPTURE):
// visible on the local monitor, invisible to OBS / Discord / Windows captures.
// Renders its own ImGui context on a D3D9 device; black is the transparency key.
class StreamProofOverlay {
public:
    bool initialize() noexcept
    {
        if (ready)
            return true;

        WNDCLASSEXW wc{ };
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"OsirisStreamOverlay";
        RegisterClassExW(&wc);

        int initW = 1920, initH = 1440;
        if (const HWND game = FindWindowW(L"Valve001", nullptr)) {
            RECT grc{ };
            if (GetClientRect(game, &grc) && grc.right > 0 && grc.bottom > 0) {
                initW = grc.right;
                initH = grc.bottom;
            }
        }

        hwnd = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            wc.lpszClassName, L"", WS_POPUP,
            0, 0, initW, initH, nullptr, nullptr, wc.hInstance, nullptr);
        if (!hwnd)
            return false;

        // black (0,0,0) = transparent
        SetLayeredWindowAttributes(hwnd, RGB(0, 0, 0), 255, LWA_COLORKEY);

        // exclude from OBS game/window capture, Discord screen share, Windows.Graphics.Capture, BitBlt/PrintWindow
        if (!SetWindowDisplayAffinity(hwnd, 0x11 /* WDA_EXCLUDEFROMCAPTURE */))
            SetWindowDisplayAffinity(hwnd, WDA_MONITOR);

        D3DPRESENT_PARAMETERS pp{ };
        fillParams(pp, initW, initH);

        // plain D3D9 device first: it presents to layered color-keyed windows reliably (D3D9Ex can stall/ghost on them),
        // fall back to D3D9Ex if plain creation fails
        if (d3d = Direct3DCreate9(D3D_SDK_VERSION); d3d) {
            if (FAILED(d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd,
                    D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE | D3DCREATE_MULTITHREADED, &pp, &device))) {
                d3d->Release();
                d3d = nullptr;
            }
        }
        if (!device) {
            IDirect3D9Ex* d3dEx = nullptr;
            IDirect3DDevice9Ex* deviceEx = nullptr;
            if (SUCCEEDED(Direct3DCreate9Ex(D3D_SDK_VERSION, &d3dEx))) {
                if (SUCCEEDED(d3dEx->CreateDeviceEx(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd,
                        D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE | D3DCREATE_MULTITHREADED, &pp, nullptr, &deviceEx))) {
                    d3d = d3dEx;
                    device = deviceEx;
                } else {
                    d3dEx->Release();
                }
            }
        }
        if (!device) {
            destroyWindow();
            return false;
        }
        backBufferWidth = initW;
        backBufferHeight = initH;

        ImGuiContext* prevContext = ImGui::GetCurrentContext();
        const ImGuiStyle inheritedStyle = prevContext ? ImGui::GetStyle() : ImGuiStyle{ };
        context = ImGui::CreateContext();
        ImGui::SetCurrentContext(context);
        if (prevContext)
            ImGui::GetStyle() = inheritedStyle; // same look as the game's UI
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange; // never touch the OS cursor from the overlay frame

        // same default font as the game's GUI (tahoma 15px)
        ImFontConfig fontCfg;
        fontCfg.SizePixels = 15.0f;
        ImFont* normal15 = nullptr;
        if (PWSTR pathToFonts; SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Fonts, 0, nullptr, &pathToFonts))) {
            const std::filesystem::path path{ pathToFonts };
            CoTaskMemFree(pathToFonts);
            normal15 = io.Fonts->AddFontFromFileTTF((path / "tahoma.ttf").string().c_str(), 15.0f, &fontCfg, Helpers::getFontGlyphRanges());
        }
        if (!normal15)
            io.Fonts->AddFontDefault(&fontCfg);
        ImGui_ImplWin32_Init(hwnd);
        ImGui_ImplDX9_Init(device);

        ImGui::SetCurrentContext(prevContext); // give the caller its context back (was left on the overlay one)
        ready = true;
        return true;
    }

    [[nodiscard]] bool isReady() const noexcept { return ready; }

    // Switch to the overlay ImGui context and start a frame. gameIo is the game context's IO (input source).
    bool beginFrame(const ImGuiIO& gameIo) noexcept
    {
        if (!ready)
            return false;

        g_streamProofOverlayFrame = true; // Present/Reset of this device hit our shared-vtable hooks
        gameContext = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(context);

        syncWindow();

        RECT rc{ };
        GetClientRect(hwnd, &rc);
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0 || w != backBufferWidth || h != backBufferHeight) {
            // never D3D-Reset the overlay device (it hung the game across map/display transitions):
            // abort the frame and let the caller tear the overlay down so it's rebuilt at the new size
            ImGui::SetCurrentContext(gameContext);
            gameContext = nullptr;
            g_streamProofOverlayFrame = false;
            return false;
        }

        ImGui_ImplDX9_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        // the overlay window is click-through and never receives input: mirror the game's input state
        ImGuiIO& io = ImGui::GetIO();
        io.MousePos = gameIo.MousePos;
        std::memcpy(io.MouseDown, gameIo.MouseDown, sizeof(io.MouseDown));
        std::memcpy(io.KeysDown, gameIo.KeysDown, sizeof(io.KeysDown));
        io.MouseWheel = gameIo.MouseWheel;
        io.MouseWheelH = gameIo.MouseWheelH;
        io.KeyCtrl = gameIo.KeyCtrl;
        io.KeyShift = gameIo.KeyShift;
        io.KeyAlt = gameIo.KeyAlt;
        io.KeySuper = gameIo.KeySuper;
        io.DeltaTime = gameIo.DeltaTime;
        return true;
    }

    void endFrame() noexcept
    {
        if (!ready)
            return;

        ImGui::Render();
        ImDrawData* drawData = ImGui::GetDrawData();
        device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF000000, 1.0f, 0);
        if (device->BeginScene() == D3D_OK) {
            ImGui_ImplDX9_RenderDrawData(drawData);
            device->EndScene();
        }
        device->Present(nullptr, nullptr, nullptr, nullptr);

        if (gameContext)
            ImGui::SetCurrentContext(gameContext);
        gameContext = nullptr;
        g_streamProofOverlayFrame = false;
    }

    void shutdown() noexcept
    {
        if (context) {
            ImGuiContext* prev = ImGui::GetCurrentContext();
            ImGui::SetCurrentContext(context);
            ImGui_ImplDX9_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext(context);
            context = nullptr;
            ImGui::SetCurrentContext(prev == context ? nullptr : prev); // keep the game's ImGui context alive
        }
        if (device) {
            device->Release();
            device = nullptr;
        }
        if (d3d) {
            d3d->Release();
            d3d = nullptr;
        }
        destroyWindow();
        ready = false;
    }

private:
    void fillParams(D3DPRESENT_PARAMETERS& pp, int w, int h) const noexcept
    {
        pp.Windowed = TRUE;
        pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
        pp.BackBufferFormat = D3DFMT_X8R8G8B8;
        pp.BackBufferWidth = w;
        pp.BackBufferHeight = h;
        pp.hDeviceWindow = hwnd;
        pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    }

    void syncWindow() noexcept
    {
        const HWND game = FindWindowW(L"Valve001", nullptr);
        if (!game || !IsWindowVisible(game) || IsIconic(game)) {
            ShowWindow(hwnd, SW_HIDE);
            return;
        }
        RECT rc{ };
        GetClientRect(game, &rc);
        POINT tl{ rc.left, rc.top };
        POINT br{ rc.right, rc.bottom };
        ClientToScreen(game, &tl);
        ClientToScreen(game, &br);
        const int w = br.x - tl.x;
        const int h = br.y - tl.y;
        if (w <= 0 || h <= 0) {
            ShowWindow(hwnd, SW_HIDE);
            return;
        }
        RECT cur{ };
        GetWindowRect(hwnd, &cur);
        if (cur.left != tl.x || cur.top != tl.y || cur.right != br.x || cur.bottom != br.y)
            SetWindowPos(hwnd, HWND_TOPMOST, tl.x, tl.y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        else if (!IsWindowVisible(hwnd))
            ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    }

    void destroyWindow() noexcept
    {
        if (hwnd) {
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
        UnregisterClassW(L"OsirisStreamOverlay", GetModuleHandleW(nullptr));
    }

    HWND hwnd{ nullptr };
    IDirect3D9* d3d{ nullptr };
    IDirect3DDevice9* device{ nullptr };
    ImGuiContext* context{ nullptr };
    ImGuiContext* gameContext{ nullptr };
    int backBufferWidth{ 0 };
    int backBufferHeight{ 0 };
    bool ready{ false };
};

// defined in GlobalContext.cpp; tears down the overlay if it exists
void cleanupStreamProofOverlay() noexcept;
