#pragma once
#include "bridge.hpp"
#include "game/common_state/bot_waypoints_settings.h"

namespace editor_markers {
struct Spawn {
    int16_t x, y, rotation;
};
struct Waypoint {
    int16_t x, y;
    float rotation;
    uint8_t faction, letter, push, camp, far;
    float low, high;
};
struct Map {
    uint16_t w, h, teams, solo, points;
    bot_waypoints_mode mode;
    const Start *teamStarts;
    const Spawn *spawns;
    const Waypoint *waypoints;
};
#include "generated/markers.inc"

// Preserva a ABI do atlas e a ordem do perfil rapido, inclusive nos testes de bancada.
static const Map *lookup(const Level &level) {
    static_assert(sizeof(Start) == 8);
    if (level.mode == Defusal)
        return nullptr;
    for (const auto &m : maps)
        if (m.w == level.width && m.h == level.height && m.teams == level.nstarts && m.teams <= MaxStarts &&
            !__builtin_memcmp(level.starts, m.teamStarts, m.teams * sizeof(Start)))
            return &m;
    return nullptr;
}
} // namespace editor_markers
