#pragma once
#include "bridge.hpp"
#include <algorithm>

// Um bit por pixel. Cada triangulo inclui o centro do pixel na borda
// esquerda e exclui o da direita para nao abrir frestas entre setores.
struct SightMask {
    static constexpr int words = ViewW / 32;
    uint32_t bits[ViewH][words];
    bool seen(int x, int y) const {
        return unsigned(x) < ViewW && unsigned(y) < ViewH && (bits[y][x >> 5] & (1u << (x & 31)));
    }
    bool intersects(int x, int y, int radius) const {
        int first = std::max(0, x - radius), last = std::min(ViewW - 1, x + radius);
        if (first > last)
            return false;
        for (int row = std::max(0, y - radius); row <= std::min(ViewH - 1, y + radius); row++) {
            for (int word = first >> 5; word <= last >> 5; ++word) {
                uint32_t v = bits[row][word];
                if (word == first >> 5)
                    v &= ~0u << (first & 31);
                if (word == last >> 5)
                    v &= ~0u >> (31 - (last & 31));
                if (v)
                    return true;
            }
        }
        return false;
    }
    static int column(SightPoint a, SightPoint b, int y) {
        const int n = a.x * (b.y - a.y) + (b.x - a.x) * (y - a.y);
        const int d = (b.y - a.y) * 16;
        return std::clamp((n + d / 2 - 1) / d, 0, ViewW);
    }
    void triangle(SightPoint a, SightPoint b, SightPoint c) {
        if (a.y > b.y)
            std::swap(a, b);
        if (b.y > c.y)
            std::swap(b, c);
        if (a.y > b.y)
            std::swap(a, b);
        int limit = std::min(ViewH, (c.y + 7) >> 4);
        for (int row = std::max(0, (a.y + 7) >> 4); row < limit; ++row) {
            int y = row * 16 + 8;
            int l = column(a, c, y), r = y < b.y ? column(a, b, y) : column(b, c, y);
            if (l == r)
                continue;
            if (l > r)
                std::swap(l, r);
            int first = l >> 5, last = (r - 1) >> 5;
            auto left = ~0u << (l & 31), right = ~0u >> (31 - ((r - 1) & 31));
            auto *p = bits[row];
            if (first == last)
                p[first] |= left & right;
            else {
                p[first] |= left;
                for (int j = first + 1; j < last; j++)
                    p[j] = ~0u;
                p[last] |= right;
            }
        }
    }
    void build(const Sight &s) {
        __builtin_memset(bits, 0, sizeof(bits));
        if (s.active)
            for (int i = 0; i < s.count; ++i)
                triangle(s.eye, s.edges[i].a, s.edges[i].b);
    }
};
