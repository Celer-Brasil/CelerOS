#pragma once
#include "game/common_state/cosmos_pathfinding.h"
#include "arena_grid.hpp"
#include <cstdint>

/** Trechos de A* na ilha fixa de uma partida local. A chave usa as celulas
 *  viaveis, depois das consultas de fisica nas duas pontas. Cada partida
 *  constroi uma nova ilha em setup.hpp e descarta todo o cache ao sair. */
struct ArenaRoutes {
    static constexpr unsigned Capacity = 12, Steps = 192;
    using Path = std::vector<pathfinding_node>;
    struct Entry {
        unsigned length = 0;
        vec2u from, to;
        struct Cell {
            uint8_t x, y;
        } cells[Steps];
    } entries[Capacity];
    unsigned next = 0;
    // O servico permite apenas uma simulacao por vez. O desenho nao usa A*.
    static inline ArenaRoutes *active = nullptr;
    const void *island = nullptr;
    ArenaGrid grid;

    bool read(vec2u from, vec2u to, Path &out) const {
        for (const auto &e : entries) {
            if (!e.length || e.from != from || e.to != to)
                continue;
            out.reserve(e.length);
            for (unsigned i = 0; i < e.length; ++i)
                out.emplace_back(vec2u(e.cells[i].x, e.cells[i].y));
            return true;
        }
        return false;
    }

    void save(vec2u from, vec2u to, const Path &path) {
        if (path.empty() || path.size() > Steps)
            return;
        auto &e = entries[next];
        next = (next + 1) % Capacity;
        e.from = from;
        e.to = to;
        e.length = path.size();
        for (unsigned i = 0; i < e.length; ++i) {
            const auto xy = path[i].cell_xy;
            e.cells[i] = {uint8_t(xy.x), uint8_t(xy.y)};
        }
    }
};
