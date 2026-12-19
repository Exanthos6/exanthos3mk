#include "features/aimbot.h"

#include <imgui.h>
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <random>

namespace {

constexpr float kProjectileSpeed = 900.0f; // m/s, rough default for WT shells
constexpr float kMaxStepPixels   = 90.0f;  // hard cap per frame, keeps motion sane

std::mt19937& Rng() {
    static std::mt19937 engine{std::random_device{}()};
    return engine;
}

float Jitter(float amplitude) {
    std::uniform_real_distribution<float> dist(-amplitude, amplitude);
    return dist(Rng());
}

} // namespace

bool Aimbot::IsKeyDown(int vk) const {
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

void Aimbot::MoveMouse(float dx, float dy, float sensitivity) {
    accumX_ += dx * sensitivity;
    accumY_ += dy * sensitivity;

    int moveX = static_cast<int>(std::trunc(accumX_));
    int moveY = static_cast<int>(std::trunc(accumY_));
    if (moveX == 0 && moveY == 0)
        return;

    accumX_ -= static_cast<float>(moveX);
    accumY_ -= static_cast<float>(moveY);

    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dx = moveX;
    input.mi.dy = moveY;
    input.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &input, sizeof(input));
}

void Aimbot::Update(const Game& game, const Settings& settings,
                    float screenW, float screenH) {
    if (!settings.aimEnabled || !IsKeyDown(settings.aimKey)) {
        target_ = 0;
        accumX_ = accumY_ = 0.0f;
        return;
    }

    const Snapshot& snap = game.Current();
    if (!snap.valid) {
        target_ = 0;
        return;
    }

    const float centerX = screenW * 0.5f;
    const float centerY = screenH * 0.5f;
    const float fov = std::max(settings.aimFov, 1.0f);

    uint64_t bestTarget = 0;
    float bestScore = 1e9f;

    // Keep the current target sticky while it stays inside a slightly
    // larger cone; prevents flicker between two overlapping entities.
    const Entity* previous = nullptr;
    if (target_) {
        for (const Entity& entity : snap.entities) {
            if (entity.base == target_) {
                previous = &entity;
                break;
            }
        }
    }

    for (const Entity& entity : snap.entities) {
        if (entity.base == snap.localPlayer || entity.dead)
            continue;
        if (settings.aimTeamCheck && entity.team == snap.localTeam)
            continue;

        float distance = (entity.position - snap.localPosition).Length();
        if (distance > settings.aimMaxDistance)
            continue;

        Vec3 aimPoint = entity.Head(settings.aimHeadOffset);
        if (settings.aimPrediction) {
            float travel = distance / kProjectileSpeed * settings.aimPredScale;
            aimPoint = aimPoint + entity.velocity * travel;
        }

        float sx, sy;
        if (!game.WorldToScreen(aimPoint, sx, sy, screenW, screenH))
            continue;
        if (sx < 0 || sy < 0 || sx > screenW || sy > screenH)
            continue;

        float dx = sx - centerX;
        float dy = sy - centerY;
        float score = std::sqrt(dx * dx + dy * dy);

        bool isPrevious = previous && entity.base == previous->base;
        float limit = isPrevious ? fov * 1.25f : fov;
        if (score > limit)
            continue;

        if (isPrevious)
            score *= 0.75f; // bias toward the current target

        if (score < bestScore) {
            bestScore = score;
            bestTarget = entity.base;
        }
    }

    if (!bestTarget) {
        target_ = 0;
        return;
    }
    target_ = bestTarget;

    // Recompute the chosen target's screen point for the actual movement.
    for (const Entity& entity : snap.entities) {
        if (entity.base != target_)
            continue;

        float distance = (entity.position - snap.localPosition).Length();
        Vec3 aimPoint = entity.Head(settings.aimHeadOffset);
        if (settings.aimPrediction) {
            float travel = distance / kProjectileSpeed * settings.aimPredScale;
            aimPoint = aimPoint + entity.velocity * travel;
        }

        float sx, sy;
        if (!game.WorldToScreen(aimPoint, sx, sy, screenW, screenH))
            break;

        float dx = sx - centerX;
        float dy = sy - centerY;

        float smooth = std::max(settings.aimSmooth, 1.0f);
        dx = dx / smooth + Jitter(0.6f);
        dy = dy / smooth + Jitter(0.6f);

        float magnitude = std::sqrt(dx * dx + dy * dy);
        if (magnitude > kMaxStepPixels) {
            dx = dx / magnitude * kMaxStepPixels;
            dy = dy / magnitude * kMaxStepPixels;
        }

        // Deadzone: don't twitch on sub-pixel noise.
        if (std::fabs(dx) < 0.35f && std::fabs(dy) < 0.35f)
            break;

        MoveMouse(dx, dy, settings.aimSensitivity);
        break;
    }
}

void Aimbot::RenderFov(const Settings& settings, float screenW, float screenH) const {
    if (!settings.aimEnabled || !settings.aimDrawFov)
        return;

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    draw->AddCircle(ImVec2(screenW * 0.5f, screenH * 0.5f), settings.aimFov,
                    IM_COL32(255, 255, 255, 90), 96, 1.0f);

    if (HasTarget()) {
        draw->AddCircleFilled(ImVec2(screenW * 0.5f, screenH * 0.5f), 3.0f,
                              IM_COL32(255, 60, 60, 200));
    }
}
