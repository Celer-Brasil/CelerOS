#pragma once
namespace rv_display {
static void fuseBar(int x, int y, uint8_t fuse) {
    rect(x - 11, y - 1, 22, 4, Black);
    rect(x - 10, y, (20 * fuse + 254) / 255, 2, fuse < 86 ? Red : Gold);
}

// Usa a rotacao e a escala do Cosmos. A amostragem inversa em ponto fixo
// evita buracos quando o objeto gira. O atlas ja esta no modulo da loja.
static void drawLoose(bool flying) {
    unsigned count = 0;
    for (int i = 0; i < state.looseCount; ++i) {
        const auto &a = state.loose[i];
        if (bool(a.height || a.fuse) != flying || !a.scale || a.item > AmmoId)
            continue;
        int x = a.x / 4 - layer.x, ground = a.y / 4 - layer.y, y = ground - a.height;
        int r = (26 * a.scale + 63) >> 6;
        if (x < -r - 12 || x >= W + r + 12 || ground < -r || y >= H + r + 10)
            continue;
        if (!flying) {
            auto &prev = backdrop.ground[count];
            Backdrop::Ground now{int16_t(x), int16_t(y), a.ux, a.uy, a.item, a.scale, state.pickup == i};
            if (count >= backdrop.items || !(prev == now)) {
                if (count < backdrop.items)
                    prev.damage();
                prev = now;
                prev.damage();
            }
            ++count;
        }
        if (a.height)
            rect(x - r / 2, ground, r, 2, Black);
        int u = a.ux * 16384 / (127 * a.scale), v = a.uy * 16384 / (127 * a.scale);
        int left = std::max(0, x - r);
        prepare(x - r, y - r, 2 * r + 1, 2 * r + 1);
        for (int j = std::max(0, y - r); j <= std::min(H - 1, y + r); ++j) {
            int sx = (left - x) * u + (j - y) * v + (24 << 8);
            int sy = (j - y) * u - (left - x) * v + (9 << 8);
            for (int k = left; k <= std::min(W - 1, x + r); ++k, sx += u, sy -= v) {
                if (unsigned(sx) < 48 * 256 && unsigned(sy) < 18 * 256)
                    if (auto c = icons[a.item][sy >> 8][sx >> 8])
                        frame[j][k] = c;
            }
        }
        if (a.fuse)
            fuseBar(x, y - r - 4, a.fuse);
        if (state.pickup == i)
            ring(x, y, r + 2, Ice);
    }
    if (!flying) {
        for (unsigned i = count; i < backdrop.items; ++i)
            backdrop.ground[i].damage();
        backdrop.items = count;
    }
}

static void drawTraces() {
    for (unsigned i = 0; i < state.missiles; ++i) {
        const auto &t = state.shots[i];
        int ax = t.ax / 4 - layer.x, ay = t.ay / 4 - layer.y, bx = t.bx / 4 - layer.x,
            by = t.by / 4 - layer.y;
        if (std::max(ax, bx) < -2 || std::min(ax, bx) >= W + 2 || std::max(ay, by) < -2 ||
            std::min(ay, by) >= H + 2)
            continue;
        bool wide = std::max(bx - ax, ax - bx) > std::max(by - ay, ay - by);
        for (int n = 0; n < t.width; n++) {
            int d = n - t.width / 2, dx = wide ? 0 : d, dy = wide ? d : 0;
            line(ax + dx, ay + dy, bx + dx, by + dy, t.color ? t.color : Gold);
        }
        disk(bx, by, 1, White);
    }
}
} // namespace rv_display
