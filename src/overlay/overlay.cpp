
#include "overlay.h"
#include "timing.h"
#include "../core/log.h"
#include "../menu/resources/font.h"
#include "../features/cache.h"
#include "../menu/menu.h"
#include <dwmapi.h>
#include <windowsx.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <chrono>
#include <thread>
#include <mmsystem.h>
#pragma comment(lib, "dcomp.lib")
#ifndef DXGI_PRESENT_ALLOW_TEARING
#define DXGI_PRESENT_ALLOW_TEARING 0x00000200U
#endif
#ifndef DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING
#define DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING 512
#endif
#ifndef DXGI_PRESENT_DO_NOT_WAIT
#define DXGI_PRESENT_DO_NOT_WAIT 0x00000001U
#endif
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#include "../menu/imgui/imgui.h"
#include "../menu/imgui/imgui_impl_win32.h"
#include "../menu/imgui/imgui_impl_dx11.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
Overlay* Overlay::s_instance = nullptr;
bool Overlay::s_renderEnabled = true;
float Overlay::s_frameInterval = 0.0f;
extern bool g_menuOpen;

bool g_vsync = false;
bool g_streamProof = false;
int g_fpsCap = 144;
int g_menuKeyVk = VK_DELETE;
Overlay::Overlay(const OverlayConfig& cfg) : m_cfg(cfg)
{
    s_instance = this;
    m_fpsTimer = std::chrono::steady_clock::now();
    m_lastFrameStart = m_fpsTimer;
}
void Overlay::SetFrameInterval(float seconds)
{
    s_frameInterval = (seconds > 0.0f) ? seconds : 0.0f;
}
Overlay::~Overlay()
{
    Shutdown();
}
bool Overlay::Initialize()
{
    bool ok = false;
    if (m_cfg.preferLayered)
    {
        ok = CreateOverlayWindow(true) && InitD3D(true);
        if (!ok)
        {
            CleanupD3D();
            DestroyOverlayWindow();
            ok = CreateOverlayWindow(false) && InitD3D(false);
        }
    }
    else
    {
        ok = CreateOverlayWindow(false) && InitD3D(false);
        if (!ok)
        {
            CleanupD3D();
            DestroyOverlayWindow();
            ok = CreateOverlayWindow(true) && InitD3D(true);
        }
    }
    rlog("overlay: init ok=%d layered=%d dcomp=%d", ok ? 1 : 0, m_layered ? 1 : 0, m_useDcomp ? 1 : 0);
    if (!ok)
    {
        return false;
    }
    if (!InitImGui())
    {
        rlog("overlay: InitImGui failed");
        return false;
    }
    if (!InstallKeyboardHook())
    {
        rlog("overlay: keyboard hook unavailable - poll only");
    }
    m_running = true;
    return true;
}
void Overlay::Run()
{
    timeBeginPeriod(1);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    MSG msg = {};
    while (m_running)
    {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT)
            {
                m_running = false;
            }
        }
        if (!m_running)
        {
            break;
        }
        EnsureVisible();
        {
            static auto last_snap = std::chrono::steady_clock::now();
            const auto now_snap = std::chrono::steady_clock::now();
            if (now_snap - last_snap > std::chrono::milliseconds(250))
            {
                last_snap = now_snap;
                if (!m_cfg.targetWindow.empty())
                    SnapToWindow(m_cfg.targetWindow);
                else if (const std::uint32_t pid = cache::target_pid())
                    SnapToPid(pid);
            }
        }
        SetVSync(g_vsync);
        SetStreamProof(g_streamProof);
        {

            static bool lowered = false;
            static auto last_probe = std::chrono::steady_clock::now();
            bool cropping = lowered;
            const auto probe_now = std::chrono::steady_clock::now();
            if (probe_now - last_probe > std::chrono::milliseconds(500))
            {
                last_probe = probe_now;
                cropping = cache::capture_ui_foreground();
            }
            if (cropping != lowered)
            {
                lowered = cropping;
                SetWindowPos(m_hwnd, cropping ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            }
        }
        {

            static bool insertDown = false;
            const bool insertNow = (GetAsyncKeyState(g_menuKeyVk) & 0x8000) != 0;
            if (insertNow && !insertDown && cache::game_focused())
                ToggleMenu();
            insertDown = insertNow;
        }
        {
            const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
            const bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            if (ctrl && alt && (GetAsyncKeyState(VK_END) & 0x8000) != 0)
            {
                rlog("overlay: emergency exit (ctrl+alt+end)");
                m_running = false;
            }
        }
        {
            bool vis = m_menuOpen || g_menuOpen;
            static bool lastVis = false;
            static bool firstVis = true;
            if (firstVis || vis != lastVis)
            {
                firstVis = false;
                lastVis = vis;
                SetClickThrough(!vis);
            }
        }
        if (!s_renderEnabled && !g_menuOpen)
        {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
                if (msg.message == WM_QUIT)
                {
                    m_running = false;
                }
            }
            if (!m_running)
            {
                break;
            }
            if (m_renderCb)
            {
                try { m_renderCb(nullptr, m_width, m_height, m_fps, false); }
                catch (...) {}
                if (s_renderEnabled)
                    continue;
            }
            if (m_swapChain && m_rtv && m_ctx)
            {
                BeginFrame();
                PresentFrame();
                UpdateFPS();
            }
            precise_wait_us(16000);
            continue;
        }
        s_renderEnabled = true;
        BeginFrame();
        ImGui_ImplDX11_NewFrame();
        {
            ImGuiIO& io = ImGui::GetIO();
            if (m_menuOpen || g_menuOpen)
                io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
            else
                io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        }
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        float imguiFPS = ImGui::GetIO().Framerate;
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        if (m_renderCb)
        {
            m_renderCb(dl, m_width, m_height, imguiFPS, m_menuOpen);
        }
        ImGui::Render();
        EndFrame();
        {
            auto frameStart = std::chrono::steady_clock::now();

            if (g_fpsCap >= 30)
            {
                const auto target = std::chrono::microseconds(1000000 / g_fpsCap);
                const auto elapsed = frameStart - m_lastFrameStart;
                if (elapsed < target)
                {
                    const auto remain = target - elapsed;
                    precise_wait_us(std::chrono::duration_cast<std::chrono::microseconds>(remain).count());
                }
            }

            m_lastFrameStart = std::chrono::steady_clock::now();
            if (s_frameInterval > 0.0f)
            {
                auto elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - frameStart).count();
                float remaining = s_frameInterval - elapsed;
                if (remaining > 0.00005f)
                {
                    precise_wait_us(static_cast<long long>(remaining * 1000000.0f));
                }
            }
        }
    }
    timeEndPeriod(1);
}
void Overlay::Shutdown()
{
    RemoveKeyboardHook();
    CleanupImGui();
    CleanupD3D();
    DestroyOverlayWindow();
    m_running = false;
}
bool Overlay::InstallKeyboardHook()
{
    s_instance = this;
    m_kbHook = SetWindowsHookExW(WH_KEYBOARD_LL, LLKeyboardProc, GetModuleHandleW(nullptr), 0);
    return m_kbHook != nullptr;
}
void Overlay::RemoveKeyboardHook()
{
    if (m_kbHook)
    {
        UnhookWindowsHookEx(m_kbHook);
        m_kbHook = nullptr;
        s_instance = nullptr;
    }
}
void Overlay::ToggleMenu()
{
    if (!s_instance)
    {
        return;
    }

    SetMenuOpen(!(s_instance->m_menuOpen || g_menuOpen));
}
void Overlay::SetMenuOpen(bool open)
{
    if (s_instance)
    {
        s_instance->m_menuOpen = open;
        s_instance->SetClickThrough(!open);
        g_menuOpen = open;
    }
}
LRESULT CALLBACK Overlay::LLKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam)
{

    (void)wParam;
    (void)lParam;
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}
RECT Overlay::GetPrimaryMonitorRect()
{
    struct Ctx
    {
        RECT rect{};
    };
    Ctx ctx{};
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hMon, HDC hDc, LPRECT lpRect, LPARAM lp) -> BOOL {
        (void)hDc;
        (void)lpRect;
        MONITORINFO mi{ sizeof(MONITORINFO) };
        if (GetMonitorInfoW(hMon, &mi) && (mi.dwFlags & MONITORINFOF_PRIMARY))
        {
            reinterpret_cast<Ctx*>(lp)->rect = mi.rcMonitor;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    if (ctx.rect.right == 0)
    {
        ctx.rect.right = GetSystemMetrics(SM_CXSCREEN);
        ctx.rect.bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    return ctx.rect;
}
bool Overlay::CreateOverlayWindow(bool layered)
{
    m_layered = layered;
    RECT primary = GetPrimaryMonitorRect();
    m_posX = primary.left;
    m_posY = primary.top;
    m_width = primary.right - primary.left;
    m_height = primary.bottom - primary.top;
    m_wc = {};
    m_wc.cbSize = sizeof(WNDCLASSEXW);
    m_wc.style = CS_HREDRAW | CS_VREDRAW;
    m_wc.lpfnWndProc = WndProc;
    m_wc.hInstance = GetModuleHandleW(nullptr);
    m_wc.hCursor = nullptr;
    m_wc.lpszClassName = L"DX11_OV_CLS";
    if (!RegisterClassExW(&m_wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        printf("overlay: RegisterClassExW failed (%lu)\n", GetLastError());
        return false;
    }
    DWORD exStyle = WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
                    (layered ? WS_EX_LAYERED : WS_EX_NOREDIRECTIONBITMAP);
    m_hwnd = CreateWindowExW(exStyle, m_wc.lpszClassName, m_cfg.windowTitle.c_str(), WS_POPUP, m_posX, m_posY, m_width, m_height, nullptr, nullptr, m_wc.hInstance, this);
    if (!m_hwnd)
    {
        printf("overlay: CreateWindowExW failed (%lu)\n", GetLastError());
        return false;
    }
    if (layered)
    {
        SetLayeredWindowAttributes(m_hwnd, 0, 255, LWA_ALPHA);
        MARGINS margins{ -1, -1, -1, -1 };
        DwmExtendFrameIntoClientArea(m_hwnd, &margins);
    }
    ShowWindow(m_hwnd, SW_SHOW);
    UpdateWindow(m_hwnd);
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01;
    rid.usUsage = 0x02;
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = m_hwnd;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));
    return true;
}
static std::atomic<long> s_rawDx{ 0 };
static std::atomic<long> s_rawDy{ 0 };
void Overlay::ConsumeMouseDelta(long& dx, long& dy)
{
    dx = s_rawDx.exchange(0, std::memory_order_relaxed);
    dy = s_rawDy.exchange(0, std::memory_order_relaxed);
}
void Overlay::DestroyOverlayWindow()
{
    if (m_hwnd)
    {
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    UnregisterClassW(m_wc.lpszClassName, m_wc.hInstance);
}

static void ForceFocusWindow(HWND hwnd){
    if (!hwnd)
    {
        return;
    }
    HWND fg = GetForegroundWindow();
    if (fg != hwnd)
    {
        DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
        DWORD curThread = GetCurrentThreadId();
        if (fgThread && fgThread != curThread)
        {
            AttachThreadInput(curThread, fgThread, TRUE);
            BringWindowToTop(hwnd);
            SetForegroundWindow(hwnd);
            SetActiveWindow(hwnd);
            SetFocus(hwnd);
            AttachThreadInput(curThread, fgThread, FALSE);
        }
        else
        {
            BringWindowToTop(hwnd);
            SetForegroundWindow(hwnd);
            SetActiveWindow(hwnd);
            SetFocus(hwnd);
        }
    }
}
void Overlay::SetClickThrough(bool enabled)
{
    if (!m_hwnd)
    {
        return;
    }
    if (enabled == m_clickThrough)
    {
        LONG_PTR ex = GetWindowLongPtrW(m_hwnd, GWL_EXSTYLE);
        bool actual = (ex & WS_EX_TRANSPARENT) != 0;
        if (actual == enabled)
        {
            return;
        }
    }
    m_clickThrough = enabled;
    LONG_PTR ex = GetWindowLongPtrW(m_hwnd, GWL_EXSTYLE);
    if (enabled)
    {
        ex |= WS_EX_TRANSPARENT;
        ex |= WS_EX_NOACTIVATE;
        SetWindowLongPtrW(m_hwnd, GWL_EXSTYLE, ex);
        SetWindowPos(m_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        if (m_prevFg && m_prevFg != m_hwnd && IsWindow(m_prevFg))
        {
            ForceFocusWindow(m_prevFg);
        }
        m_prevFg = nullptr;
    }
    else
    {
        HWND fg = GetForegroundWindow();
        if (fg && fg != m_hwnd)
        {
            m_prevFg = fg;
        }
        ex &= ~WS_EX_TRANSPARENT;
        ex &= ~WS_EX_NOACTIVATE;
        SetWindowLongPtrW(m_hwnd, GWL_EXSTYLE, ex);
        SetWindowPos(m_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        ForceFocusWindow(m_hwnd);
    }
}
LRESULT CALLBACK Overlay::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_NCCREATE)
    {
        CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        return TRUE;
    }
    Overlay* ov = reinterpret_cast<Overlay*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));
    if (!ov)
    {
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
    bool menuActive = ov->m_menuOpen || g_menuOpen;
    bool feedImgui = menuActive;
    if (feedImgui)
    {
        if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        {
            return true;
        }
    }
    switch (msg)
    {
    case WM_NCHITTEST:
        return menuActive ? HTCLIENT : HTTRANSPARENT;
    case WM_SETCURSOR:
        if (!menuActive)
            return TRUE;
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEACTIVATE:
        if (menuActive)
        {
            return MA_ACTIVATE;
        }
        return MA_NOACTIVATE;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
        if (menuActive && GetForegroundWindow() != hWnd)
        {
            ForceFocusWindow(hWnd);
        }
        break;
    case WM_INPUT:
    {
        UINT sz = 0;
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, nullptr, &sz, sizeof(RAWINPUTHEADER)) == 0 && sz >= sizeof(RAWINPUTHEADER))
        {
            BYTE buf[sizeof(RAWINPUT)];
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, buf, &sz, sizeof(RAWINPUTHEADER)) == sz)
            {
                const RAWINPUT* ri = reinterpret_cast<const RAWINPUT*>(buf);
                if (ri->header.dwType == RIM_TYPEMOUSE)
                {
                    s_rawDx.fetch_add(ri->data.mouse.lLastX, std::memory_order_relaxed);
                    s_rawDy.fetch_add(ri->data.mouse.lLastY, std::memory_order_relaxed);
                }
            }
        }
        break;
    }
    case WM_SIZE:
        if (ov && ov->m_device && wParam != SIZE_MINIMIZED)
        {
            ov->ResizeBuffers(LOWORD(lParam), HIWORD(lParam));
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}
bool Overlay::InitD3D(bool layered)
{
    m_useDcomp = false;

    if (layered)
    {
        DXGI_SWAP_CHAIN_DESC sd = {};
        sd.BufferCount = 2;
        sd.BufferDesc.Width = (UINT)m_width;
        sd.BufferDesc.Height = (UINT)m_height;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferDesc.RefreshRate = { 0, 1 };
        sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = m_hwnd;
        sd.SampleDesc = { 1, 0 };
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
        UINT flags = 0;
#if defined(_DEBUG)
        flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
        D3D_FEATURE_LEVEL fl;
        HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                                                   levels, 2, D3D11_SDK_VERSION, &sd, &m_swapChain,
                                                   &m_device, &fl, &m_ctx);
        if (FAILED(hr))
        {
            printf("overlay: D3D11CreateDeviceAndSwapChain failed (0x%08lX)\n", (unsigned long)hr);
            return false;
        }
        if (IDXGIDevice1* dxgi1 = nullptr)
        {
            if (SUCCEEDED(m_device->QueryInterface(__uuidof(IDXGIDevice1), reinterpret_cast<void**>(&dxgi1))) && dxgi1)
            {
                dxgi1->SetMaximumFrameLatency(1);
                dxgi1->Release();
            }
        }
        ID3D11Texture2D* bb = nullptr;
        m_swapChain->GetBuffer(0, IID_PPV_ARGS(&bb));
        if (!bb)
            return false;
        m_device->CreateRenderTargetView(bb, nullptr, &m_rtv);
        bb->Release();
        return true;
    }

    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    UINT flags = 0;
