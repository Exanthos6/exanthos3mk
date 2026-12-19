#pragma once

#include "config/config.h"
#include "game/sdk.h"

#include <cstdint>

class Aimbot {
public:
    // Called once per frame while the aim key is held.
    void Update(const Game& game, const Settings& settings,
                float screenWidth, float screenHeight);

    // Draws the FOV circle (screen space).
    void RenderFov(const Settings& settings, float screenWidth, float screenHeight) const;

    bool HasTarget() const { return target_ != 0; }
    uint64_t Target() const { return target_; }

    void Reset() { target_ = 0; accumX_ = accumY_ = 0.0f; }

private:
    bool IsKeyDown(int vk) const;
    void MoveMouse(float dx, float dy, float sensitivity);

    uint64_t target_ = 0;
    float    accumX_ = 0.0f;
    float    accumY_ = 0.0f;
};
