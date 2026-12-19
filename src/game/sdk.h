#pragma once

#include "config/config.h"
#include "mem/backend.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct Vec3 {
    float x = 0, y = 0, z = 0;

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    float Dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    float Length() const { return std::sqrt(Dot(*this)); }
};

struct Mat4 {
    float m[16]{};
};

struct Entity {
    uint64_t base = 0;
    Vec3     position{};
    Vec3     velocity{};
    Vec3     bboxMin{};
    Vec3     bboxMax{};
    int      team = 0;
    float    health = 0;
    float    maxHealth = 0;
    bool     dead = false;
    bool     hasBounds = false;
    std::string name;

    Vec3 Head(float headOffset) const { return {position.x, position.y, position.z + headOffset}; }
};

struct Snapshot {
    bool        valid = false;
    uint64_t    localPlayer = 0;
    int         localTeam = 0;
    Vec3        localPosition{};
    Mat4        viewMatrix{};
    std::vector<Entity> entities;
};

class Game {
public:
    Game(IMemoryBackend& mem, const OffsetConfig& offsets,
         uint64_t moduleBase, uint64_t moduleSize);

    // Resolves chains and caches addresses. Returns false if the config
    // cannot be resolved in the current game build.
    bool Initialize(std::string& error);

    // Pulls a fresh snapshot. Called once per rendered frame.
    bool Update();

    const Snapshot& Current() const { return snapshot_; }
    const OffsetConfig& Offsets() const { return offsets_; }

    uint64_t LocalPlayerAddr() const { return localPlayerAddr_; }
    uint64_t EntityListAddr() const { return entityListAddr_; }
    uint64_t EntityCountAddr() const { return entityCountAddr_; }
    uint64_t ViewMatrixAddr() const { return viewMatrixAddr_; }

    bool WorldToScreen(const Vec3& world, float& outX, float& outY,
                       float screenW, float screenH) const;

private:
    void ParseEntity(uint64_t base, const uint8_t* buffer, size_t size, Entity& out);
    std::string ReadName(uint64_t entityBase, const uint8_t* buffer, size_t size);

    IMemoryBackend& mem_;
    OffsetConfig    offsets_;
    uint64_t        moduleBase_ = 0;
    uint64_t        moduleSize_ = 0;
    Snapshot        snapshot_{};

    uint64_t localPlayerAddr_ = 0;
    uint64_t entityListAddr_  = 0;
    uint64_t entityCountAddr_ = 0;
    uint64_t viewMatrixAddr_  = 0;
};
