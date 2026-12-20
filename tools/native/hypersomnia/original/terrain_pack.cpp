// Converte a cena gerada pelo editor e compara cada indice reconstruido.
#include "terrain.hpp"
#include "lz4/lz4.h"
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

static Atlas scene;
static PackedAtlas result;
static TerrainWindow window;

int main(int argc, char **argv) {
    assert(argc == 3);
    std::ifstream input(argv[1], std::ios::binary);
    std::vector<char> raw((std::istreambuf_iterator<char>(input)), {});
    assert(LZ4_decompress_safe(raw.data(), (char *)&scene, raw.size(), sizeof scene) == sizeof scene);
    static_assert(offsetof(Atlas, ground) == offsetof(PackedAtlas, ground));
    std::memcpy(&result, &scene, offsetof(Atlas, ground));
    auto &out = result.ground;
    unsigned count = 0, used = 0;
    const int w = scene.w, h = scene.h;
    for (int y = 0; y < h; y += 16) {
        for (int x = 0; x < w; x += 16) {
            uint8_t block[256]{}, palette[256]{}, decoded[256];
            int index[256];
            std::fill_n(index, 256, -1);
            unsigned n = 0;
            for (int j = 0; j < 16; ++j) {
                for (int i = 0; i < 16; ++i) {
                    const uint8_t color = x + i < w && y + j < h ? scene.ground[(y + j) * w + x + i] : 0;
                    block[j * 16 + i] = color;
                    if (index[color] < 0) {
                        index[color] = n;
                        palette[n++] = color;
                    }
                }
            }
            unsigned k = Terrain::bits(n);
            if (n + 32 * k >= 256)
                n = 0;
            const unsigned size = n ? n + 32 * k : 256;
            assert(count < Terrain::MaxTiles && used + size <= sizeof out.bytes);
            out.directory[count] = (n << 24) | used;
            auto *dst = out.bytes + used;
            if (n) {
                std::memcpy(dst, palette, n);
                dst += n;
                unsigned word = 0, available = 0;
                for (auto color : block) {
                    word |= unsigned(index[color]) << available;
                    available += k;
                    if (available >= 8) {
                        *dst++ = word;
                        available -= 8;
                        word >>= 8;
                    }
                }
                assert(available == 0);
            } else {
                std::memcpy(dst, block, 256);
            }
            out.expand(count++, decoded, 16);
            assert(!std::memcmp(block, decoded, 256));
            used += size;
        }
    }
    assert(out.valid(w, h));
    // Cobre bordas, voltas na janela e saltos de camera.
    window.reset();
    const int xmax = scene.level.width / 4 - 512, ymax = scene.level.height / 4 - 300;
    for (int i = 0; i < 80; ++i) {
        int x = i == 0 ? 0 : i == 1 ? xmax : (i * 173) % (xmax + 1);
        int y = i == 0 ? 0 : i == 1 ? ymax : (i * 97) % (ymax + 1);
        window.update(result, x, y, 512, 300);
        for (int j = y; j < y + 300; ++j) {
            for (int t = x; t < x + 512; ++t) {
                int col = t * 4 / scene.scale, row = j * 4 / scene.scale;
                assert(window.pixels[(row % window.Height) * window.Width + col % window.Width] ==
                       scene.ground[row * w + col]);
            }
        }
    }
    std::vector<char> packed(LZ4_compressBound(sizeof result));
    int len = LZ4_compress_default((char *)&result, packed.data(), sizeof result, packed.size());
    assert(len > 0 && len < int(sizeof result));
    std::ofstream output(argv[2], std::ios::binary);
    output.write(packed.data(), len);
    std::printf("Piso %dx%d, %u blocos, %u B, 80 janelas identicas, LZ4 %d B\n", w, h, count, used, len);
    return !output;
}
