#pragma once

/** Saidas de cada celula na grade de patrulha. Uma ilha sem portais.
 * A origem pode estar sobre um obstaculo. Verificamos so o destino e
 * as duas laterais das diagonais, como em lower_grid_distances.
 */
struct WaypointGrid {
    std::vector<uint8_t> exits;
    unsigned stride = 0;

    template <class Walkable> void build(unsigned w, unsigned h, Walkable free) {
        stride = w;
        exits.resize(size_t(w) * h);
        for (size_t i = 0; i < exits.size(); ++i) {
            const bool left = i % w && free(i - 1);
            const bool right = i % w + 1 < w && free(i + 1);
            const bool up = i >= w && free(i - w);
            const bool down = i + w < exits.size() && free(i + w);
            exits[i] = left | (right << 1) | (up << 2) | (down << 3) |
                       ((left && up && free(i - w - 1)) << 4) | ((right && up && free(i - w + 1)) << 5) |
                       ((left && down && free(i + w - 1)) << 6) | ((right && down && free(i + w + 1)) << 7);
        }
    }

    template <class Relax> void visit(size_t i, uint32_t distance, Relax &relax) const {
        const unsigned bits = exits[i];
        const auto straight = distance + augs::grid_straight_step_cost_v;
        const auto diagonal = distance + augs::grid_diagonal_step_cost_v;
        if (bits & 1)
            relax(i - 1, straight);
        if (bits & 2)
            relax(i + 1, straight);
        if (bits & 4)
            relax(i - stride, straight);
        if (bits & 8)
            relax(i + stride, straight);
        if (bits & 16)
            relax(i - stride - 1, diagonal);
        if (bits & 32)
            relax(i - stride + 1, diagonal);
        if (bits & 64)
            relax(i + stride - 1, diagonal);
        if (bits & 128)
            relax(i + stride + 1, diagonal);
    }
};
