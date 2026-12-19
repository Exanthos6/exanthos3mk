#pragma once

#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>

#include <cstdint>
#include <string>

class Overlay {
public:
    Overlay() = default;
    ~Overlay() { Shutdown(); }

    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    // Creates the transparent, click-through topmost window and D3D11 device.
    bool Init(int width, int height);

    void Shutdown();

    // Follows the game client area (position + size).
    void FollowClientRect(HWND gameWindow);

    // Toggles whether the overlay receives mouse input (needed for the menu).
    void SetInteractive(bool interactive);

    void BeginFrame();
    void EndFrame();

    // Pumps messages; returns false once the window is gone.
    bool PumpMessages();

    HWND Hwnd() const { return hwnd_; }
    int  Width() const { return width_; }
    int  Height() const { return height_; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

    bool CreateDevice();
    void DestroyDevice();
    bool Resize(int width, int height);

    HWND                     hwnd_ = nullptr;
    ID3D11Device*            device_ = nullptr;
    ID3D11DeviceContext*     context_ = nullptr;
    IDXGISwapChain*          swapChain_ = nullptr;
    ID3D11RenderTargetView*  renderTarget_ = nullptr;

    int  width_ = 0;
    int  height_ = 0;
    bool interactive_ = false;
    bool imguiReady_ = false;
};
