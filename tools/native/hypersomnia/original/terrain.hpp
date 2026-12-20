#pragma once
#include "bridge.hpp"

/** Piso sem perda. Cada bloco 16 x 16 usa uma paleta local ou 256 indices diretos. */
struct Terrain {
    static constexpr unsigned MaxTiles = 4352;
    uint32_t directory[MaxTiles]; // 8 bits de tamanho da paleta, 24 de posicao.
    uint8_t bytes[576 * 1024];

    static unsigned bits(unsigned n) {
        unsigned k = 0;
        while ((1u << k) < n)
            ++k;
        return k;
    }

    bool valid(unsigned w, unsigned h, unsigned *used = nullptr) const {
        unsigned count = ((w + 15) / 16) * ((h + 15) / 16);
        if (!count || count > MaxTiles)
            return false;
        unsigned end = 0;
        for (unsigned i = 0; i < count; ++i) {
            unsigned n = directory[i] >> 24;
            unsigned size = n ? n + bits(n) * 32 : 256;
            unsigned start = directory[i] & 0xffffff;
            if (start > sizeof bytes - size)
                return false;
            if (start + size > end)
                end = start + size;
        }
        if (used)
            *used = end;
        return true;
    }

    void expand(unsigned id, uint8_t *dst, unsigned stride) const {
        const unsigned n = directory[id] >> 24;
        const auto *palette = bytes + (directory[id] & 0xffffff);
        if (!n) {
            for (int y = 0; y < 16; ++y)
                __builtin_memcpy(dst + y * stride, palette + y * 16, 16);
            return;
        }
        if (n == 1) {
            for (int y = 0; y < 16; ++y)
                __builtin_memset(dst + y * stride, *palette, 16);
            return;
        }
        const unsigned k = bits(n), mask = (1u << k) - 1;
        auto *src = palette + n;
        unsigned available = 0, word = 0;
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                if (available < k) {
                    word |= unsigned(*src++) << available;
                    available += 8;
                }
                const unsigned color = word & mask;
                dst[y * stride + x] = palette[color < n ? color : 0];
                word >>= k;
                available -= k;
            }
        }
    }
};
using PackedAtlas = LevelAtlas<Terrain>;

/** Janela circular com uma borda para a camera desalinhada. Atualizada antes de desenhar. */
struct TerrainWindow {
    static constexpr int Width = 33 * 16, Height = 20 * 16;
    uint8_t pixels[Width * Height];
    uint16_t tags[Height / 16][Width / 16];
    int left, right, top, bottom;

    void reset() {
        __builtin_memset(tags, 0xff, sizeof tags);
        left = -1;
    }

    void update(const PackedAtlas &scene, int x, int y, int w, int h) {
        const int a = x * 4 / scene.scale / 16, b = (x + w - 1) * 4 / scene.scale / 16;
        const int c = y * 4 / scene.scale / 16, d = (y + h - 1) * 4 / scene.scale / 16;
        if (a == left && b == right && c == top && d == bottom)
            return;
        left = a;
        right = b;
        top = c;
        bottom = d;
        for (int j = c; j <= d; ++j) {
            const int ty = j % (Height / 16);
            for (int i = a; i <= b; ++i) {
                const int tx = i % (Width / 16);
                const unsigned id = j * ((scene.w + 15) / 16) + i;
                if (tags[ty][tx] == id)
                    continue;
                scene.ground.expand(id, pixels + (ty * Width + tx) * 16, Width);
                tags[ty][tx] = id;
            }
        }
    }
};
