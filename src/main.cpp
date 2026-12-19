#include "config/config.h"
#include "features/aimbot.h"
#include "features/esp.h"
#include "game/sdk.h"
#include "mem/backend.h"
#include "mem/process.h"
#include "menu/menu.h"
#include "overlay/overlay.h"

#include <windows.h>
#include <imgui.h>

#include <filesystem>
#include <memory>
#include <string>

namespace {

struct KeyEdge {
    bool previous = false;

    bool Pressed(int vk) {
        bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
        bool pressed = down && !previous;
        previous = down;
        return pressed;
    }
};

std::filesystem::path ExecutableDir() {
    wchar_t buffer[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    return std::filesystem::path(buffer).parent_path();
}

bool IsForeground(HWND gameWindow) {
    HWND foreground = GetForegroundWindow();
    if (!foreground)
        return false;
    if (foreground == gameWindow)
        return true;
    return GetAncestor(foreground, GA_ROOT) == GetAncestor(gameWindow, GA_ROOT);
}

void FailBox(const wchar_t* message) {
    MessageBoxW(nullptr, message, L"wt_cheat", MB_OK | MB_ICONERROR);
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    std::filesystem::path dir = ExecutableDir();
    const std::string offsetsPath  = (dir / "offsets.ini").string();
    const std::string settingsPath = (dir / "settings.ini").string();

    // ---- locate the game --------------------------------------------------
    ProcessInfo process{};
    bool found = false;
    for (int attempt = 0; attempt < 60 && !found; ++attempt) {
        found = FindProcess(L"aces.exe", process);
        if (!found)
            Sleep(500);
    }
    if (!found) {
        FailBox(L"aces.exe (War Thunder) is not running. Start the game first.");
        return 1;
    }

    // ---- memory backend ---------------------------------------------------
    std::unique_ptr<IMemoryBackend> backend = CreateBackend(process.pid);
    if (!backend || !backend->Valid()) {
        FailBox(L"Could not open the game process.");
        return 1;
    }
    const std::string backendName = backend->Name();
    const bool kernelBackend = backendName != "ReadProcessMemory";

    // ---- offsets / game model --------------------------------------------
    OffsetConfig offsets{};
    std::string offsetsError;
    bool offsetsOk = LoadOffsets(offsetsPath, offsets, offsetsError);

    std::unique_ptr<Game> game;
    if (offsetsOk) {
        game = std::make_unique<Game>(*backend, offsets, process.base, process.size);
        std::string initError;
        if (!game->Initialize(initError)) {
            offsetsOk = false;
            offsetsError = initError;
            game.reset();
        }
    }

    // ---- settings ---------------------------------------------------------
    Settings settings{};
    LoadSettings(settingsPath, settings);

    // ---- window / overlay -------------------------------------------------
    HWND gameWindow = reinterpret_cast<HWND>(FindMainWindow(process.pid));
    RECT client{};
    int width = 1280, height = 720;
    if (gameWindow && GetClientRect(gameWindow, &client)) {
        width = client.right - client.left;
        height = client.bottom - client.top;
    }

    Overlay overlay;
    if (!overlay.Init(width, height)) {
        FailBox(L"Failed to create the overlay.");
        return 1;
    }
    if (gameWindow)
        overlay.FollowClientRect(gameWindow);

    bool menuVisible = true;
    overlay.SetInteractive(true);

    Aimbot aimbot;
    KeyEdge menuKey;
    KeyEdge panicKey;

    bool running = true;
    while (running) {
        if (!overlay.PumpMessages())
            break;

        // Keep following the game window; exit if the game is gone.
        if (!gameWindow || !IsWindow(gameWindow)) {
            gameWindow = reinterpret_cast<HWND>(FindMainWindow(process.pid));
            if (!gameWindow) {
                ProcessInfo current{};
                if (!FindProcess(L"aces.exe", current))
                    break;
            }
        }
        if (gameWindow)
            overlay.FollowClientRect(gameWindow);

        if (menuKey.Pressed(settings.menuKey)) {
            menuVisible = !menuVisible;
            overlay.SetInteractive(menuVisible);
        }
        if (panicKey.Pressed(settings.panicKey))
            break;

        const bool foreground = gameWindow && IsForeground(gameWindow);

        if (game) {
            game->Update();
        }

        overlay.BeginFrame();

        // Clip ESP/aim drawing to the real client area.
        const float screenW = static_cast<float>(overlay.Width());
        const float screenH = static_cast<float>(overlay.Height());

        if (game && foreground) {
            esp::Render(*game, settings, screenW, screenH);

            if (!menuVisible) {
                aimbot.Update(*game, settings, screenW, screenH);
            } else {
                aimbot.Reset();
            }
            aimbot.RenderFov(settings, screenW, screenH);
        }

        if (menuVisible) {
            MenuContext ctx{};
            ctx.offsetsOk = offsetsOk;
            ctx.driverActive = kernelBackend;
            ctx.backendName = backendName.c_str();
            ctx.snapshot = game && game->Current().valid ? &game->Current() : nullptr;

            bool saveRequested = false;
            bool exitRequested = false;
            RenderMenu(settings, ctx, saveRequested, exitRequested);

            if (saveRequested)
                SaveSettings(settingsPath, settings);
            if (exitRequested)
                running = false;

            if (!offsetsOk && !offsetsError.empty()) {
                ImGui::SetNextWindowPos(ImVec2(40, 700), ImGuiCond_FirstUseEver);
                ImGui::Begin("offsets.ini error");
                ImGui::TextWrapped("%s", offsetsError.c_str());
                ImGui::End();
            }
        }

        overlay.EndFrame();
        Sleep(0);
    }

    SaveSettings(settingsPath, settings);
    overlay.Shutdown();
    return 0;
}
