#pragma once
/** Compositor isometrico em RGB565. Terreno gerado so na troca de mapa. */
using C = uint16_t;
// O terreno usa poucas cores. Indices de um byte liberam espaco para
// guardar o fundo e montar o quadro completo sem outro bloco de PSRAM.
static uint8_t terrainPixels[H][W];
static C colors[256];
alignas(4) static C cache[417][1024];
static C (*frame)[1024];
static constexpr C rgb(unsigned a) {
    return __builtin_bswap16(((a >> 8) & 0xf800) | ((a >> 5) & 0x7e0) | ((a >> 3) & 31));
}
constexpr C ink = rgb(0x101e29), bg = rgb(0x142c39), edge = rgb(0x44606a), tile = rgb(0x233f4a),
            milk = rgb(0xfff6db), sun = rgb(0xffc662), soft = rgb(0xb4d2d4), aqua = rgb(0x56efcb),
            rust = rgb(0xd95240), teal = rgb(0x106e73), shadow = rgb(0x0a151e);

static void mapPaint() {
    sceneDirty = true;
    // Durante a geracao ainda nao ha fundo valido. Reutilize o inicio
    // do cache para a tabela temporaria RGB565 -> indice.
    auto index = reinterpret_cast<uint8_t *>(cache);
    memset(index, 0, 65536);
    unsigned colorCount = 0;
    static C sand[Count];
    for (int i = 0; i < Count; i++) {
        int n = 0;
        for (auto a : aoe::neighs(land, N, N, col(i), row(i), TileType::water))
            n += (a == TileType::water);
        sand[i] = n;
    }
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            unsigned h = noise(y * W + x + g.map * 777);
            int i = inverse(x, y);
            int rough = (noise((x / 5) + (y / 3) * W) % 4);
            int j = inverse(x + rough - 1, y + ((h >> 10) & 1));
            if (j < 0)
                j = i;
            C color;
            if (i >= 0 && bridges[i]) {
                color = y % 4 == 0 ? rgb(0x7a4d34) : (h & 3) ? rgb(0xca8241) : rgb(0xe5a951);
            } else if (j < 0 || water(j)) {
                bool bank = j >= 0 && sand[j] < 8;
                bool ripple = (noise(y * 223 + x / 9) % 47 == 0);
                color = bank     ? (ripple ? rgb(0xacebc9) : rgb(0x32a8a7))
                        : ripple ? rgb(0x439fb0)
                        : rough  ? rgb(0x227e9a)
                                 : rgb(0x24849c);
                int shore = inverse(x, y - 3);
                if (shore >= 0 && !water(shore) && !bridges[shore])
                    color = rgb(0xf1efba);
            } else {
                int z = mag(y - 306 + (int)(noise(x / 28) % 7));
                bool road = z < 6 + rough ||
                            (mag(x - wx(home) - 2 * (y - wy(home))) < 10 + rough && mag(y - wy(home)) < 44);
                if (road || sand[j] >= 3) {
                    color = sand[j] >= 3 ? rgb(0xe9c77d) : rgb(0xc59b5a);
                    if (h % 11 == 0)
                        color = sand[j] >= 3 ? rgb(0xffdd99) : rgb(0xd9b36b);
                    if (h % 29 == 0)
                        color = rgb(0xaf8548);
                } else {
                    static const C grass[] = {rgb(0x82a547), rgb(0x8bad4c), rgb(0x89aa49),
                                              rgb(0x7fa048), rgb(0x84a747), rgb(0x91ae4b)};
                    static const C moss[] = {rgb(0x538e61), rgb(0x5a9663), rgb(0x599765),
                                             rgb(0x528a5a), rgb(0x4f8d57), rgb(0x659e5e)};
                    static const C copper[] = {rgb(0xb56c36), rgb(0xba7540), rgb(0xc07a46),
                                               rgb(0xbc7246), rgb(0xbb753e), rgb(0xad663a)};
                    auto palette = g.map == 0 ? grass : g.map == 1 ? moss : copper;
                    color = palette[rough == 1 ? (h >> 7) % 6 : Terrain::tile_img(land[j])];
                    if (h % 21 == 0)
                        color = g.map == 2 ? rgb(0xe5a857) : rgb(0xb6c75b);
                    if (h % 33 == 0)
                        color = g.map == 2 ? rgb(0x955032) : rgb(0x6a963c);
                    if (h % 359 == 0)
                        color = rgb(0xffed94);
                    if (h % 641 == 0)
                        color = rgb(0xff9956);
                }
            }
            if (!index[color] && colorCount < 255) {
                colors[++colorCount] = color;
                index[color] = colorCount;
            }
            terrainPixels[y][x] = index[color];
        }
}
// Um bit por bloco de 32 x 16. Na PSRAM o buffer privado preserva o quadro
// anterior. So a area do mapa precisa ser restaurada antes de redesenhar.
static uint32_t damage[30];
static bool track;
static int clipTop = 0, clipBottom = 600;
static void mark(int x, int y, int w, int h) {
    if (!track || y >= 480 || y + h <= 63 || x >= 1024 || x + w <= 0 || w <= 0 || h <= 0)
        return;
    unsigned left = max2(x, 0) / 32, right = min2(x + w - 1, 1023) / 32;
    uint32_t mask = (~0u << left) & (~0u >> (31 - right));
    for (int i = max2(y, 63) / 16; i <= min2(y + h - 1, 479) / 16; i++)
        damage[i] |= mask;
}
static void dot(int x, int y, C c) {
    if ((unsigned)x < 1024 && y >= clipTop && y < clipBottom)
        frame[y][x] = c;
}
static void rect(int x, int y, int w, int h, C c) {
    int a = max2(x, 0), b = min2(x + w, 1024);
    if (a >= b)
        return;
    mark(x, y, w, h);
    using Pair = uint32_t __attribute__((may_alias));
    for (int j = max2(y, clipTop); j < min2(y + h, clipBottom); j++) {
        int i = a;
        if (i & 1)
            frame[j][i++] = c;
        auto pairs = (Pair *)frame[j];
        for (; i + 1 < b; i += 2)
            pairs[i / 2] = c * 65537u;
        if (i < b)
            frame[j][i] = c;
    }
}
static void line(int x, int y, int u, int v, C c) {
    mark(min2(x, u), min2(y, v), mag(u - x) + 1, mag(v - y) + 1);
    int dx = mag(u - x), dy = -mag(v - y), a = x < u ? 1 : -1, b = y < v ? 1 : -1, err = dx + dy;
    for (;;) {
        dot(x, y, c);
        if (x == u && y == v)
            break;
        int e = err * 2;
        if (e >= dy) {
            err += dy;
            x += a;
        }
        if (e <= dx) {
            err += dx;
            y += b;
        }
    }
}
static void ellipse(int x, int y, int w, int h, C c, bool ring = false) {
    int a = w;
    for (int b = 0; b <= h; b++) {
        int prev = a;
        while (a && sq(a) * sq(h) + sq(b) * sq(w) > sq(w) * sq(h))
            a--;
        for (int s = -1; s <= 1; s += 2) {
            if (ring) {
                rect(x - prev - 1, y + s * b, prev - a + 3, 1, c);
                rect(x + a - 1, y + s * b, prev - a + 3, 1, c);
            } else
                rect(x - a, y + s * b, 2 * a + 1, 1, c);
        }
    }
}
static void plate(int x, int y, int w, int h, C c, int r = 7) {
    rect(x + r, y, w - 2 * r, h, c);
    for (int i = 0; i < r; i++) {
        int d = r - i;
        d = (d * d + r - 1) / (2 * r);
        rect(x + i, y + d, 1, h - 2 * d, c);
        rect(x + w - i - 1, y + d, 1, h - 2 * d, c);
    }
}
static void panel(int x, int y, int w, int h, C fill = tile, C rim = edge) {
    plate(x, y + 3, w, h, shadow);
    plate(x, y, w, h, rim);
    plate(x + 2, y + 2, w - 4, h - 4, fill, 6);
}
static void icon(int artId, int x, int y, int w, int h, bool flip = false) {
    const Sprite &s = art[artId];
    x -= w / 2;
    y -= h;
    if (x + w <= 0 || x >= 1024 || y + h <= 0 || y >= 600 || w <= 0 || h <= 0)
        return;
    mark(x, y, w, h);
    int dx = (s.w << 16) / w, dy = (s.h << 16) / h;
    for (int j = max2(0, clipTop - y); j < min2(h, clipBottom - y); j++) {
        const C *row = s.p + ((dy * j) >> 16) * s.w;
        for (int i = max2(0, -x); i < min2(w, 1024 - x); i++) {
            int u = (dx * i) >> 16;
            C c = row[flip ? s.w - 1 - u : u];
            if (c)
                frame[y + j][x + i] = __builtin_bswap16(c);
        }
    }
}
static const unsigned *glyph(const char *&s, int font) {
    int i = (unsigned char)*s++;
    if (i == 194 || i == 195) {
        int k = (unsigned char)*s++;
        i = (i == 195 ? 192 : 128) + (k & 63);
    }
    i = i >= 160 ? i - 64 : i - 32;
    if ((unsigned)i >= 192)
        i = 0;
    return font == 26 ? glyph26[i] : font == 20 ? glyph20[i] : glyph16[i];
}
static int width(const char *s, int f) {
    int n = 0;
    while (*s)
        n += glyph(s, f)[0];
    return n;
}
static void text(int x, int y, const char *s, C c = milk, int f = 20, bool center = true) {
    if (center)
        x -= width(s, f) / 2;
    y -= f / 2;
    while (*s) {
        auto m = glyph(s, f);
        mark(x, y, 32, 32);
        for (int j = 1; j <= 32; j++) {
            unsigned bits = m[j];
            while (bits) {
                int i = __builtin_ctz(bits);
                dot(x + i, y + j - 1, c);
                bits &= bits - 1;
            }
        }
        x += m[0];
    }
}
static const char *num(int n) {
    static char buf[12];
    char *s = buf + 11;
    *s = 0;
    n = max2(n, 0);
    do {
        *--s = '0' + n % 10;
        n /= 10;
    } while (n);
    return s;
}
static void diamond(int x, int y, int w, C c) {
    for (int j = 0; j < 3; j++) {
        line(x - w, y + j, x, y - w / 2 + j, c);
        line(x, y - w / 2 + j, x + w, y + j, c);
        line(x - w, y + j, x, y + w / 2 + j, c);
        line(x, y + w / 2 + j, x + w, y + j, c);
    }
}
static void meter(int x, int y, int w, int hp, int total, C color) {
    rect(x, y, w, 7, ink);
    rect(x + 1, y + 1, (w - 2) * bound(hp, 0, total) / total, 5, color);
}
static void drawEntity(int i) {
    Object &o = g.obj[i];
    int k = o.type, z = g.zoom, x = px(o, false), y = px(o, true);
    int w = art[k].w * z, h = art[k].h * z;
    if (x < -w / 2 || x >= 1024 + w / 2 || y < 54 || y - h > 480)
        return;
    int r = w * 2 / 5;
    ellipse(x + 3 * z, y - 2 * z, r, max2(3, r / 4), resource(k) ? rgb(0x577437) : rgb(0x616530));
    if (o.sel) {
        ellipse(x, y - 2 * z, r + 5, max2(6, r / 4) + 3, ink, true);
        ellipse(x, y - 2 * z, r + 5, max2(6, r / 4) + 2, aqua, true);
        ellipse(x, y - 2 * z, r + 5, max2(6, r / 4) + 1, milk, true);
    }
    int lift = o.next >= 0 && o.progress >= 40 && o.progress < 80 ? z : 0;
    if (unit(i) && o.cool > 8)
        lift += z * 2;
    bool flip = unit(i) && ((o.next >= 0 && wx(o.next) < wx(o.at)) || (o.next < 0 && enemy(i)));
    if (o.remaining && i >= People)
        h /= 2;
    icon(k, x, y - lift, w, h, flip);
    if (k == MILL && !o.remaining) {
        const int vec[] = {0, 6, 11, 15, 16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6};
        int u = x + 5 * z, v = y - 35 * z;
        for (int j = 0; j < 4; j++) {
            int a = (j * 4 + g.tick / 2) % 16, b = (a + 4) % 16;
            int dx = vec[a] * z, dy = vec[b] * z;
            line(u, v, u + dx, v + dy, ink);
            for (int k = -2; k <= 2; k++) {
                int xx = u + dy * k / 16, yy = v - dx * k / 16;
                line(xx + dx / 3, yy + dy / 3, xx + dx, yy + dy, k == 2 ? ink : milk);
            }
        }
        rect(u - 2 * z, v - 2 * z, z * 4, z * 4, rust);
    }
    if (k == CLINIC && !o.remaining) {
        int u = x + 12 * z, v = y - h - (g.tick % 20);
        rect(u - 7, v, 16, 3, aqua);
        rect(u, v - 7, 3, 16, aqua);
    }
    if (k == PORT && g.town.tier) {
        for (int j = 0; j < g.town.tier; j++) {
            int u = x + (j ? 38 : -38) * z;
            rect(u, y - 69 * z, 2, 24 * z, ink);
            rect(u + 2, y - 69 * z, 11 * z, 7 * z, sun);
            rect(u + 2, y - 67 * z, 7 * z, 3 * z, teal);
        }
    }
    if ((o.sel || enemy(i) || o.hp < health(k)) && !resource(k)) {
        int a = unit(i) ? max2(24, 16 * z) : max2(42, w / 2);
        meter(x - a / 2, y - h - 11, a, o.hp, health(k), enemy(i) ? rust : aqua);
        if (o.remaining)
            meter(x - a / 2, y - h - 19, a, (i ? workTime(k) : trainingTime(o.training)) - o.remaining,
                  i ? workTime(k) : trainingTime(o.training), sun);
    }
    if (unit(i) && o.job == Gather && o.cool > 10 && live(o.target)) {
        int id = g.obj[o.target].type;
        icon(id <= TREE2 ? WOOD : id, x + 8 * z, y - h - 10 - (18 - o.cool) * 2, 22, 18);
    }
    if ((k == TOWER || k == WATCH || k == BALLISTA || k == ARCHER) && o.cool > 4 &&
        (k != BALLISTA || o.cool <= 11)) {
        int j = k == TOWER ? victim(i, 6) : k == WATCH ? victim(i, 4) : o.target;
        if (live(j) && enemy(j) != enemy(i)) {
            int a = px(g.obj[j], false), b = px(g.obj[j], true) - 10 * z;
            int n = 11 - o.cool;
            line(x + (a - x) * (n - 1) / 7, y - h / 2 + (b - y + h / 2) * (n - 1) / 7, x + (a - x) * n / 7,
                 y - h / 2 + (b - y + h / 2) * n / 7, sun);
        }
    }
}
static void baseLayer() {
    int z = g.zoom;
    for (int y = 60; y < 484;) {
        int b = bound(g.camY + (y - 280) / z, 0, H - 1), n = min2(z, 484 - y);
        C *dst = frame[y];
        int start = g.camX - 512 / z;
        if (z == 2 && start >= 0 && start + 512 <= W) {
            // Dois pixels por escrita na escala padrao.
            using Pair = uint32_t __attribute__((may_alias));
            auto pairs = (Pair *)dst;
            for (int i = 0; i < 512; i++)
                pairs[i] = colors[terrainPixels[b][start + i]] * 65537u;
        } else if (z == 1 && start >= 0 && start + 1024 <= W) {
            for (int i = 0; i < 1024; i++)
                dst[i] = colors[terrainPixels[b][start + i]];
        } else
            for (int x = 0; x < 1024; x += z) {
                C c = colors[terrainPixels[b][bound(start++, 0, W - 1)]];
                for (int i = 0; i < z && x + i < 1024; i++)
                    dst[x + i] = c;
            }
        for (int j = 1; j < n; j++)
            memcpy(frame[y + j], dst, 2048);
        y += n;
    }

    static int list[Limit], head[H];
    memset(head, -1, sizeof(head));
    for (int i = Limit - 1; i >= People; --i)
        if (live(i) && resource(g.obj[i].type)) {
            int a = bound(wy(g.obj[i].at), 0, H - 1);
            list[i] = head[a];
            head[a] = i;
        }
    for (int j = 0; j < H; j++)
        for (int i = head[j]; i >= 0; i = list[i])
            drawEntity(i);
}
static void archipelago() {
    int z = g.zoom, y = islandY(), boatY = 280 + (SailY - g.camY) * z;
    if (y - 92 * z > 480 || boatY + 8 * z < 63)
        return;
    const auto &f = g.sea;
    for (int i = 0; i < 3; i++) {
        int x = islandX(i);
        if (x < -60 * z || x > 1024 + 60 * z)
            continue;
        icon(COVE + i, x, y, 101 * z, 80 * z);
        if (visited(i)) {
            diamond(x, y + 5 * z, 7 * z, aqua);
        } else if (y > 120 && y < 435) {
            panel(x - 40, y + 2, 80, 29, ink, sun);
            text(x, y + 15, "Explorar", milk, 16);
        }
    }
    int x = 512 + (shipX() - g.camX) * z;
    int dir = berth(f.destination) < shipX() ? -1 : 1;
    if (f.destination) {
        int end = islandX(f.destination - 1);
        for (int u = x + dir * 40 * z; (end - u) * dir > 6; u += dir * 12 * z)
            rect(u, boatY, 4 * z, z, sun);
        for (int i = 0; i < 9; i++) {
            int a = (g.tick * 2 + i * 8) % 65;
            rect(x - dir * (a + 22) * z, boatY - z * 4 + (i % 3) * z * 3, 6 * z, z, a < 35 ? milk : aqua);
        }
    }
    int bob = ((g.tick / 4) % 3 - 1) * z;
    icon(SAIL, x, boatY + bob, 66 * z, 59 * z, f.destination && dir < 0);
}
static void gunEffect() {
    int age = g.tick - burstTick;
    if (age < 0 || age >= 10)
        return;
    int x = sx(blast), y = sy(blast), z = g.zoom;
    ellipse(x, y, (age + 2) * 6 * z, (age + 2) * 3 * z, age < 4 ? milk : sun, true);
    for (int i = 0; i < 14; i++) {
        unsigned seed = noise(i + 23);
        int a = x + (int(seed % 19) - 9) * age * z, b = y + (int((seed >> 8) % 9) - 7) * age * z;
        rect(a, b, 6, 6, i % 3 == 0 ? milk : i % 3 == 1 ? sun : rust);
    }
}

