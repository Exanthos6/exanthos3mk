#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Runtime-tunable settings (menu).
struct Settings {
    // ESP
    bool  espEnabled      = true;
    bool  espBoxes        = true;
    bool  espNames        = true;
    bool  espDistance     = true;
    bool  espHealth       = true;
    bool  espSnaplines    = false;
    bool  espTeamCheck    = true;
    float espMaxDistance  = 1500.0f;
    float espBoxColor[4]  = {0.15f, 1.0f, 0.35f, 1.0f};
    float espNameColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};

    // Aimbot
    bool  aimEnabled      = false;
    bool  aimTeamCheck    = true;
    bool  aimPrediction   = true;
    bool  aimDrawFov      = true;
    int   aimKey          = 0x02;   // VK_RBUTTON
    float aimFov          = 180.0f; // pixels from screen center
    float aimSmooth       = 6.0f;   // 1 = instant, higher = slower
    float aimSensitivity  = 1.0f;   // mouse-delta calibration
    float aimPredScale    = 1.0f;
    float aimMaxDistance  = 1200.0f;
    float aimHeadOffset   = 1.6f;   // meters above origin

    // Misc
    int   menuKey         = 0x2D;   // VK_INSERT
    int   panicKey        = 0x23;   // VK_END
    bool  showDebug       = false;
};

// Offsets / pointer chains loaded from offsets.ini.
// Every field is a textual expression understood by ResolveExpression().
struct OffsetConfig {
    std::string localPlayer;
    std::string entityList;
    std::string entityCount;
    std::string viewMatrix;

    // Fields relative to an entity base.
    uint64_t entPos        = 0;
    uint64_t entVelocity   = 0;
    uint64_t entTeam       = 0;
    uint64_t entHealth     = 0;
    uint64_t entMaxHealth  = 0;
    uint64_t entName       = 0;
    uint64_t entNamePtr    = 0;   // 1 = entName holds a char*
    uint64_t entBboxMin    = 0;   // optional, 0 = disabled
    uint64_t entBboxMax    = 0;
    uint64_t entDead       = 0;   // optional byte/flag, 0 = disabled

    uint64_t entityStride  = 0;
    uint64_t entityReadSize = 0x4000;

    bool IsUsable() const {
        return !localPlayer.empty() && !entityList.empty() &&
               !entityCount.empty() && !viewMatrix.empty() &&
               entityStride != 0 && entPos != 0 && entTeam != 0;
    }
};

// Loads offsets.ini + settings.ini (settings optional).
bool LoadOffsets(const std::string& path, OffsetConfig& out, std::string& error);
bool LoadSettings(const std::string& path, Settings& out);
bool SaveSettings(const std::string& path, const Settings& settings);
