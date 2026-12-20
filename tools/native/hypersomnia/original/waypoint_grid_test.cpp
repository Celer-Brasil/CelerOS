// Compara todas as ocupacoes 3 x 3 com a enumeracao original do PC.
#include "overlay/augs/algorithm/grid_distances.h"
#include "waypoint_grid.hpp"
#include <cassert>
#include <cstdio>

static unsigned checks;
static void compare(unsigned w, unsigned h, unsigned blocked) {
    augs::grids_layout layout;
    layout.add(vec2u(w, h));
    auto free = [&](size_t i) {
        assert(i < layout.total);
        return !(blocked & (1u << i));
    };
    WaypointGrid grid;
    grid.build(w, h, free);
    auto noPortals = [](size_t, auto) {};
    constexpr uint32_t far = augs::grid_distance_unreachable_v;
    for (size_t i = 0; i < layout.total; ++i) {
        for (uint32_t cutoff : {0u, 10u, 11u, 14u, 15u, 25u, far}) {
            std::vector<uint32_t> expected(layout.total, far), result(expected);
            // Origem repetida, indice invalido e atualizacao incremental.
            for (const std::vector<size_t> &sources :
                 {std::vector<size_t>{i, i, layout.total}, std::vector<size_t>{0, layout.total - 1}}) {
                augs::lower_grid_distances(layout, free, noPortals, sources, expected, cutoff);
                augs::lower_grid_distances(layout, grid, nullptr, sources, result, cutoff);
                assert(expected == result);
                ++checks;
            }
        }
    }
}

int main() {
    for (unsigned mask = 0; mask < 512; ++mask) {
        compare(3, 3, mask);
        compare(1, 9, mask);
        compare(9, 1, mask);
    }
    printf("Grade de patrulha, %u vetores de distancias identicos OK\n", checks);
}