#if defined(_DEBUG)
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
    D3D_FEATURE_LEVEL fl;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 2,
                                   D3D11_SDK_VERSION, &m_device, &fl, &m_ctx);
    if (FAILED(hr))
    {
        printf("overlay: D3D11CreateDevice failed (0x%08lX)\n", (unsigned long)hr);
        return false;
    }

    IDXGIDevice1* dxgi_device = nullptr;
    if (FAILED(m_device->QueryInterface(__uuidof(IDXGIDevice1), reinterpret_cast<void**>(&dxgi_device))) ||
        !dxgi_device)
    {
        return false;
    }
    dxgi_device->SetMaximumFrameLatency(1);

    IDXGIAdapter* adapter = nullptr;
    hr = dxgi_device->GetAdapter(&adapter);
    if (FAILED(hr) || !adapter)
    {
        dxgi_device->Release();
        return false;
    }

    IDXGIFactory2* factory = nullptr;
    hr = adapter->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&factory));
    adapter->Release();
    if (FAILED(hr) || !factory)
    {
        dxgi_device->Release();
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 sd = {};
    sd.Width = static_cast<UINT>(m_width);
    sd.Height = static_cast<UINT>(m_height);
    sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.Stereo = FALSE;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.Scaling = DXGI_SCALING_STRETCH;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    sd.Flags = 0;

    IDXGISwapChain1* sc1 = nullptr;
    hr = factory->CreateSwapChainForComposition(m_device, &sd, nullptr, &sc1);
    factory->Release();
    if (FAILED(hr) || !sc1)
    {
        dxgi_device->Release();
        printf("overlay: CreateSwapChainForComposition failed (0x%08lX)\n", (unsigned long)hr);
        return false;
    }
    m_swapChain = sc1;

    ID3D11Texture2D* bb = nullptr;
    m_swapChain->GetBuffer(0, IID_PPV_ARGS(&bb));
    if (!bb)
    {
        dxgi_device->Release();
        return false;
    }
    m_device->CreateRenderTargetView(bb, nullptr, &m_rtv);
    bb->Release();
    if (!m_rtv)
    {
        dxgi_device->Release();
        return false;
    }

    hr = DCompositionCreateDevice(dxgi_device, __uuidof(IDCompositionDevice),
                                  reinterpret_cast<void**>(&m_dcomp));
    dxgi_device->Release();
    if (FAILED(hr) || !m_dcomp)
    {
        printf("overlay: DCompositionCreateDevice failed (0x%08lX)\n", (unsigned long)hr);
        return false;
    }

    if (FAILED(m_dcomp->CreateTargetForHwnd(m_hwnd, TRUE, &m_dcompTarget)) || !m_dcompTarget)
        return false;
    if (FAILED(m_dcomp->CreateVisual(&m_dcompVisual)) || !m_dcompVisual)
        return false;
    if (FAILED(m_dcompVisual->SetContent(m_swapChain)))
        return false;
    if (FAILED(m_dcompTarget->SetRoot(m_dcompVisual)))
        return false;
    if (FAILED(m_dcomp->Commit()))
        return false;

    m_useDcomp = true;
    return true;
}
void Overlay::CleanupD3D()
{
    if (m_dcompVisual)
    {
        m_dcompVisual->Release();
        m_dcompVisual = nullptr;
    }
    if (m_dcompTarget)
    {
        m_dcompTarget->Release();
        m_dcompTarget = nullptr;
    }
    if (m_dcomp)
    {
        m_dcomp->Release();
        m_dcomp = nullptr;
    }
    m_useDcomp = false;
    if (m_rtv)
    {
        m_rtv->Release();
        m_rtv = nullptr;
    }
    if (m_swapChain)
    {
        m_swapChain->Release();
        m_swapChain = nullptr;
    }
    if (m_ctx)
    {
        m_ctx->Release();
        m_ctx = nullptr;
    }
    if (m_device)
    {
        m_device->Release();
        m_device = nullptr;
    }
}
bool Overlay::ResizeBuffers(int w, int h)
{
    if (m_rtv)
    {
        m_rtv->Release();
        m_rtv = nullptr;
    }
    HRESULT hr = m_swapChain->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr))
    {
        return false;
    }
    ID3D11Texture2D* bb = nullptr;
    hr = m_swapChain->GetBuffer(0, IID_PPV_ARGS(&bb));
    if (FAILED(hr) || !bb)
    {
        return false;
    }
    hr = m_device->CreateRenderTargetView(bb, nullptr, &m_rtv);
    bb->Release();
    if (FAILED(hr))
    {
        return false;
    }
    m_width = w;
    m_height = h;
    return true;
}
bool Overlay::InitImGui()
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui::StyleColorsDark();
    if (!ImGui_ImplWin32_Init(m_hwnd))
    {
        return false;
    }
    if (!ImGui_ImplDX11_Init(m_device, m_ctx))
    {
        return false;
    }
    D3D11_SAMPLER_DESC sampDesc = {};
    sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampDesc.MinLOD = 0;
    sampDesc.MaxLOD = D3D11_FLOAT32_MAX;
    ID3D11SamplerState* linearSampler = nullptr;
    if (SUCCEEDED(m_device->CreateSamplerState(&sampDesc, &linearSampler)))
    {
        m_ctx->PSSetSamplers(0, 1, &linearSampler);
        linearSampler->Release();
    }
    LoadVisualFonts();
    return true;
}
void Overlay::CleanupImGui()
{
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    if (ImGui::GetCurrentContext())
    {
        ImGui::DestroyContext();
    }
}
void Overlay::BeginFrame()
{
    const float clear[4] = { 0.f, 0.f, 0.f, 0.f };
    m_ctx->OMSetRenderTargets(1, &m_rtv, nullptr);
    m_ctx->ClearRenderTargetView(m_rtv, clear);
}
void Overlay::EndFrame()
{
    m_ctx->OMSetRenderTargets(1, &m_rtv, nullptr);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    PresentFrame();
    UpdateFPS();
}
void Overlay::PresentFrame()
{
    if (!m_swapChain)
        return;
    HRESULT pr = m_swapChain->Present(m_vsync ? 1 : 0, 0);
    if (FAILED(pr))
    {
        static bool logged = false;
        if (!logged)
        {
            logged = true;
            rlog("overlay: Present failed 0x%08lX", static_cast<unsigned long>(pr));
        }
    }
    if (m_useDcomp && m_dcomp && SUCCEEDED(pr))
    {
        m_dcomp->Commit();
    }
    if (pr == DXGI_ERROR_WAS_STILL_DRAWING || pr == DXGI_STATUS_OCCLUDED)
        return;
    if (SUCCEEDED(pr))
    {
        m_presentFails = 0;
        return;
    }
    if (++m_presentFails == 120)
    {
        RecoverDevice();
    }
}
void Overlay::EnsureVisible()
{
    if (!m_hwnd)
        return;

    auto now = std::chrono::steady_clock::now();
    if (m_lastVisibleCheck.time_since_epoch().count() != 0 &&
        now - m_lastVisibleCheck < std::chrono::milliseconds(1000))
        return;
    m_lastVisibleCheck = now;
    if (cache::capture_ui_foreground())
        return;
    if (!IsWindowVisible(m_hwnd))
        ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
    if (m_layered)
    {
        DWORD lwaFlags = 0;
        BYTE lwaAlpha = 0;
        if (GetLayeredWindowAttributes(m_hwnd, nullptr, &lwaAlpha, &lwaFlags) &&
            (lwaFlags & LWA_ALPHA) && lwaAlpha != 255)
        {
            SetLayeredWindowAttributes(m_hwnd, 0, 255, LWA_ALPHA);
        }
    }
    LONG_PTR ex = GetWindowLongPtrW(m_hwnd, GWL_EXSTYLE);
    if (!(ex & WS_EX_TOPMOST))
        SetWindowLongPtrW(m_hwnd, GWL_EXSTYLE, ex | WS_EX_TOPMOST);
    SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}
