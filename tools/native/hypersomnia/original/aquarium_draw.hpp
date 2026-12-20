#pragma once
namespace rv_display {
// COLOR_WAVE do sprite do PC. Fase em 800 passos, saturacao e valor maximos.
struct FishTint {
    int r, g, b;
};
static FishTint fishHue(unsigned phase) {
    unsigned h = (phase % 800) * 6;
    int k = (h % 800) * 255 / 800;
    const FishTint sectors[] = {{255, k, 0},       {255 - k, 255, 0}, {0, 255, k},
                                {0, 255 - k, 255}, {k, 0, 255},       {255, 0, 255 - k}};
    auto c = sectors[h / 800];
    if (c.b == 255 && c.g < 100)
        c.r = c.g ? 100 - c.g / 3 : std::max(100, c.r);
    return c;
}
static void drawAquarium() {
    FishTint tint[fishClips[4].w];
    bool gradient = false;
    // Dragoes no fundo, peixes pequenos e aguas-vivas na camada superior.
    for (int bottom = 1; bottom >= 0; --bottom) {
        for (unsigned i = 0; i < state.water.count; ++i) {
            const auto &p = state.water.fish[i];
            if ((p.kind >= 4) != bottom)
                continue;
            const int x = p.x / 4 - layer.x, y = p.y / 4 - layer.y;
            if (x < -16 || x >= W + 16 || y < -18 || y >= H + 16)
                continue;
            const auto &clip = fishClips[p.kind == 5 ? 4 : p.kind];
            if (p.image >= clip.frames)
                continue;
            const int w = clip.w, h = clip.h;
            const auto *src = fishPixels + clip.offset + p.image * w * h;
            if (p.kind == 5 && !gradient) {
                auto left = fishHue(2 * updates), right = fishHue(updates + 240);
                for (int k = 0; k < w; ++k) {
                    auto mix = [&](int a, int b) { return 1 + (a * (w - 1 - k) + b * k) / (w - 1); };
                    tint[k] = {mix(left.r, right.r), mix(left.g, right.g), mix(left.b, right.b)};
                }
                gradient = true;
            }
            int u = p.ux * 2, v = p.uy * 2;
            int rx = ((u < 0 ? -u : u) * w + (v < 0 ? -v : v) * h + 511) >> 9;
            int ry = ((v < 0 ? -v : v) * w + (u < 0 ? -u : u) * h + 511) >> 9;
            int left = std::max(0, x - rx), right = std::min(W - 1, x + rx);
            prepare(x - rx, y - ry, 2 * rx + 1, 2 * ry + 3);
            // De cima para baixo para a sombra nao cobrir o proprio sprite.
            for (int j = std::max(0, y - ry); j <= std::min(H - 1, y + ry); ++j) {
                int sx = w * 128 + (left - x) * u + (j - y) * v;
                int sy = h * 128 + (j - y) * u - (left - x) * v;
                for (int k = left; k <= right; ++k, sx += u, sy -= v) {
                    if (unsigned(sx) >= unsigned(w * 256) || unsigned(sy) >= unsigned(h * 256))
                        continue;
                    auto c = src[(sy >> 8) * w + (sx >> 8)];
                    if (!c)
                        continue;
                    if (p.kind == 5) {
                        auto t = tint[sx >> 8];
                        c = (((c >> 11) * t.r >> 8) << 11) | ((((c >> 5) & 63) * t.g >> 8) << 5) |
                            ((c & 31) * t.b >> 8);
                    }
                    if (j + 2 < H)
                        frame[j + 2][k] = (frame[j + 2][k] & 0xf7de) >> 1;
                    frame[j][k] = c;
                }
            }
        }
    }
}
} // namespace rv_display
