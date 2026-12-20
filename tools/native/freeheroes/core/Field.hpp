/*
 * Copyright (C) 2020 Smirnov Vladimir / mapron1@gmail.com
 * SPDX-License-Identifier: MIT
 * See LICENSE file for details.
 */
#pragma once

// FreeHeroes, BattleFieldPosition.hpp e BattleField.cpp.
// Especializacao para pilhas de uma casa e campo fixo, sem STL dinamica.
#include <stdint.h>
#include <algorithm>
#include <limits>
namespace FreeHeroes::Core {
constexpr int width = 12, height = 6, cells = width * height;
enum class BattleDirection { None = -1, TR = 0, R, BR, BL, L, TL /*, Top, Bottom*/ };
struct BattlePosition {
    static constexpr const int invalid = std::numeric_limits<int>::min();
    static constexpr const int decartMultiplier = 2;

    int x = invalid;
    int y = invalid;

    constexpr bool operator==(BattlePosition p) const { return p.x == x && p.y == y; }
    constexpr bool operator!=(BattlePosition p) const { return !(*this == p); }
    constexpr int index() const { return y * width + x; }
    constexpr BattlePosition operator+(const BattlePosition &rh) const noexcept {
        return {x + rh.x, y + rh.y};
    }

    constexpr int hexDistance(const BattlePosition &to) const noexcept {
        const int x1 = x;
        const int x2 = to.x;
        const int y1 = y;
        const int y2 = to.y;

        const int du = (y2 / 2 + x2) - (y1 / 2 + x1);
        const int dv = y2 - y1;
        const int adu = du < 0 ? -du : du;
        const int adv = dv < 0 ? -dv : dv;

        // if du and dv have the same sign: max(|du|, |dv|), by using the diagonals
        // if du and dv have different signs: |du| + |dv|, because the diagonals are unproductive
        return ((du >= 0 && dv >= 0) || (du < 0 && dv < 0)) ? std::max(adu, adv) : (adu + adv);
    }
};
struct BattleFieldGeometry {
    static bool isValid(BattlePosition p) { return unsigned(p.x) < width && unsigned(p.y) < height; }
    BattlePosition neighbour(BattlePosition, BattleDirection) const noexcept;
};
inline BattlePosition BattleFieldGeometry::neighbour(const BattlePosition pos,
                                                     BattleDirection direction) const noexcept {
    const bool oddRow = pos.y % 2 == 1;
    const int evenRightStep = oddRow ? 0 : 1;
    const int oddLeftStep = oddRow ? -1 : 0;
    // clang-format off
    switch (direction) {
        case BattleDirection::TR: return pos + BattlePosition{evenRightStep, -1};
        case BattleDirection::R:  return pos + BattlePosition{1,              0};
        case BattleDirection::BR: return pos + BattlePosition{evenRightStep,  1};

        case BattleDirection::TL: return pos + BattlePosition{oddLeftStep, -1};
        case BattleDirection::L:  return pos + BattlePosition{-1,           0};
        case BattleDirection::BL: return pos + BattlePosition{oddLeftStep,  1};
        case BattleDirection::None:
            break;
    }
    // clang-format on

    return {};
}

static_assert(BattlePosition{0, 0}.hexDistance(BattlePosition{0, 0}) == 0);
static_assert(BattlePosition{0, 0}.hexDistance(BattlePosition{1, 0}) == 1);
static_assert(BattlePosition{0, 0}.hexDistance(BattlePosition{0, 1}) == 1);
static_assert(BattlePosition{0, 0}.hexDistance(BattlePosition{1, 1}) == 1);
static_assert(BattlePosition{0, 0}.hexDistance(BattlePosition{2, 1}) == 2);
static_assert(BattlePosition{2, 1}.hexDistance(BattlePosition{0, 0}) == 2);
static_assert(BattlePosition{0, 0}.hexDistance(BattlePosition{2, 2}) == 3);
static_assert(BattlePosition{0, 0}.hexDistance(BattlePosition{2, 0}) == 2);
static_assert(BattlePosition{0, 0}.hexDistance(BattlePosition{4, 3}) == 5);
static_assert(BattlePosition{1, 2}.hexDistance(BattlePosition{3, 1}) == 2);
static_assert(BattlePosition{1, 2}.hexDistance(BattlePosition{3, 2}) == 2);

// BattleFieldPathFinder.cpp: marcacao na entrada da fila evita conjuntos e
// limita a fila ao numero de casas. Mesma prioridade em empates de gradiente.
struct BattleFieldPathFinder : BattleFieldGeometry {
    int8_t matrix[cells];
    void floodFill(BattlePosition start, const bool *obstacles) {
        BattlePosition edge[cells];
        int head = 0, tail = 0;
        for (auto &d : matrix)
            d = -1;
        matrix[start.index()] = 0;
        edge[tail++] = start;
        while (head < tail) {
            auto pos = edge[head++];
            for (int i = 0; i < 6; i++) {
                auto next = neighbour(pos, BattleDirection(i));
                if (!isValid(next))
                    continue;
                int index = next.index();
                if (obstacles[index] || matrix[index] >= 0)
                    continue;
                matrix[index] = matrix[pos.index()] + 1;
                edge[tail++] = next;
            }
        }
    }
    int distanceTo(BattlePosition pos) const { return isValid(pos) ? matrix[pos.index()] : -1; }
    BattlePosition previous(BattlePosition end) const {
        using D = BattleDirection;
        constexpr D priorities[] = {D::BR, D::R, D::TR, D::TL, D::L, D::BL};
        int distance = distanceTo(end);
        if (distance > 0)
            for (auto dir : priorities) {
                auto pos = neighbour(end, dir);
                if (distanceTo(pos) == distance - 1)
                    return pos;
            }
        return end;
    }
    BattlePosition fromStartTo(BattlePosition end, int steps) const {
        while (distanceTo(end) > steps && steps >= 0)
            end = previous(end);
        return end;
    }
};
} // namespace FreeHeroes::Core