void Overlay::RecoverDevice()
{
    m_presentFails = 0;
    ImGui_ImplDX11_Shutdown();
    CleanupD3D();
    if (!InitD3D(m_layered))
    {
        return;
    }
    if (!ImGui_ImplDX11_Init(m_device, m_ctx))
    {
        return;
    }
}
void Overlay::UpdateFPS()
{
    ++m_frameCount;
    auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - m_fpsTimer).count();
    if (dt >= 0.5f)
    {
        m_fps = m_frameCount / dt;
        m_frameCount = 0;
        m_fpsTimer = now;
    }
}
static void SnapOverlayToHwnd(HWND overlayHwnd, HWND target, HWND& outTargetHwnd,
                              int& posX, int& posY, int& width, int& height,
                              const std::function<bool(int, int)>& resizeFn)
{
    if (!target)
        return;

    outTargetHwnd = target;
    RECT r{};
    POINT origin{ 0, 0 };
    if (!GetClientRect(target, &r) || !ClientToScreen(target, &origin))
        return;

    const int w = r.right - r.left;
    const int h = r.bottom - r.top;
    if (w <= 0 || h <= 0)
        return;

    if (origin.x != posX || origin.y != posY || w != width || h != height)
    {
        posX = origin.x;
        posY = origin.y;
        SetWindowPos(overlayHwnd, HWND_TOPMOST, origin.x, origin.y, w, h, SWP_NOACTIVATE);
        if (w != width || h != height)
            resizeFn(w, h);
    }
}

