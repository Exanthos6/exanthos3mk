#include "game/sdk.h"
#include "mem/pattern.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace {

template <typename T>
bool ReadAt(const uint8_t* buffer, size_t size, uint64_t offset, T& out) {
    if (offset + sizeof(T) > size)
        return false;
    std::memcpy(&out, buffer + offset, sizeof(T));
    return true;
}

std::string SanitizeName(const char* data, size_t maxLen) {
    std::string name;
    for (size_t i = 0; i < maxLen && data[i]; ++i) {
        unsigned char c = static_cast<unsigned char>(data[i]);
        if (c < 0x20 || c > 0x7E)
            break;
        name.push_back(static_cast<char>(c));
    }
    return name;
}

} // namespace

Game::Game(IMemoryBackend& mem, const OffsetConfig& offsets,
           uint64_t moduleBase, uint64_t moduleSize)
    : mem_(mem), offsets_(offsets), moduleBase_(moduleBase), moduleSize_(moduleSize) {}

bool Game::Initialize(std::string& error) {
    std::vector<std::pair<std::string, uint64_t>> symbols;
    AddressContext ctx{&mem_, moduleBase_, moduleSize_, &symbols};

    auto resolve = [&](const std::string& expr, const char* label,
                       uint64_t& target) -> bool {
        if (expr.empty()) {
            error = std::string("missing offset: ") + label;
            return false;
        }
        std::string localError;
        auto value = ResolveExpression(expr, ctx, &localError);
        if (!value) {
            error = std::string(label) + ": " + localError;
            return false;
        }
        target = *value;
        symbols.emplace_back(label, *value);
        return true;
    };

    if (!resolve(offsets_.localPlayer, "local_player", localPlayerAddr_) ||
        !resolve(offsets_.entityList,  "entity_list",  entityListAddr_)  ||
        !resolve(offsets_.entityCount, "entity_count", entityCountAddr_) ||
        !resolve(offsets_.viewMatrix,  "view_matrix",  viewMatrixAddr_))
        return false;

    if (!localPlayerAddr_ || !entityListAddr_ || !entityCountAddr_ || !viewMatrixAddr_) {
        error = "resolved address is null (stale offsets?)";
        return false;
    }
    return true;
}

void Game::ParseEntity(uint64_t base, const uint8_t* buffer, size_t size, Entity& out) {
    out.base = base;

    if (offsets_.entPos &&
        !ReadAt(buffer, size, offsets_.entPos, out.position))
        return;

    if (offsets_.entVelocity)
        ReadAt(buffer, size, offsets_.entVelocity, out.velocity);

    if (offsets_.entTeam)
        ReadAt(buffer, size, offsets_.entTeam, out.team);

    if (offsets_.entHealth)
        ReadAt(buffer, size, offsets_.entHealth, out.health);

    if (offsets_.entMaxHealth)
        ReadAt(buffer, size, offsets_.entMaxHealth, out.maxHealth);

    if (out.maxHealth <= 0.0f)
        out.maxHealth = 100.0f;

    if (offsets_.entDead) {
        uint8_t flag = 0;
        if (ReadAt(buffer, size, offsets_.entDead, flag))
            out.dead = flag != 0;
    }

    if (offsets_.entBboxMin && offsets_.entBboxMax) {
        Vec3 mn{}, mx{};
        if (ReadAt(buffer, size, offsets_.entBboxMin, mn) &&
            ReadAt(buffer, size, offsets_.entBboxMax, mx)) {
            out.bboxMin = mn;
            out.bboxMax = mx;
            out.hasBounds = (mx.x > mn.x) && (mx.y > mn.y) && (mx.z > mn.z);
        }
    }

    if (offsets_.entName)
        out.name = ReadName(base, buffer, size);
}

std::string Game::ReadName(uint64_t entityBase, const uint8_t* buffer, size_t size) {
    if (!offsets_.entName)
        return {};

    if (offsets_.entNamePtr) {
        uint64_t pointer = 0;
        if (!ReadAt(buffer, size, offsets_.entName, pointer) || !pointer)
            return {};
        char raw[48]{};
        if (!mem_.Read(pointer, raw, sizeof(raw) - 1))
            return {};
        return SanitizeName(raw, sizeof(raw) - 1);
    }

    if (offsets_.entName + 32 > size)
        return {};
    return SanitizeName(reinterpret_cast<const char*>(buffer + offsets_.entName), 32);
}

bool Game::Update() {
    Snapshot next{};

    // Local player.
    uint64_t localPlayer = 0;
    if (!mem_.ReadPtr(localPlayerAddr_, localPlayer) || !localPlayer) {
        snapshot_ = next;
        return false;
    }
    next.localPlayer = localPlayer;

    int localTeam = 0;
    if (offsets_.entTeam)
        mem_.Read(localPlayer + offsets_.entTeam, &localTeam, sizeof(localTeam));
    next.localTeam = localTeam;

    if (offsets_.entPos)
        mem_.Read(localPlayer + offsets_.entPos, &next.localPosition, sizeof(Vec3));

    // View matrix.
    if (!mem_.Read(viewMatrixAddr_, next.viewMatrix.m, sizeof(float) * 16)) {
        snapshot_ = next;
        return false;
    }

    // Entity count.
    int32_t count = 0;
    if (!mem_.Read(entityCountAddr_, &count, sizeof(count)) || count <= 0) {
        snapshot_ = next;
        return false;
    }
    count = std::clamp(count, 0, 4096);

    // Entity list: one bulk read per entity.
    const size_t readSize = static_cast<size_t>(offsets_.entityReadSize);
    std::vector<uint8_t> block(readSize);

    next.entities.reserve(static_cast<size_t>(count));
    for (int32_t i = 0; i < count; ++i) {
        uint64_t base = entityListAddr_ +
                        static_cast<uint64_t>(i) * offsets_.entityStride;
        if (!mem_.Read(base, block.data(), readSize))
            continue;

        Entity entity{};
        ParseEntity(base, block.data(), readSize, entity);

        if (entity.position.x == 0.0f && entity.position.y == 0.0f &&
            entity.position.z == 0.0f)
            continue;

        next.entities.push_back(std::move(entity));
    }

    next.valid = true;
    snapshot_ = std::move(next);
    return true;
}

bool Game::WorldToScreen(const Vec3& world, float& outX, float& outY,
                         float screenW, float screenH) const {
    const float* m = snapshot_.viewMatrix.m;

    float clipX = m[0] * world.x + m[4] * world.y + m[8]  * world.z + m[12];
    float clipY = m[1] * world.x + m[5] * world.y + m[9]  * world.z + m[13];
    float clipW = m[3] * world.x + m[7] * world.y + m[11] * world.z + m[15];

    if (clipW < 0.001f)
        return false;

    float ndcX = clipX / clipW;
    float ndcY = clipY / clipW;

    outX = (screenW * 0.5f) * (1.0f + ndcX);
    outY = (screenH * 0.5f) * (1.0f - ndcY);
    return true;
}
