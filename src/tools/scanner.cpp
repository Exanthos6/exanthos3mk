// wt_scan - validates offsets.ini against the running game and dumps a small
// snapshot. Useful after every game patch to check chains before injecting
// (no injection needed here either).
#include "config/config.h"
#include "game/sdk.h"
#include "mem/backend.h"
#include "mem/process.h"

#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    const std::string offsetsPath = argc > 1 ? argv[1] : "offsets.ini";

    ProcessInfo process{};
    if (!FindProcess(L"aces.exe", process)) {
        std::printf("aces.exe is not running\n");
        return 1;
    }
    std::printf("process : aces.exe pid=%u base=0x%llX size=0x%llX\n",
                process.pid,
                static_cast<unsigned long long>(process.base),
                static_cast<unsigned long long>(process.size));

    auto backend = CreateBackend(process.pid);
    if (!backend || !backend->Valid()) {
        std::printf("failed to open process\n");
        return 1;
    }
    std::printf("backend : %s\n", backend->Name());

    OffsetConfig offsets{};
    std::string error;
    if (!LoadOffsets(offsetsPath, offsets, error)) {
        std::printf("offsets.ini error: %s\n", error.c_str());
        return 1;
    }

    Game game(*backend, offsets, process.base, process.size);
    if (!game.Initialize(error)) {
        std::printf("resolve error: %s\n", error.c_str());
        return 1;
    }

    std::printf("local_player : 0x%llX\n", static_cast<unsigned long long>(game.LocalPlayerAddr()));
    std::printf("entity_list  : 0x%llX\n", static_cast<unsigned long long>(game.EntityListAddr()));
    std::printf("entity_count : 0x%llX\n", static_cast<unsigned long long>(game.EntityCountAddr()));
    std::printf("view_matrix  : 0x%llX\n", static_cast<unsigned long long>(game.ViewMatrixAddr()));

    if (!game.Update()) {
        std::printf("snapshot failed (stale offsets or not in a match)\n");
        return 2;
    }

    const Snapshot& snap = game.Current();
    std::printf("local player : 0x%llX  team=%d  pos=(%.1f %.1f %.1f)\n",
                static_cast<unsigned long long>(snap.localPlayer),
                snap.localTeam,
                snap.localPosition.x, snap.localPosition.y, snap.localPosition.z);
    std::printf("entities     : %zu\n", snap.entities.size());

    int shown = 0;
    for (const Entity& entity : snap.entities) {
        if (shown++ >= 15)
            break;
        float distance = (entity.position - snap.localPosition).Length();
        std::printf("  [%2d] base=0x%llX team=%d hp=%.0f/%.0f dist=%.0fm pos=(%.1f %.1f %.1f) name=%s\n",
                    shown, static_cast<unsigned long long>(entity.base),
                    entity.team, entity.health, entity.maxHealth, distance,
                    entity.position.x, entity.position.y, entity.position.z,
                    entity.name.c_str());
    }
    return 0;
}
