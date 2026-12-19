#pragma once

#include "config/config.h"
#include "game/sdk.h"

struct MenuContext {
    bool        offsetsOk = false;
    bool        driverActive = false;
    const char* backendName = "";
    const Snapshot* snapshot = nullptr;
};

// Draws the settings window. Sets flags when the user presses Save / Exit.
void RenderMenu(Settings& settings, const MenuContext& ctx,
                bool& saveRequested, bool& exitRequested);