void Overlay::SnapToWindow(const std::wstring& title)
{
    HWND target = FindWindowW(nullptr, title.c_str());
    if (!target)
    {
        m_targetHwnd = nullptr;
        return;
    }
    SnapOverlayToHwnd(m_hwnd, target, m_targetHwnd, m_posX, m_posY, m_width, m_height,
                      [this](int w, int h) { return ResizeBuffers(w, h); });
}

void Overlay::SnapToPid(DWORD pid)
{
    if (!pid)
        return;

    if (m_targetHwnd && IsWindow(m_targetHwnd) && IsWindowVisible(m_targetHwnd) && !IsIconic(m_targetHwnd))
    {
        DWORD cachedPid = 0;
        GetWindowThreadProcessId(m_targetHwnd, &cachedPid);
        if (cachedPid == pid)
        {
            SnapOverlayToHwnd(m_hwnd, m_targetHwnd, m_targetHwnd, m_posX, m_posY, m_width, m_height,
                              [this](int w, int h) { return ResizeBuffers(w, h); });
            return;
        }
    }

    struct Search
    {
        DWORD pid;
        HWND best;
        LONG bestArea;
    } s{ pid, nullptr, 0 };

    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        auto* ctx = reinterpret_cast<Search*>(lp);
        if (!IsWindowVisible(hwnd) || IsIconic(hwnd))
            return TRUE;

        DWORD winPid = 0;
        GetWindowThreadProcessId(hwnd, &winPid);
        if (winPid != ctx->pid)
            return TRUE;

        RECT r{};
        if (!GetClientRect(hwnd, &r))
            return TRUE;

        const LONG w = r.right - r.left;
        const LONG h = r.bottom - r.top;
        if (w < 64 || h < 64)
            return TRUE;

        const LONG area = w * h;
        if (area > ctx->bestArea)
        {
            ctx->best = hwnd;
            ctx->bestArea = area;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&s));

    SnapOverlayToHwnd(m_hwnd, s.best, m_targetHwnd, m_posX, m_posY, m_width, m_height,
                      [this](int w, int h) { return ResizeBuffers(w, h); });
}
void Overlay::SetVSync(bool enabled)
{
    m_vsync = enabled;
}
void Overlay::SetStreamProof(bool enabled)
{
    if (!m_hwnd || enabled == m_streamProof)
    {
        return;
    }
    m_streamProof = enabled;
    DWORD affinity = enabled ? WDA_EXCLUDEFROMCAPTURE : 0;
    SetWindowDisplayAffinity(m_hwnd, affinity);
}
#define STB_IMAGE_IMPLEMENTATION
#include "../menu/resources/stb_image.h"
ID3D11ShaderResourceView* Menu::LoadIconTexture(const unsigned char* png, int len)
{
    int tw = 0;
    int th = 0;
    unsigned char* px = stbi_load_from_memory(png, len, &tw, &th, nullptr, 4);
    if (!px || tw <= 0 || th <= 0)
    {
        if (px) stbi_image_free(px);
        return nullptr;
    }
    ID3D11ShaderResourceView* srv = nullptr;
    ID3D11Device* dev = Overlay::GetDeviceStatic();
    if (dev)
    {
        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = (UINT)tw;
        desc.Height = (UINT)th;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init = {};
        init.pSysMem = px;
        init.SysMemPitch = (UINT)(tw * 4);
        ID3D11Texture2D* tex = nullptr;
        if (SUCCEEDED(dev->CreateTexture2D(&desc, &init, &tex)))
        {
            dev->CreateShaderResourceView(tex, nullptr, &srv);
            tex->Release();
        }
    }
    stbi_image_free(px);
    return srv;
}

