#include "overlay/overlay.h"

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <cstdio>
#include <cstdlib>
#include <cwchar>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
    HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

namespace {

bool g_overlayReady = false;

std::wstring RandomClassName() {
    static uint32_t state =
        static_cast<uint32_t>(GetTickCount64()) ^ (GetCurrentProcessId() << 16);
    wchar_t name[32];
    for (int i = 0; i < 8; ++i) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        std::swprintf(name + i, 2, L"%X", state & 0xF);
    }
    name[8] = L'\0';
    return std::wstring(L"Wnd") + name;
}

} // namespace

LRESULT CALLBACK Overlay::WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (g_overlayReady && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam))
        return TRUE;

    switch (msg) {
    case WM_SIZE:
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

bool Overlay::Init(int width, int height) {
    width_ = width > 0 ? width : 1280;
    height_ = height > 0 ? height : 720;

    ImGui_ImplWin32_EnableDpiAwareness();

    HINSTANCE instance = GetModuleHandleW(nullptr);
    std::wstring className = RandomClassName();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = className.c_str();
    if (!RegisterClassExW(&wc))
        return false;

    DWORD exStyle = WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT |
                    WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    DWORD windowStyle = WS_POPUP;

    hwnd_ = CreateWindowExW(exStyle, className.c_str(), L"", windowStyle,
                            0, 0, width_, height_, nullptr, nullptr, instance, nullptr);
    if (!hwnd_)
        return false;

    // Pure black pixels become fully transparent; everything else is drawn.
    SetLayeredWindowAttributes(hwnd_, RGB(0, 0, 0), 0, LWA_COLORKEY);
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd_);

    if (!CreateDevice())
        return false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.FrameRounding = 4.0f;
    style.Alpha = 1.0f;

    FILE* font = nullptr;
    if (_wfopen_s(&font, L"C:\\Windows\\Fonts\\segoeui.ttf", L"rb") == 0 && font) {
        fclose(font);
        io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 17.0f);
    }

    ImGui_ImplWin32_Init(hwnd_);
    ImGui_ImplDX11_Init(device_, context_);
    imguiReady_ = true;
    g_overlayReady = true;
    return true;
}

bool Overlay::CreateDevice() {
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Width = static_cast<UINT>(width_);
    desc.BufferDesc.Height = static_cast<UINT>(height_);
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferDesc.RefreshRate.Numerator = 0;
    desc.BufferDesc.RefreshRate.Denominator = 1;
    desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = hwnd_;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL obtained{};

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levels, 2, D3D11_SDK_VERSION, &desc, &swapChain_,
        &device_, &obtained, &context_);
    if (FAILED(hr))
        return false;

    ID3D11Texture2D* backBuffer = nullptr;
    if (FAILED(swapChain_->GetBuffer(0, IID_PPV_ARGS(&backBuffer))))
        return false;
    hr = device_->CreateRenderTargetView(backBuffer, nullptr, &renderTarget_);
    backBuffer->Release();
    return SUCCEEDED(hr);
}

void Overlay::DestroyDevice() {
    if (imguiReady_) {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        imguiReady_ = false;
        g_overlayReady = false;
    }
    if (renderTarget_) { renderTarget_->Release(); renderTarget_ = nullptr; }
    if (swapChain_)    { swapChain_->Release();    swapChain_ = nullptr; }
    if (context_)      { context_->Release();      context_ = nullptr; }
    if (device_)       { device_->Release();       device_ = nullptr; }
}

void Overlay::Shutdown() {
    DestroyDevice();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

bool Overlay::Resize(int width, int height) {
    if (width <= 0 || height <= 0 || !swapChain_)
        return false;

    width_ = width;
    height_ = height;

    if (renderTarget_) {
        renderTarget_->Release();
        renderTarget_ = nullptr;
    }
    context_->OMSetRenderTargets(0, nullptr, nullptr);

    if (FAILED(swapChain_->ResizeBuffers(0, static_cast<UINT>(width_),
                                         static_cast<UINT>(height_), DXGI_FORMAT_UNKNOWN, 0)))
        return false;

    ID3D11Texture2D* backBuffer = nullptr;
    if (FAILED(swapChain_->GetBuffer(0, IID_PPV_ARGS(&backBuffer))))
        return false;
    HRESULT hr = device_->CreateRenderTargetView(backBuffer, nullptr, &renderTarget_);
    backBuffer->Release();
    return SUCCEEDED(hr);
}

void Overlay::FollowClientRect(HWND gameWindow) {
    if (!hwnd_ || !gameWindow || !IsWindow(gameWindow))
        return;

    if (IsIconic(gameWindow)) {
        if (IsWindowVisible(hwnd_))
            ShowWindow(hwnd_, SW_HIDE);
        return;
    }
    if (!IsWindowVisible(hwnd_))
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);

    RECT client{};
    if (!GetClientRect(gameWindow, &client))
        return;

    POINT topLeft{client.left, client.top};
    ClientToScreen(gameWindow, &topLeft);

    int width = client.right - client.left;
    int height = client.bottom - client.top;
    if (width <= 0 || height <= 0)
        return;

    int currentWidth = 0;
    int currentHeight = 0;
    RECT current{};
    if (GetWindowRect(hwnd_, &current)) {
        currentWidth = current.right - current.left;
        currentHeight = current.bottom - current.top;
    }

    if (current.left != topLeft.x || current.top != topLeft.y)
        SetWindowPos(hwnd_, HWND_TOPMOST, topLeft.x, topLeft.y, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE);

    if (width != currentWidth || height != currentHeight)
        SetWindowPos(hwnd_, HWND_TOPMOST, topLeft.x, topLeft.y, width, height,
                     SWP_NOACTIVATE | SWP_NOSENDCHANGING);

    if (width != width_ || height != height_)
        Resize(width, height);
}

void Overlay::SetInteractive(bool interactive) {
    if (!hwnd_ || interactive == interactive_)
        return;

    LONG_PTR exStyle = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
    if (interactive)
        exStyle &= ~static_cast<LONG_PTR>(WS_EX_TRANSPARENT);
    else
        exStyle |= WS_EX_TRANSPARENT;
    SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, exStyle);
    interactive_ = interactive;
}

void Overlay::BeginFrame() {
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
}

void Overlay::EndFrame() {
    ImGui::Render();

    const float clearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    context_->OMSetRenderTargets(1, &renderTarget_, nullptr);
    context_->ClearRenderTargetView(renderTarget_, clearColor);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    swapChain_->Present(0, 0);
}

bool Overlay::PumpMessages() {
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT)
            return false;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return hwnd_ != nullptr && IsWindow(hwnd_);
}
