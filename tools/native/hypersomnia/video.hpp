#pragma once
// Cor indexada no buffer local. O painel recebe linhas RGB565 em ordem de fio.
namespace video {
enum Ink : uint8_t {
    Black,
    Deck,
    Tile,
    Grid,
    Steel,
    Rim,
    Mist,
    White,
    Deep,
    Teal,
    Ice,
    Wine,
    Red,
    Rose,
    Gold
};
constexpr unsigned palette[] = {0x080f1c, 0x101e32, 0x14273b, 0x1d354b, 0x314f68,
                                0x53768a, 0x99b7c6, 0xe4f6fd, 0x0a424c, 0x10b9ae,
                                0x62fff0, 0x602639, 0xf54e62, 0xff9b88, 0xffc460};
static uint8_t frame[H][W];
static uint16_t row[W * 2];

static void rect(int x, int y, int w, int h, Ink c) {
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
static void deck() {
    rect(0, 0, W, H, Black);
    rect(9, 36, W - 18, H - 72, Deck);
    for (int y = 38; y < 262; y += 32)
        for (int x = 16; x < 496; x += 32) {
            rect(x, y, 31, 31, Tile);
            rect(x, y, 31, 1, Grid);
            rect(x, y, 1, 31, Grid);
            rect(x + 2, y + 2, 2, 2, Steel);
            rect(x + 28, y + 28, 1, 1, Steel);
        }
    for (int i = 0; i < 2; ++i) {
        Ink a = i ? Red : Teal, b = i ? Rose : Ice;
        int x = i ? 498 : 9;
        rect(x, 40, 5, 220, Steel);
        for (int j = 0; j < 5; ++j) {
            rect(x + 1, 46 + j * 44, 3, 30, a);
            rect(x + 2, 48 + j * 44, 1, 26, b);
        }
        for (int y : {34, 264}) {
            rect(12 + i * 248, y, 240, 2, Steel);
            for (int j = 0; j < 7; ++j)
                rect(21 + i * 248 + j * 33, y, 23, 1, a);
        }
        for (int j = 0; j < 3; ++j) {
            x = i ? 462 - 7 * j : 49 + 7 * j;
            int dx = i ? -5 : 5;
            line(x, 143, x + dx, 150, a);
            line(x, 157, x + dx, 150, a);
        }
    }
    for (int y = 39; y < 262; y += 8)
        rect(255, y, 2, 4, Steel);
    ring(256, 150, 34, Steel);
    ring(256, 150, 30, Grid);
    rect(249, 149, 15, 2, Steel);
    for (Box b : cover) {
        int x = b.x, y = b.y, w = b.w, h = b.h;
        rect(x + 2, y + 4, w + 2, h + 2, Black);
        rect(x, y, w, h, Steel);
        rect(x, y, w, 2, Mist);
        rect(x, y + 2, 2, h - 3, Rim);
        rect(x + 3, y + 4, w - 6, h - 8, Deck);
        rect(x + 4, y + 5, w - 8, h - 10, Grid);
        for (int j = 6; j < w - 8; j += 5)
            line(x + j, y + h - 7, x + j + 3, y + 6, Steel);
        rect(x + 3, y + h - 4, 8, 2, Gold);
        rect(x + w - 5, y + 3, 2, 2, White);
    }
}
static void actor(const Pilot &p, bool bot) {
    const auto pos = p.body.position;
    int x = int(pos.x), y = int(pos.y);
    Ink shade = bot ? Wine : Deep, mid = bot ? Red : Teal, light = bot ? Rose : Ice;
    if (!p.hp.is_positive()) {
        line(x - 6, y - 6, x + 6, y + 6, mid);
        line(x - 6, y + 6, x + 6, y - 6, mid);
        return;
    }
    auto d = vec2(p.aim.base_offset).normalize();
    const vec2 side{-d.y, d.x};
    if (p.flash > 0) {
        line(p.muzzle.x, p.muzzle.y, p.impact.x, p.impact.y, p.flash > 35 ? Gold : mid);
        disk(p.impact.x, p.impact.y, 2, White);
    }
    disk(x + 1, y + 3, 10, Black);
    for (int sign : {-1, 1}) {
        vec2 shoulder = pos + side * (7.f * sign);
        disk(shoulder.x, shoulder.y, 4, shade);
        disk(shoulder.x, shoulder.y - 1, 3, mid);
    }
    for (int i = 6; i <= 18; ++i) {
        auto a = pos + d * float(i);
        disk(a.x, a.y, 2, Black);
    }
    line(x, y, x + d.x * 17, y + d.y * 17, Mist);
    if (p.flash > 32)
        disk(x + d.x * 20, y + d.y * 20, 3, Gold);
    disk(x, y, 8, Black);
    disk(x, y, 7, mid);
    disk(x, y, 5, shade);
    auto v = pos + d * 3.f;
    line(v.x - side.x * 4, v.y - side.y * 4, v.x + side.x * 4, v.y + side.y * 4, White);
    ring(x, y, 13, p.hurt > 0 ? White : light);
    rect(x - 11, y - 18, 23, 3, Black);
    rect(x - 10, y - 17, int(p.hp.get_ratio() * 21), 1, light);
}
static void draw(const Range &g) {
    deck();
    label(12, 9, "HYPERSOMNIA", White, 2);
    label(155, 13, "S31", Teal);
    number(214, 9, g.ours, Ice, 2);
    rect(253, 15, 7, 2, Rim);
    number(275, 9, g.theirs, Rose, 2);
    number(342, 12, g.fps, White);
    label(363, 12, "FPS", Mist);
    rect(399, 3, 54, 26, Grid);
    label(412, 12, g.paused ? "VOLTAR" : "PAUSA", White);
    rect(458, 3, 48, 26, Wine);
    label(471, 12, "SAIR", White);
    // Direcional a esquerda. Alvo livre em toda a pista, mira assistida a direita.
    disk(49, 224, 32, Deck);
    ring(49, 224, 32, Rim);
    rect(26, 223, 47, 3, Steel);
    rect(48, 201, 3, 47, Steel);
    int sx = 49 + int(g.stick.x) * 14, sy = 224 + int(g.stick.y) * 14;
    disk(sx, sy, 13, Deep);
    ring(sx, sy, 13, Teal);
    disk(sx, sy, 6, Ice);
    disk(463, 224, 32, Wine);
    ring(463, 224, 32, g.shooting ? Gold : Red);
    ring(463, 219, 10, Rose);
    disk(463, 219, 3, White);
    rect(462, 205, 2, 6, White);
    rect(462, 227, 2, 6, White);
    label(452, 238, "TIRO", White);
    // O personagem continua visivel se cruzar os controles.
    actor(g.player, false);
    actor(g.bot, true);
    if (g.shooting)
        ring(g.target.x, g.target.y, 6, Gold);
    label(14, 282, "HP", Ice);
    number(33, 278, int(g.player.hp.get_value()), White, 2);
    for (int i = 0; i < 10; ++i)
        rect(76 + 7 * i, 280, 5, 10, g.player.hp.get_value() > i * 10 ? Teal : Grid);
    label(172, 282, "TREINO", Mist);
    label(225, 282, "01", Gold);
    if (g.player.reload.lasts(g.clk))
        label(315, 282, "RECARREGANDO", Gold);
    else
        for (int i = 0; i < 24; ++i)
            rect(302 + 5 * i, 280, 3, 10, i < g.player.ammo ? Gold : Grid);
    number(440, 278, g.player.ammo, White, 2);
    label(472, 282, "MUN", Mist);
    if (g.wait || g.paused || !g.started) {
        rect(151, 183, 210, 38, Black);
        rect(151, 183, 3, 38, Teal);
        if (g.paused)
            label(221, 195, "PAUSA", White, 2);
        else if (g.wait)
            label(215, 195, g.bot.hp.is_positive() ? "PONTO IA" : "PONTO SEU", Gold, 2);
        else {
            label(173, 190, "TOQUE NA PISTA PARA MIRAR", White);
            label(173, 206, "OU SEGURE TIRO PARA INICIAR", Ice);
        }
    }
}
static int present(CelerScreen *out, const Range &g) {
    if (!out || out->w != W * 2 || out->h != H * 2 || (!out->put && (!out->px || out->stride < W * 2)))
        return 0;
    draw(g);
    uint16_t colors[sizeof palette / sizeof palette[0]];
    int k = 0;
    for (auto rgb : palette) {
        unsigned v = ((rgb >> 8) & 0xf800) | ((rgb >> 5) & 0x7e0) | ((rgb >> 3) & 31);
        colors[k++] = uint16_t((v >> 8) | (v << 8));
    }
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x)
            row[2 * x] = row[2 * x + 1] = colors[frame[y][x]];
        for (int j = 2 * y; j < 2 * y + 2; ++j) {
            if (out->put)
                out->put(out->putCtx, j, row);
            else
                std::copy_n(row, W * 2, out->px + j * out->stride);
        }
    }
    return 1;
}
} // namespace video