static void scene() {
    archipelago();
    int z = g.zoom;
    int q = crossing(), cx = sx(q), cy = sy(q);
    bool showCart = page != Target && cx > 102 && cx < 840 && cy >= 130 && cy < 430;
    if (showCart)
        diamond(cx, cy, 30 * z, control() < 0 ? rust : sun);
    if (placing) {
        for (int c = 0; c < Count; c++) {
            int x = sx(c), y = sy(c);
            if (x > 26 && x < 913 && y > 93 && y < 465 && canBuild(c))
                diamond(x, y, 4 * z, aqua);
        }
    }
    if (ping > 0)
        diamond(sx(spark), sy(spark), 12 + ping * 2, milk);
    // Ordena pelo pe do sprite, inclusive entre duas celulas da caminhada.
    static int orderByY[Limit], depth[Limit];
    int n = 0;
    for (int i = 0; i < Limit; i++)
        if (live(i) && !resource(g.obj[i].type)) {
            int y = px(g.obj[i], true), j = n++;
            while (j > 0 && depth[j - 1] > y) {
                depth[j] = depth[j - 1];
                orderByY[j] = orderByY[j - 1];
                --j;
            }
            depth[j] = y;
            orderByY[j] = i;
        }
    for (int j = 0; j < n; j++)
        drawEntity(orderByY[j]);
    gunEffect();
    if (showCart) {
        int y = max2(72, cy - 75 * z - 32);
        int offset = g.town.escort * 90 / EscortTime - 45;
        icon(CART, cx + z * offset, cy + 22 * z, 24 * z, 20 * z);
        panel(cx - 85, y, 170, 40, bg, control() < 0 ? rust : sun);
        text(cx - 21, y + 17, control() < 0 ? "Em disputa" : "Comboio", milk, 16);
        text(cx + 49, y + 17, num((EscortTime - g.town.escort + 9) / 10), sun, 16);
        text(cx + 65, y + 17, "s", sun, 16);
        meter(cx - 78, y + 30, 156, g.town.escort, EscortTime, sun);
    }
    for (auto &hit : impacts) {
        int age = g.tick - hit.tick;
        if (!hit.damage || age < 0 || age >= 7)
            continue;
        int x = sx(hit.cell), y = sy(hit.cell) - z * 25 - 4 * age;
        for (int sign = -1; sign <= 1; sign += 2) {
            rect(x + sign * (12 + 2 * age), y + age * 3, 4, 4, sun);
            rect(x + sign * (7 + age), y + age * 5, 3, 3, milk);
        }
        text(x + 1, y + 1, num(hit.damage), ink, 16);
        text(x, y, num(hit.damage), sun, 16);
    }
    if (placing && ghost >= 0) {
        int x = sx(ghost), y = sy(ghost);
        icon(placing, x, y, art[placing].w * z, art[placing].h * z);
        diamond(x, y, 22 * z, canBuild(ghost) ? aqua : rust);
    }
    if (t.mode == 3) {
        int x = min2(t.x, t.x0), y = min2(t.y, t.y0), w = mag(t.x - t.x0), h = mag(t.y - t.y0);
        rect(x, y, w, 2, aqua);
        rect(x, y + h, w, 2, aqua);
        rect(x, y, 2, h, aqua);
        rect(x + w, y, 2, h, aqua);
    }
}
static void minimap() {
    panel(6, 484, 208, 110, bg, sun);
    for (int j = 0; j < 100; j++)
        for (int x = 0; x < 200; x++) {
            int px = x * W / 200, py = j * H / 100, c = inverse(px, py);
            frame[489 + j][10 + x] = c < 0 || water(c) ? rgb(0x276981) : bridges[c] ? sun : rgb(0x779b4b);
        }
    for (int i = Limit - 1; i >= 0; i--)
        if (live(i)) {
            auto &o = g.obj[i];
            int r = i < 2 ? 4 : unit(i) ? 2 : 1;
            rect(10 + wx(o.at) * 200 / W - r, 489 + wy(o.at) * 100 / H - r, r * 2 + 1, r * 2 + 1,
                 enemy(i)           ? rgb(0xff4746)
                 : resource(o.type) ? rgb(0x305a34)
                                    : aqua);
        }
    for (int i = 0; i < 3; i++)
        diamond(10 + routes[i].x * 200 / W, 489 + 530 * 100 / H, 6, visited(i) ? aqua : sun);
    rect(8 + shipX() * 200 / W, 489 + SailY * 100 / H, 6, 3, milk);
    diamond(10 + wx(crossing()) * 200 / W, 489 + wy(crossing()) * 100 / H, 8, sun);
    int x = 10 + g.camX * 200 / W, y = 489 + g.camY * 100 / H, w = 79 / g.zoom, h = 33 / g.zoom;
    int a = max2(10, x - w), b = min2(209, x + w), c = max2(489, y - h), d = min2(588, y + h);
    rect(a, c, b - a, 1, milk);
    rect(a, d, b - a, 1, milk);
    rect(a, c, 1, d - c, milk);
    rect(b, c, 1, d - c, milk);
}
static const char *isles[] = {"Baía do Sol", "Dois Estreitos", "Costa Rubra"};
static void action(int slot, const char *label, int sprite, int cost = 0) {
    int x = 423 + slot * 115;
    bool ok = !cost || g.bank.can_afford(price(sprite));
    panel(x, 492, 108, 94, ok ? tile : bg, ok ? edge : ink);
    if (sprite >= 0) {
        int w = art[sprite].w * 38 / art[sprite].h;
        icon(sprite, x + 54, 535, w, 38);
    }
    text(x + 54, sprite < 0 ? 538 : 548, label, ok ? milk : soft, 16);
    if (cost) {
        int xx = x + 8;
        Resources r = price(sprite);
        int amounts[] = {r.wood, r.food, r.gold, r.stone}, ids[] = {WOOD, FOOD, GOLD, STONE};
        for (int i = 0; i < 4; i++)
            if (amounts[i]) {
                icon(ids[i], xx + 9, 580, 19, 15);
                text(xx + 21, 571, num(amounts[i]), ok ? sun : rust, 16, false);
                xx += 47;
            }
    }
}
static void chart() {
    auto &f = g.sea;
    panel(77, 68, 870, 470, ink, sun);
    icon(SAIL, 134, 133, 65, 58);
    text(182, 101, "Carta náutica", milk, 26, false);
    text(403, 103, isles[g.map], sun, 20, false);
    text(776, 103, "Tempo em pausa", soft, 16);
    panel(876, 79, 56, 48, tile);
    text(904, 102, "X");
    for (int i = 0; i < 3; i++) {
        int x = 240 + i * 272;
        bool active = selectedIsland == i;
        const Route &r = routes[i];
        panel(x - 131, 143, 262, 231, active ? rgb(0x14516a) : bg, active ? sun : edge);
        for (int j = 0; j < 48; j++) {
            unsigned h = noise(i * 71 + j);
            int u = x - 115 + h % 216, v = 161 + (h >> 8) % 118;
            rect(u, v, 6 + (h >> 16) % 10, 2, active ? rgb(0x29778a) : tile);
        }
        icon(COVE + i, x, 284, 166, 132);
        text(x, 307, r.name, active ? sun : milk, 20);
        text(x, 345,
             visited(i)               ? "Aliada"
             : f.destination == i + 1 ? "Em viagem"
             : i && !g.town.tier      ? "Requer Porto"
             : i == 0                 ? "14 segundos"
             : i == 1                 ? "21 segundos"
                                      : "26 segundos",
             visited(i) ? aqua : soft, 16);
    }
    const Route &r = routes[selectedIsland];
    bool final = f.visited == 7;
    panel(111, 403, 215, 61, tile, edge);
    text(218, 432, "Ver ilha");
    bool moving = f.destination || f.defense;
    int wood = final ? fleetCost.wood : r.wood, food = final ? 0 : r.food;
    if (moving) {
        int remain = f.defense ? f.defense : f.remaining;
        int total = f.defense ? FinalTime : routes[f.destination - 1].ticks;
        text(473, 415, f.defense ? "Defesa do farol" : routes[f.destination - 1].name, milk, 20);
        text(596, 415, num((remain + 9) / 10), sun, 20);
        text(618, 415, "s", sun, 16);
        meter(370, 444, 265, total - remain, total, aqua);
    } else if (visited(selectedIsland) && !final)
        text(493, 431, "Ilha conquistada", aqua, 20);
    else {
        if (wood) {
            icon(WOOD, 423, 450, 44, 34);
            text(477, 430, num(wood), g.bank.wood >= wood ? milk : sun);
        }
        icon(final ? GOLD : FOOD, wood ? 553 : 465, 450, 44, 34);
        text(wood ? 605 : 518, 430, num(final ? fleetCost.gold : food));
    }
    bool ready = moving || final || (!visited(selectedIsland) && (!selectedIsland || g.town.tier));
    panel(672, 403, 240, 61, ready ? teal : tile, ready ? aqua : edge);
    text(792, 432,
         f.defense                 ? "Ver farol"
         : f.destination           ? "Seguir navio"
         : final                   ? "Armar frota"
         : visited(selectedIsland) ? "Aliada"
         : ready                   ? "Zarpar"
                                   : "Requer Porto",
         ready ? milk : soft);
    text(512, 497,
         notify  ? msg
         : final ? "Arme a frota e proteja o farol por 75 s para vencer."
                 : r.reward,
         notify ? sun : milk, 20);
}
static void aimOverlay() {
    int n = hitsAt(aim);
    int x = sx(aim), y = sy(aim);
    diamond(x, y, 90 * g.zoom, n ? sun : rust);
    rect(x - 14, y, 28, 3, milk);
    rect(x, y - 14, 3, 28, milk);
    for (int i = 2; i < People; i++)
        if (inShot(i, aim))
            diamond(sx(g.obj[i].at), sy(g.obj[i].at), 14 * g.zoom, rust);
    panel(222, 77, 580, 44, ink, sun);
    text(512, 98, "Arraste a mira e confirme. Aliados estão seguros.", milk, 16);
    rect(0, 480, 1024, 120, ink);
    rect(0, 480, 1024, 2, sun);
    icon(CANNON, 76, 571, 84, 68);
    text(148, 522, "Bateria costeira", milk, 20, false);
    text(148, 553, "Alvos", soft, 16, false);
    text(222, 553, num(n), sun);
    panel(360, 501, 282, 78, n ? rgb(0x82372b) : tile, n ? sun : edge);
    text(501, 538, "Disparar", n ? milk : soft, 26);
    panel(670, 501, 303, 78, tile);
    text(821, 538, "Cancelar", milk, 26);
}
static void seaControls() {
    auto &f = g.sea;
    panel(12, 215, 147, 59, bg, f.destination || f.defense ? sun : edge);
    icon(SAIL, 38, 261, 43, 38);
    text(104, 233, "Carta", milk, 16);
    if (f.destination || f.defense) {
        int t = f.defense ? FinalTime : routes[f.destination - 1].ticks;
        meter(69, 252, 73, t - (f.defense ? f.defense : f.remaining), t, sun);
    } else {
        text(70, 254, num(discovered()), sun, 16);
        text(90, 254, "/3", soft, 16);
        text(120, 254, "ilhas", soft, 16);
    }
    if (visited(2)) {
        panel(12, 284, 147, 59, f.cooldown ? bg : teal, f.cooldown ? edge : aqua);
        icon(CANNON, 38, 329, 45, 37);
        text(104, 302, "Canhão", milk, 16);
        if (f.cooldown) {
            text(99, 323, num((f.cooldown + 9) / 10), sun, 16);
            text(119, 323, "s", soft, 16);
        } else
            text(104, 323, "Mirar", sun, 16);
    }
    if (f.defense && speed) {
        panel(358, 76, 308, 47, ink, sun);
        text(483, 96, "Defenda o farol", milk, 20);
        text(598, 96, num((f.defense + 9) / 10), sun, 20);
        text(620, 96, "s", soft, 16);
    }
}

