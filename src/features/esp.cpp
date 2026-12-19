#include "features/esp.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

ImU32 Color(const float rgba[4]) {
    return ImGui::ColorConvertFloat4ToU32(ImVec4(rgba[0], rgba[1], rgba[2], rgba[3]));
}

float DistanceTo(const Vec3& a, const Vec3& b) {
    return (a - b).Length();
}

// Projects the 8 corners of a world-space AABB and returns the 2D bounds.
bool ProjectBounds(const Game& game, const Entity& entity,
                   float screenW, float screenH,
                   float& left, float& top, float& right, float& bottom) {
    const Vec3& mn = entity.bboxMin;
    const Vec3& mx = entity.bboxMax;

    Vec3 corners[8] = {
        {mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z},
        {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z},
        {mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z},
        {mn.x, mx.y, mx.z}, {mx.x, mx.y, mx.z},
    };

    bool any = false;
    left = top = 1e9f;
    right = bottom = -1e9f;

    for (const Vec3& corner : corners) {
        float sx, sy;
        if (!game.WorldToScreen(corner, sx, sy, screenW, screenH))
            continue;
        any = true;
        left = std::min(left, sx);
        right = std::max(right, sx);
        top = std::min(top, sy);
        bottom = std::max(bottom, sy);
    }
    return any;
}

} // namespace

namespace esp {

bool BuildBox(const Game& game, const Entity& entity, float headOffset,
              float screenW, float screenH,
              float& left, float& top, float& right, float& bottom) {
    if (entity.hasBounds &&
        ProjectBounds(game, entity, screenW, screenH, left, top, right, bottom)) {
        if (right - left < 2.0f || bottom - top < 2.0f)
            return false;
        return true;
    }

    float feetX, feetY, headX, headY;
    Vec3 feet = entity.position;
    Vec3 head = entity.Head(headOffset);

    if (!game.WorldToScreen(feet, feetX, feetY, screenW, screenH))
        return false;
    if (!game.WorldToScreen(head, headX, headY, screenW, screenH))
        return false;

    float height = std::fabs(feetY - headY);
    if (height < 4.0f)
        return false;

    float width = height * 0.42f;
    float centerX = (feetX + headX) * 0.5f;

    left   = centerX - width * 0.5f;
    right  = centerX + width * 0.5f;
    top    = std::min(feetY, headY);
    bottom = std::max(feetY, headY);
    return true;
}

void Render(const Game& game, const Settings& settings,
            float screenW, float screenH) {
    if (!settings.espEnabled)
        return;

    const Snapshot& snap = game.Current();
    if (!snap.valid)
        return;

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImU32 boxColor  = Color(settings.espBoxColor);
    const ImU32 nameColor = Color(settings.espNameColor);
    const ImU32 healthColor = IM_COL32(80, 220, 90, 255);
    const ImU32 shadowColor = IM_COL32(0, 0, 0, 180);

    for (const Entity& entity : snap.entities) {
        if (entity.base == snap.localPlayer)
            continue;
        if (entity.dead)
            continue;
        if (settings.espTeamCheck && entity.team == snap.localTeam)
            continue;

        float distance = DistanceTo(entity.position, snap.localPosition);
        if (distance > settings.espMaxDistance)
            continue;

        float left, top, right, bottom;
        if (!BuildBox(game, entity, settings.aimHeadOffset,
                      screenW, screenH, left, top, right, bottom))
            continue;

        // Cull fully off-screen boxes.
        if (right < 0 || left > screenW || bottom < 0 || top > screenH)
            continue;

        if (settings.espBoxes) {
            draw->AddRect(ImVec2(left - 1, top - 1), ImVec2(right + 1, bottom + 1),
                          shadowColor, 0.0f, 0, 1.5f);
            draw->AddRect(ImVec2(left, top), ImVec2(right, bottom),
                          boxColor, 0.0f, 0, 1.2f);
        }

        if (settings.espHealth && entity.maxHealth > 0.0f) {
            float ratio = std::clamp(entity.health / entity.maxHealth, 0.0f, 1.0f);
            float barHeight = bottom - top;
            float barTop = bottom - barHeight * ratio;
            draw->AddRectFilled(ImVec2(left - 5, top - 1), ImVec2(left - 2, bottom + 1),
                                IM_COL32(0, 0, 0, 160));
            draw->AddRectFilled(ImVec2(left - 5, barTop), ImVec2(left - 2, bottom),
                                healthColor);
        }

        char label[160];
        if (settings.espNames && !entity.name.empty()) {
            std::snprintf(label, sizeof(label), "%s", entity.name.c_str());
            ImVec2 textSize = ImGui::CalcTextSize(label);
            draw->AddText(ImVec2((left + right) * 0.5f - textSize.x * 0.5f, top - textSize.y - 2),
                          shadowColor, label);
            draw->AddText(ImVec2((left + right) * 0.5f - textSize.x * 0.5f, top - textSize.y - 3),
                          nameColor, label);
        }

        if (settings.espDistance) {
            std::snprintf(label, sizeof(label), "%.0fm", distance);
            ImVec2 textSize = ImGui::CalcTextSize(label);
            draw->AddText(ImVec2((left + right) * 0.5f - textSize.x * 0.5f, bottom + 2),
                          shadowColor, label);
            draw->AddText(ImVec2((left + right) * 0.5f - textSize.x * 0.5f, bottom + 1),
                          nameColor, label);
        }

        if (settings.espSnaplines) {
            draw->AddLine(ImVec2(screenW * 0.5f, screenH),
                          ImVec2((left + right) * 0.5f, bottom),
                          boxColor, 1.0f);
        }
    }
}

} // namespace esp
