#pragma once
namespace rv_display {
// Marque o retangulo antigo e o novo. Um objeto pode descobrir um controle
// ou trocar de ordem com outro objeto sem alterar a cobertura total.
static void damageDecor(int x0, int y0, int x1, int y1) {
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    x1 = std::min(W - 1, x1);
    y1 = std::min(H - 1, y1);
    if (x0 > x1 || y0 > y1)
        return;
    const uint32_t bits = (~0u << (x0 / TileW)) & (~0u >> ((W - 1 - x1) / TileW));
    for (int band = y0 / TileH; band <= y1 / TileH; ++band)
        changedDecor[band] |= bits;
}

struct Backdrop {
    struct Furniture {
        MovingBody body;
        uint16_t rx, ry;
        void damage() const {
            // A sombra fica dois pixels a direita e quatro abaixo.
            damageDecor(body.x - rx, body.y - ry, body.x + rx + 2, body.y + ry + 4);
        }
    } visible[MaxMovers];
    struct Ground {
        int16_t x, y;
        int8_t ux, uy;
        uint8_t item, scale;
        bool selected;
        bool operator==(const Ground &b) const {
            return x == b.x && y == b.y && ux == b.ux && uy == b.uy && item == b.item && scale == b.scale &&
                   selected == b.selected;
        }
        void damage() const {
            int r = ((26 * scale + 63) >> 6) + (selected ? 2 : 0);
            damageDecor(x - r, y - r, x + r, y + r);
        }
    } ground[MaxLoose];
    unsigned items;
    unsigned count;
    bool valid;
    uint32_t tiles[Bands];

    void finish(bool same) {
        for (int j = 0; j < Bands; ++j) {
            if (!same)
                panelCache.last.tiles[j] |= tiles[j];
            tiles[j] = layer.tiles[j];
            if (same) {
                panelCache.last.tiles[j] |= changedDecor[j];
                background[j] = tiles[j];
                layer.tiles[j] = 0;
            }
        }
    }
};
static Backdrop backdrop;

// Cada textura existe uma vez no atlas. O Box2D fornece o centro e os eixos
// atuais. O piso sob o objeto e recuperado pelo mesmo cache do personagem.
static bool drawMoving() {
    unsigned count = 0;
    bool known = backdrop.valid;
    backdrop.valid = true;
    auto &scene = storage->data;
    auto &level = scene.level;
    for (unsigned i = 0; i < state.moving; i++) {
        auto &m = state.bodies[i];
        auto &b = level.walls[m.index];
        auto &img = scene.tiles[level.profile[b.profile].texture];
        int x = m.x / 4 - layer.x, y = m.y / 4 - layer.y;
        int u = m.ux, v = m.uy;
        int ax = u < 0 ? -u : u, ay = v < 0 ? -v : v;
        int rx = (ax * b.w + ay * b.h + 8191) >> 13, ry = (ax * b.h + ay * b.w + 8191) >> 13;
        if (x + rx + 2 < 0 || y + ry + 4 < 0 || x - rx >= W || y - ry >= H)
            continue;
        auto &prev = backdrop.visible[count];
        const auto &old = prev.body;
        if (count >= backdrop.count || old.index != m.index || old.x != x || old.y != y || old.ux != u ||
            old.uy != v) {
            if (count < backdrop.count)
                prev.damage();
            prev = {{int16_t(x), int16_t(y), m.ux, m.uy, m.index}, uint16_t(rx), uint16_t(ry)};
            prev.damage();
        }
        ++count;
        int sx = (b.flip & 1) ? -1 : 1, sy = (b.flip & 2) ? -1 : 1;
        int du = sx * u * 128 / b.w, dv = sx * v * 128 / b.w;
        int eu = -sy * v * 128 / b.h, ev = sy * u * 128 / b.h;
        prepare(x - rx, y - ry, 2 * rx + 3, 2 * ry + 5);
        int left = std::max(-2, x - rx);
        for (int j = std::max(-4, y - ry); j <= std::min(y + ry, H - 1); j++) {
            int tx = (TileSide << 9) + (left - x) * du + (j - y) * dv + (du + dv) / 2;
            int ty = (TileSide << 9) + (left - x) * eu + (j - y) * ev + (eu + ev) / 2;
            for (int k = left; k <= std::min(x + rx, W - 1); k++, tx += du, ty += eu) {
                if (unsigned(tx) >= TileSide * 1024 || unsigned(ty) >= TileSide * 1024)
                    continue;
                auto c = img[ty >> 10][tx >> 10];
                if (!c)
                    continue;
                if (k + 2 < W && j + 4 < H)
                    frame[j + 4][k + 2] = Black;
                if (k >= 0 && j >= 0)
                    frame[j][k] = c;
            }
        }
    }
    for (unsigned i = count; i < backdrop.count; ++i)
        backdrop.visible[i].damage();
    backdrop.count = count;
    return known;
}
} // namespace rv_display
