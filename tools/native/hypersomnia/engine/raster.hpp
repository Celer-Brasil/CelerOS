#pragma once
#include "../../common/celer_io.h"
namespace rv_display {
using Ink = uint16_t;
constexpr Ink Black = 0x0863, White = 0xefff, Gold = 0xff24, Red = 0xfaa5, Ice = 0x4fff, Fog = 0x8575,
              Steel = 0x2248;
using Scanline = Ink[W];
static Scanline *frame;
static Ink row[W * 2];
// Cada bit indica 16 x 4 pixels do quadro com desenho sobre o piso.
// So materializa esses blocos. O restante vem direto do mapa na ampliacao.
constexpr int TileW = 16, TileH = 4, Bands = H / TileH;
static_assert(W == TileW * 32 && H % TileH == 0);
struct Layers {
    uint32_t tiles[Bands];
    int x, y;
};
static Layers layer;
// Blocos ja compostos no quadro atual cujo fundo tambem esta no painel.
// Ficam zerados quando o jogo nao separa fundo e primeiro plano.
static uint32_t background[Bands];
static void prepare(int x, int y, int w, int h) {
    int x1 = std::max(0, x), x2 = std::min(W, x + w);
    int y1 = std::max(0, y), y2 = std::min(H, y + h);
    if (x2 <= x1 || y2 <= y1)
        return;
    uint32_t mask = (~0u << (x1 / TileW)) & (~0u >> ((W - x2) / TileW));
    for (int band = y1 / TileH; band <= (y2 - 1) / TileH; band++) {
        uint32_t bits = mask & ~(layer.tiles[band] | background[band]);
        layer.tiles[band] |= mask;
        if (!bits)
            continue;
        for (int tile = x1 / TileW; tile <= (x2 - 1) / TileW; tile++) {
            if (!(bits & (1u << tile)))
                continue;
            int i = tile * TileW;
            for (int j = band * TileH; j < (band + 1) * TileH; j++) {
#ifdef HYPER_TILED_FLOOR
                static_assert(TileW == 16);
                floorTile(i, j, floorColors, [&](int k, Ink c) { frame[j][k] = c; });
#else
                for (int k = 0; k < TileW; ++k)
                    frame[j][i + k] = floorSample(layer.x + i + k, layer.y + j);
#endif
            }
        }
    }
}
static void rect(int x, int y, int w, int h, Ink c) {
    prepare(x, y, w, h);
    for (int j = std::max(0, y); j < std::min(H, y + h); ++j)
        for (int i = std::max(0, x); i < std::min(W, x + w); ++i)
            frame[j][i] = c;
}
static void line(int x, int y, int x2, int y2, Ink c) {
    int dx = x2 - x, dy = y2 - y;
    int n = std::max(dx < 0 ? -dx : dx, dy < 0 ? -dy : dy);
    for (int i = 0; i <= n; ++i)
        rect(x + dx * i / std::max(1, n), y + dy * i / std::max(1, n), 1, 1, c);
}
static void disk(int x, int y, int r, Ink c) {
    for (int i = -r; i <= r; ++i) {
        int w = int(std::sqrt(float(r * r - i * i)));
        rect(x - w, y + i, 2 * w + 1, 1, c);
    }
}
static void ring(int x, int y, int r, Ink c) {
    for (int i = 0; i <= r; ++i) {
        int j = int(std::sqrt(float(r * r - i * i)) + 0.5f);
        if (i > j)
            break;
        for (int s = -1; s <= 1; s += 2)
            for (int t = -1; t <= 1; t += 2) {
                rect(x + s * i, y + t * j, 1, 1, c);
                rect(x + s * j, y + t * i, 1, 1, c);
            }
    }
}
// Colunas de 7 bits, algarismos e maiusculas.
static void label(int x, int y, const char *s, Ink c, int scale = 1) {
    static constexpr uint8_t glyph[][5] = {
        {62, 65, 65, 65, 62},   {0, 66, 127, 64, 0},   {98, 81, 73, 73, 70},  {34, 65, 73, 73, 54},
        {24, 20, 18, 127, 16},  {39, 69, 69, 69, 57},  {62, 73, 73, 73, 48},  {1, 1, 121, 5, 3},
        {54, 73, 73, 73, 54},   {6, 73, 73, 73, 62},   {126, 9, 9, 9, 126},   {127, 73, 73, 73, 54},
        {62, 65, 65, 65, 34},   {127, 65, 65, 65, 62}, {127, 73, 73, 73, 65}, {127, 9, 9, 9, 1},
        {62, 65, 73, 73, 122},  {127, 8, 8, 8, 127},   {0, 65, 127, 65, 0},   {32, 64, 65, 63, 1},
        {127, 8, 20, 34, 65},   {127, 64, 64, 64, 64}, {127, 2, 12, 2, 127},  {127, 4, 8, 16, 127},
        {62, 65, 65, 65, 62},   {127, 9, 9, 9, 6},     {62, 65, 81, 33, 94},  {127, 9, 25, 41, 70},
        {38, 73, 73, 73, 50},   {1, 1, 127, 1, 1},     {63, 64, 64, 64, 63},  {31, 32, 64, 32, 31},
        {127, 32, 24, 32, 127}, {99, 20, 8, 20, 99},   {3, 4, 120, 4, 3},     {97, 81, 73, 69, 67}};
    for (; *s; ++s, x += 6 * scale) {
        if (*s == ' ')
            continue;
        int k = (*s >= 'A' ? *s - 'A' + 10 : *s - '0');
        if (k < 0 || k >= 36)
            continue;
#ifdef HYPER_TILED_FLOOR
        // Um glifo inteiro exige uma unica preparacao. Nas bordas, rect faz o recorte.
        if (scale == 1 && unsigned(x) <= W - 5 && unsigned(y) <= H - 7) {
            prepare(x, y, 5, 7);
            for (int i = 0; i < 5; ++i) {
                const unsigned bits = glyph[k][i];
#pragma GCC unroll 7
                for (int j = 0; j < 7; ++j)
                    if (bits & (1u << j))
                        frame[y + j][x + i] = c;
            }
            continue;
        }
#endif
        for (int i = 0; i < 5; ++i)
            for (int j = 0; j < 7; ++j)
                if (glyph[k][i] & (1 << j))
                    rect(x + scale * i, y + scale * j, scale, scale, c);
    }
}
static void number(int x, int y, int v, Ink c, int scale = 1) {
    char buf[4] = {};
    v = std::clamp(v, 0, 999);
    int n = 3;
    do {
        buf[--n] = char('0' + v % 10);
        v /= 10;
    } while (v);
    label(x, y, buf + n, c, scale);
}
static void panel(int x, int y, int w, int h) {
    prepare(x, y, w, h);
#ifdef HYPER_TILED_FLOOR
    // A mascara zera os dois bits baixos de cada cor antes do deslocamento.
    // Nenhum bit nem transporte atravessa a fronteira entre os dois pixels.
    using Word [[gnu::may_alias]] = uint32_t;
    for (int j = y; j < y + h; j++) {
        int i = x;
        if (i < x + w && (uintptr_t(&frame[j][i]) & 2)) {
            frame[j][i] = ((frame[j][i] & 0xe79c) >> 2) + 0x0842;
            ++i;
        }
#pragma GCC unroll 4
        for (; i + 1 < x + w; i += 2) {
            auto &v = *reinterpret_cast<Word *>(&frame[j][i]);
            v = ((v & 0xe79ce79cu) >> 2) + 0x08420842u;
        }
        if (i < x + w)
            frame[j][i] = ((frame[j][i] & 0xe79c) >> 2) + 0x0842;
    }
#else
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            frame[j][i] = ((frame[j][i] & 0xe79c) >> 2) + 0x0842;
#endif
}
struct Panel {
    Ink *px;
    int stride;
    Layers last;
    // O relogio nao avanca entre rodadas, nem no quadro em que os jogadores renascem.
    uint32_t tick, buttons;
    int fps;
    unsigned idle;
    int equipped;
};
static Panel panelCache;
static CelerIO videoIO;
struct VideoTask {
    Ink *px;
    int stride;
    bool all;
};

// RISC-V basico sem rev8. Uma rotacao troca os bytes dos dois pixels de uma vez.
static inline uint32_t pairPixels(Ink pixel) {
    uint32_t pair = uint32_t(pixel) * 0x10001u;
    return (pair << 8) | (pair >> 24);
}

__attribute__((noinline, optimize("O3"))) static void expand(Ink *out, int stride, bool all, int first,
                                                             int last) {
    using Word [[gnu::may_alias]] = uint32_t;
    for (int j = first; j < last; j++) {
        const int band = j / TileH;
        const uint32_t active = layer.tiles[band] | background[band];
        // Apague tambem o rastro dos objetos que sairam deste bloco.
        const uint32_t dirty = all ? ~0u : layer.tiles[band] | panelCache.last.tiles[band];
        if (!dirty)
            continue;
        auto *a = reinterpret_cast<Word *>(out + 2 * j * stride);
        auto *b = reinterpret_cast<Word *>(out + (2 * j + 1) * stride);
        for (int i = 0; i < W; i += TileW) {
            const auto bit = 1u << (i / TileW);
            if (!(dirty & bit))
                continue;
            if (!(active & bit)) {
#ifdef HYPER_TILED_FLOOR
                floorTile(i, j, floorPairs, [&](int k, uint32_t c) { a[k] = b[k] = c; });
#else
                for (int k = i; k < i + TileW; ++k)
                    a[k] = b[k] = pairPixels(floorSample(layer.x + k, layer.y + j));
#endif
                continue;
            }
#pragma GCC unroll 4
            for (int k = i; k < i + TileW; ++k) {
                auto color = pairPixels(frame[j][k]);
                a[k] = color;
                b[k] = color;
            }
        }
    }
}
static void secondHalf(void *arg) {
    auto &job = *static_cast<VideoTask *>(arg);
    expand(job.px, job.stride, job.all, H / 2, H);
}
static void fallback(CelerScreen *out) {
    panelCache.px = nullptr;
    for (int j = 0; j < H; j++) {
        for (int i = 0; i < W; i++) {
            const bool active = (layer.tiles[j / TileH] | background[j / TileH]) & (1u << (i / TileW));
            auto pixel = active ? frame[j][i] : floorSample(layer.x+i,layer.y+j);
            row[2 * i] = row[2 * i + 1] = __builtin_bswap16(pixel);
        }
        for (int y = 2 * j; y < 2 * j + 2; y++) {
            if (out->put)
                out->put(out->putCtx, y, row);
            else
                std::copy_n(row, W * 2, out->px + y * out->stride);
        }
    }
}
} // namespace rv_display