static void council() {
    panel(122, 70, 780, 461, ink, sun);
    icon(PORT, 173, 129, 49, 48);
    text(217, 105, "Conselho", milk, 26, false);
    text(365, 106, tierName(), sun, 20, false);
    text(703, 105, "Tempo em pausa", soft, 16);
    panel(829, 80, 59, 48, tile, edge);
    text(858, 103, "X");
    const char *sections[] = {"Obras", "Avanços", "Comércio"};
    for (int i = 0; i < 3; i++) {
        int x = 141 + 248 * i;
        panel(x, 140, 244, 54, tab == i ? teal : tile, tab == i ? aqua : edge);
        text(x + 122, 166, sections[i], tab == i ? milk : soft);
    }
    for (int i = 0; i < 4; i++) {
        Offer o = offer(i);
        int x = 142 + 372 * (i % 2), y = 209 + 126 * (i / 2);
        bool done = researched(o.icon), locked = o.requiresTier > g.town.tier;
        bool ok = g.bank.can_afford(o.cost) && !locked && !done;
        panel(x, y, 365, 116, ok ? tile : bg, done ? aqua : ok ? edge : rgb(0x35444b));
        int w = art[o.icon].w, h = art[o.icon].h;
        int div = max2(w, h);
        icon(o.icon, x + 49, y + 57 + h * 39 / div, w * 78 / div, h * 78 / div);
        text(x + 96, y + 25, o.name, ok ? milk : soft, 20, false);
        text(x + 96, y + 54, o.detail, soft, 16, false);
        if (done || locked)
            text(x + 96, y + 87, done ? "Concluído" : "Requer Porto", done ? aqua : sun, 16, false);
        else {
            int values[] = {o.cost.wood, o.cost.food, o.cost.gold, o.cost.stone};
            int money[] = {g.bank.wood, g.bank.food, g.bank.gold, g.bank.stone};
            int ids[] = {WOOD, FOOD, GOLD, STONE}, xx = x + 112;
            for (int j = 0; j < 4; j++)
                if (values[j]) {
                    icon(ids[j], xx, y + 101, 32, 25);
                    text(xx + 22, y + 86, num(values[j]), money[j] < values[j] ? rgb(0xff967e) : sun, 20,
                         false);
                    xx += 90;
                }
            text(x + 336, y + 85, ">", ok ? aqua : edge, 26);
        }
    }
    text(512, 490,
         notify     ? msg
         : tab == 0 ? "Escolha a obra. Um colono livre vai cuidar da construção."
         : tab == 1 ? "Avanços duram até o fim desta expedição."
                    : "Toque para trocar os recursos pelo preço indicado.",
         notify ? sun : soft, 16);
}
static void shortcuts() {
    seaControls();
    panel(12, 76, 147, 58, teal, aqua);
    icon(PORT, 39, 124, 40, 40);
    text(106, 95, "Conselho", milk, 16);
    text(106, 116, tierName(), sun, 16);
    int status = control();
    panel(12, 144, 147, 62, bg, status < 0 ? rust : status ? aqua : sun);
    icon(CART, 38, 185, 40, 34);
    text(64, 163, "Ponte", milk, 16, false);
    text(120, 163, num(g.town.dispatches), sun, 16);
    text(137, 163, "/3", sun, 16);
    meter(25, 189, 120, g.town.escort, EscortTime, status < 0 ? rust : sun);
    panel(942, 361, 65, 57, speed ? bg : teal, speed ? edge : aqua);
    text(974, 388, !speed ? "Voltar" : speed == 2 ? "2x" : "1x", speed ? sun : milk, speed ? 26 : 16);
    if (!speed) {
        panel(327, 73, 370, 42, teal, aqua);
        text(512, 93, "Pausa tática   /   Dê suas ordens", milk, 16);
    }
    if (queued()) {
        panel(10, 412, 227, 58, bg, sun);
        for (int i = 0; i < queued(); i++) {
            int id = i ? g.town.queue[i - 1] : g.obj[0].training;
            icon(id, 32 + 32 * i, 452, 29, 33);
        }
        int total = trainingTime(g.obj[0].training);
        meter(18, 456, 156, total - g.obj[0].remaining, total, aqua);
        panel(181, 417, 50, 44, tile);
        text(206, 438, "X");
    }
}

