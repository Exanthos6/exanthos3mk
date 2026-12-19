#include "menu/menu.h"

#include <imgui.h>

#include <cstdio>

namespace {

struct KeyChoice {
    const char* label;
    int vk;
};

constexpr KeyChoice kAimKeys[] = {
    {"Right mouse", 0x02},
    {"Middle mouse", 0x04},
    {"Mouse 4 (X1)", 0x05},
    {"Mouse 5 (X2)", 0x06},
    {"Left Alt", 0x12},
    {"Left Shift", 0x10},
    {"Caps Lock", 0x14},
};

const char* KeyLabel(int vk) {
    for (const auto& choice : kAimKeys) {
        if (choice.vk == vk)
            return choice.label;
    }
    return "Unknown";
}

} // namespace

void RenderMenu(Settings& s, const MenuContext& ctx,
                bool& saveRequested, bool& exitRequested) {
    ImGui::SetNextWindowSize(ImVec2(460, 620), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(40, 40), ImGuiCond_FirstUseEver);

    if (!ImGui::Begin("War Thunder External  [INSERT]")) {
        ImGui::End();
        return;
    }

    // ---- status -----------------------------------------------------------
    if (!ctx.offsetsOk)
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
                           "offsets.ini invalid - edit and restart");
    else
        ImGui::TextColored(ImVec4(0.45f, 1.0f, 0.5f, 1.0f), "offsets loaded");

    ImGui::SameLine();
    if (ctx.driverActive)
        ImGui::TextColored(ImVec4(0.45f, 1.0f, 0.5f, 1.0f), "| driver: %s", ctx.backendName);
    else
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.35f, 1.0f), "| backend: %s", ctx.backendName);

    if (ctx.snapshot)
        ImGui::Text("entities: %zu   local team: %d",
                    ctx.snapshot->entities.size(), ctx.snapshot->localTeam);

    ImGui::Separator();

    // ---- tabs -------------------------------------------------------------
    if (ImGui::BeginTabBar("##tabs")) {
        if (ImGui::BeginTabItem("ESP")) {
            ImGui::Checkbox("Enable ESP", &s.espEnabled);
            ImGui::Checkbox("Boxes", &s.espBoxes);
            ImGui::Checkbox("Names", &s.espNames);
            ImGui::Checkbox("Distance", &s.espDistance);
            ImGui::Checkbox("Health bar", &s.espHealth);
            ImGui::Checkbox("Snaplines", &s.espSnaplines);
            ImGui::Checkbox("Team check", &s.espTeamCheck);
            ImGui::SliderFloat("Max distance (m)", &s.espMaxDistance, 50.0f, 5000.0f, "%.0f");
            ImGui::ColorEdit4("Box color", s.espBoxColor, ImGuiColorEditFlags_NoInputs);
            ImGui::ColorEdit4("Name color", s.espNameColor, ImGuiColorEditFlags_NoInputs);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Aimbot")) {
            ImGui::Checkbox("Enable aimbot", &s.aimEnabled);
            ImGui::Checkbox("Team check", &s.aimTeamCheck);
            ImGui::Checkbox("Velocity prediction", &s.aimPrediction);
            ImGui::Checkbox("Draw FOV circle", &s.aimDrawFov);

            if (ImGui::BeginCombo("Aim key", KeyLabel(s.aimKey))) {
                for (const auto& choice : kAimKeys) {
                    bool selected = (choice.vk == s.aimKey);
                    if (ImGui::Selectable(choice.label, selected))
                        s.aimKey = choice.vk;
                    if (selected)
                        ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }

            ImGui::SliderFloat("FOV (px)", &s.aimFov, 20.0f, 800.0f, "%.0f");
            ImGui::SliderFloat("Smoothing", &s.aimSmooth, 1.0f, 30.0f, "%.1f");
            ImGui::SliderFloat("Sensitivity", &s.aimSensitivity, 0.1f, 3.0f, "%.2f");
            ImGui::SliderFloat("Prediction scale", &s.aimPredScale, 0.0f, 3.0f, "%.2f");
            ImGui::SliderFloat("Max distance (m)", &s.aimMaxDistance, 50.0f, 5000.0f, "%.0f");
            ImGui::SliderFloat("Head offset (m)", &s.aimHeadOffset, 0.0f, 4.0f, "%.2f");
            ImGui::TextDisabled("Smoothing 1 = snap, higher = more human-like");
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Misc")) {
            ImGui::Checkbox("Debug info", &s.showDebug);
            ImGui::Separator();
            if (ImGui::Button("Save settings"))
                saveRequested = true;
            ImGui::SameLine();
            if (ImGui::Button("Exit"))
                exitRequested = true;
            ImGui::TextDisabled("Menu: INSERT   Panic exit: END");
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    if (s.showDebug && ctx.snapshot) {
        ImGui::Separator();
        ImGui::Text("local player: 0x%llX",
                    static_cast<unsigned long long>(ctx.snapshot->localPlayer));
        ImGui::Text("position: %.1f %.1f %.1f",
                    ctx.snapshot->localPosition.x,
                    ctx.snapshot->localPosition.y,
                    ctx.snapshot->localPosition.z);
    }

    ImGui::End();
}
