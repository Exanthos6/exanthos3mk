#pragma once

#include "config/config.h"
#include "game/sdk.h"

namespace esp {

// Draws boxes, names, health and snaplines for every valid entity.
void Render(const Game& game, const Settings& settings,
            float screenWidth, float screenHeight);

// Projects an entity into a screen-space box. Returns false if off-screen.
bool BuildBox(const Game& game, const Entity& entity, float headOffset,
              float screenWidth, float screenHeight,
              float& left, float& top, float& right, float& bottom);

} // namespace esp