static void headerBar() {
    rect(0, 0, 1024, 63, ink);
    rect(0, 61, 1024, 2, sun);
    icon(TOWER, 29, 55, 22, 48);
    text(88, 29, "FARÓIS", sun, 26);
    int ids[] = {WOOD, FOOD, GOLD, STONE, WORKER};
    int cap, n = population(cap), values[] = {g.bank.wood, g.bank.food, g.bank.gold, g.bank.stone, n};
    for (int i = 0; i < 5; i++) {
        int x = 155 + i * 111;
        rect(x - 6, 13, 1, 36, edge);
        icon(ids[i], x + 20, 48, i == 4 ? 29 : 38, i == 4 ? 37 : 30);
        text(x + 45, 29, num(values[i]), milk, 20, false);
        if (i == 4) {
            text(x + 69, 29, "/", soft, 16, false);
            text(x + 78, 29, num(cap), soft, 16, false);
        }
    }
    bool danger = localThreat() >= 0;
    panel(738, 7, 179, 45, danger ? rgb(0x982f25) : rgb(0x492d31), danger ? sun : rgb(0xa8543e));
    icon(RAIDER, 761, 47, 27, 34);
    if (danger) {
        text(844, 20, "VILA EM RISCO", milk, 16);
        meter(786, 36, 118, g.obj[0].hp, health(PORT), sun);
    } else {
        text(822, 29, "INVASÃO", milk, 16);
        text(887, 29, num((g.bell + 9) / 10), sun, 20);
        text(907, 32, "s", sun, 16);
    }
    panel(934, 6, 78, 47);
    for (int a = 0; a < 2; a++)
        rect(960 + a * 16, 18, 9, 22, milk);
}
static void hints();
static void mapButtons() {
    if (!page)
        shortcuts();
    if (!page)
        for (int i = 0; i < 4; i++) {
            int y = 117 + 68 * i;
            panel(942, y - 29, 65, 57, i == 3 ? rgb(0x6f3230) : bg, i == 3 ? rust : edge);
            if (i < 2) {
                rect(961, y - 3, 27, 5, milk);
                if (!i)
                    rect(972, y - 14, 5, 27, milk);
            } else
                icon(i == 2 ? PORT : CITADEL, 974, y + 22, 46, 46);
        }
    hints();
}
static void lowerBar() {
    rect(0, 480, 1024, 120, ink);
    rect(0, 480, 1024, 2, sun);
    minimap();
    Object &o = g.obj[focus];
    int count = 0;
    for (auto &a : g.obj)
        count += a.hp > 0 && a.sel;
    const char *names[] = {"Farol", "Torre", "Bastião", "Vigia", "Casa", "Colono", "Guarda", "Arqueiro"};
    const char *jobs[] = {"Aguardando", "Em marcha", "Coletando", "Em combate", "Construindo", "Avançando"};
    if (count > 1) {
        text(236, 509, "Grupo", milk, 20, false);
        text(357, 509, num(count), aqua, 20, false);
    } else
        text(236, 509,
             o.type == BALLISTA ? "Balista"
             : o.type == MILL   ? "Moinho"
             : o.type == CLINIC ? "Enfermaria"
                                : names[o.type],
             milk, 20, false);
    text(236, 536,
         o.remaining        ? (focus ? "Em obras" : "Treinando")
         : o.type == MILL   ? "+6 alimentos / 3 s"
         : o.type == CLINIC ? "Cura por perto"
         : focus            ? jobs[o.job]
                            : "Recrutamento",
         soft, 16, false);
    meter(236, 562, 153, o.hp, health(o.type), aqua);
    if (placing) {
        action(0, "Confirmar", -1);
        action(1, "Sugerir", placing, 1);
        action(2, "Cancelar", -1);
    } else if (focus == 0) {
        action(0, "Colono", WORKER, 1);
        action(1, "Guarda", GUARD, 1);
        action(2, "Arqueiro", ARCHER, 1);
    } else if (o.type == WORKER) {
        action(0, "Casa +4", HOUSE, 1);
        action(1, "Torre", TOWER, 1);
        action(2, "Parar", -1);
    } else if (unit(focus)) {
        action(0, "Atacar", CITADEL);
        action(1, "Recuar", PORT);
        action(2, "Parar", -1);
    } else
        action(0, "Farol", PORT);
    for (int i = 0; i < 2; i++) {
        int x = 773 + i * 121;
        bool on = i ? soldier(o.type) : o.type == WORKER;
        panel(x, 492, 114, 94, on ? teal : bg, on ? aqua : edge);
        icon(i ? ARCHER : WORKER, x + 44, 548, 32, 39);
        icon(i ? GUARD : WORKER, x + 66, 550, 40, 47);
        text(x + 57, 567, i ? "Tropas" : "Colonos", milk, 16);
    }
}
static void hints() {
    const char *hint = notify       ? msg
                       : !g.started ? "Vença pelo farol, pela ponte ou pela frota."
                       : placing    ? "Escolha o local da obra"
                                    : "";
    if (*hint && !page) {
        int w = width(hint, 16) + 42;
        panel(512 - w / 2, 425, w, 37, bg, notify ? sun : edge);
        text(512, 443, hint, milk, 16);
    }
}
static void overlay() {
    if (page == Chart)
        return chart();
    if (page == Target)
        return aimOverlay();
    if (page == Council)
        return council();
    panel(214, 61, 596, 470, ink, sun);
    if (page == 2) {
        text(512, 102, "Guia da expedição", sun, 26);
        const char *help[] = {"Vença pelo farol, pela ponte ou pela frota.",
                              "Toque numa árvore, fruta ou mina para coletar.",
                              "No farol azul, recrute colonos, guardas e arqueiros.",
                              "Use o Conselho para construir, avançar e negociar.",
                              "Abra a Carta e explore as três ilhas para armar a frota.",
                              "Arraste o mapa. Use dois dedos para ampliar ou reduzir.",
                              "Segure e arraste para selecionar. Toque duplo agrupa.",
                              "Toque em 1x para acelerar e de novo para planejar."};
        for (int i = 0; i < 8; i++)
            text(512, 154 + i * 37, help[i], milk, 16);
        text(512, 482, "Toque para voltar", aqua, 20);
        return;
    }
    text(512, 105,
         g.won ? (g.won == 3   ? "Vitória naval!"
                  : g.won == 2 ? "Rota comercial segura!"
                  : g.won > 0  ? "Vitória na costa!"
                               : "Seu farol caiu")
               : "Expedição em pausa",
         sun, 26);
    panel(245, 144, 275, 55);
    text(382, 171, "Como jogar");
    panel(536, 144, 242, 55);
    text(657, 171, muted ? "Som desligado" : "Som ligado", aqua);
    if (!g.won) {
        panel(245, 217, 533, 59, teal, aqua);
        text(512, 246, "Continuar");
    } else {
        text(310, 242, "Tempo", soft, 16);
        text(369, 242, num(g.tick / 10), sun, 20);
        text(397, 242, "s", sun, 16);
        text(480, 242, "Abates", soft, 16);
        text(537, 242, num(g.town.defeated), sun, 20);
        text(650, 242, "Comboios", soft, 16);
        text(721, 242, num(g.town.dispatches), sun, 20);
    }
    panel(245, 291, 533, 59);
    text(512, 320, isles[pendingMap], sun);
    text(273, 320, "<", soft, 26);
    text(751, 320, ">", soft, 26);
    panel(245, 365, 533, 59);
    text(512, 393, flash ? "Toque de novo para substituir" : "Nova partida");
    panel(245, 438, 533, 59, rgb(0x582f32), rust);
    text(512, 467, g.won ? "Sair" : "Salvar e sair");
}
// Nunca montar as camadas no framebuffer em leitura pelo LCD. O painel
// recebe somente linhas finais, sem apagar menus ou unidades entre passes.
static bool composed;
static void presentRows(CelerScreen *out, int first = 0, int end = 600) {
    for (int y = first; y < end; y++) {
        if (out->put)
            out->put(out->putCtx, y, frame[y]);
        else
            memcpy(out->px + y * out->stride, frame[y], 2048);
    }
}
// Mantem as barras no quadro privado enquanto os dados visiveis nao mudam.
static bool updateBars() {
    static int prior[Limit + 20];
    int now[20] = {g.bank.wood,
                   g.bank.food,
                   g.bank.gold,
                   g.bank.stone,
                   (g.bell + 9) / 10,
                   g.camX,
                   g.camY,
                   g.zoom,
                   shipX(),
                   g.sea.visited,
                   g.obj[0].hp,
                   focus,
                   placing,
                   g.obj[focus].type,
                   g.obj[focus].hp,
                   g.obj[focus].job,
                   g.obj[focus].remaining > 0,
                   g.map,
                   page,
                   0};
    bool changed = page || !composed || memcmp(prior, now, sizeof(now));
    memcpy(prior, now, sizeof(now));
    for (int i = 0; i < Limit; i++) {
        auto &o = g.obj[i];
        int key = live(i) ? 1 + o.at + (o.type << 12) + ((o.sel != 0) << 18) + ((o.remaining > 0) << 19) : 0;
        if (prior[20 + i] != key) {
            prior[20 + i] = key;
            changed = true;
        }
    }
    return changed;
}
static void draw(CelerScreen *out) {
    static int lastX, lastY, lastZ;
    bool bars = updateBars() || sceneDirty;
    if (sceneDirty || g.camX != lastX || g.camY != lastY || g.zoom != lastZ) {
        baseLayer();
        memcpy(cache, frame[63], sizeof(cache));
        lastX = g.camX;
        lastY = g.camY;
        lastZ = g.zoom;
        sceneDirty = false;
    } else {
        for (int j = 3; j < 30; j++) {
            for (uint32_t m = damage[j]; m;) {
                int a = __builtin_ctz(m);
                uint32_t rest = ~m & (~0u << a);
                int b = rest ? __builtin_ctz(rest) : 32;
                for (int y = max2(63, j * 16); y < (j + 1) * 16; y++)
                    memcpy(frame[y] + 32 * a, cache[y - 63] + 32 * a, 64 * (b - a));
                m = b < 32 ? m & (~0u << b) : 0;
            }
        }
    }
    memset(damage, 0, sizeof(damage));
    track = true;
    clipTop = 63;
    clipBottom = 480;
    scene();
    mapButtons();
    clipTop = 0;
    clipBottom = 600;
    if (bars) {
        headerBar();
        lowerBar();
    }
    if (page)
        overlay();
    track = false;
    composed = true;
    if (!bars && (out->flags & 3) == 1)
        presentRows(out, 63, 480);
    else
        presentRows(out);
}
