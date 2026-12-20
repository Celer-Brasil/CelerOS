#pragma once
#include "game/common_state/cosmos_pathfinding.h"
#include "augs/enums/callback_result.h"
#include <limits>

/** Adaptador de grade fixa para o A* de augs. O chamador limita cada eixo
 * a 256 celulas. O indice linear e o par XY cabem juntos em 32 bits. */
struct ArenaGrid {
    struct Cell {
        uint8_t x, y;
        uint16_t index;
        vec2u xy() const { return vec2u(x, y); }
    };
    static_assert(sizeof(Cell) == 4);
    // A busca termina com itens na fila. Limpe sem reordenar o heap a cada descarte.
    struct Frontier : augs::astar_queue_type<Cell> {
        void clear() { this->c.clear(); }
    } queue;
    std::vector<uint8_t> exits;
    // A ilha e fixa. Gere cada mascara pelo enumerador original no primeiro uso.
    static uint8_t buildMask(auto &graph, const auto &walkable, vec2u cell) {
        uint8_t bits = 0;
        graph.for_each_neighbor_8_with_weight(cell, walkable, [&](vec2u next, float) {
            auto dir = vec2i(next) - vec2i(cell);
            for (unsigned i = 0; i < 8; ++i)
                if (dir == CELL_DIRECTIONS_8[i])
                    bits |= 1u << i;
            return callback_result::CONTINUE;
        });
        return bits;
    }
    bool find(auto &graph, vec2u from, vec2u to, const auto &walkable, const auto &heuristic) {
        auto &ctx = graph.context;
        const unsigned width = graph.size.x;
        const auto count = width * graph.size.y;
        exits.resize(count);
        auto cell = [width](vec2u c) {
            return Cell{uint8_t(c.x), uint8_t(c.y), uint16_t(c.y * width + c.x)};
        };
        auto &status = ctx.cells_pathfinding_visited;
        auto &cost = ctx.cells_g_costs;
        auto &parent = ctx.cells_parent;
        status.assign(count, 0);
        cost.resize(count);
        parent.resize(count);
        queue.clear();
        auto neighbors = [&](Cell c, const auto &visit) {
            unsigned bits = exits[c.index];
            if (!bits)
                bits = exits[c.index] = buildMask(graph, walkable, c.xy());
            // A ordem dos empates depende da ordem original dos oito vizinhos.
            while (bits) {
                unsigned d = __builtin_ctz(bits);
                bits &= bits - 1;
                auto dir = CELL_DIRECTIONS_8[d];
                auto x = unsigned(c.x + dir.x), y = unsigned(c.y + dir.y);
                if (visit(cell(vec2u(x, y)), CELL_WEIGHTS_8[d]) == callback_result::ABORT)
                    return;
            }
        };
        // 0 = sem custo, 1 = na fila, 2 = visitado. Cada pai lido ja foi gravado nesta busca.
        return augs::astar_find_path_weighted(
            queue, cell(from), [&](Cell c) { return status[c.index] == 2; },
            [&](Cell c) { status[c.index] = 2; }, neighbors, [&](Cell c) { return heuristic(c.xy()); },
            [goal = cell(to)](Cell c) { return c.index == goal.index; },
            [&](Cell c, Cell prev) { parent[c.index] = prev.index; },
            [&](Cell c) { return status[c.index] ? cost[c.index] : std::numeric_limits<float>::max(); },
            [&](Cell c, float value) {
                status[c.index] = 1;
                cost[c.index] = value;
            });
    }
};
