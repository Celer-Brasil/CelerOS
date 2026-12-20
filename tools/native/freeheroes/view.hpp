// Um quadro RGB565 na PSRAM, compartilhado pelos caminhos CPU e DMA.
using Color = uint16_t;
static Color frame[600][1024];
static constexpr Color rgb(int c) {
    return __builtin_bswap16(((c >> 8) & 0xf800) | ((c >> 5) & 0x7e0) | ((c >> 3) & 31));
}
constexpr Color navy = rgb(0x101e2c), ink = rgb(0x081422), panel = rgb(0x203949), gold = rgb(0xffcf78),
                bronze = rgb(0xb88746), light = rgb(0xfff3dc), muted = rgb(0xabc2ca), blue = rgb(0x61dbff),
                red = rgb(0xff8b70), mint = rgb(0x80ffe5);
static Color mix(Color a, Color b, unsigned alpha) {
    auto spread = [](Color c) {
        unsigned v = __builtin_bswap16(c);
        return (v | (v << 16)) & 0x07e0f81f;
    };
    unsigned t = (alpha + 4) >> 3;
    unsigned v = ((spread(a) * (32 - t) + spread(b) * t) >> 5) & 0x07e0f81f;
    return __builtin_bswap16(v | (v >> 16));
}
static void panorama(bool city) {
    auto p = background;
    int top = city ? 0 : 64, h = city ? 600 : 440;
    for (int y = 0; y < h; y += 4)
        for (int x = 0; x < 1024; x += 4, p += 8) {
            Color a = p[0] | p[1] << 8, b = p[2] | p[3] << 8;
            Color colors[4] = {a, mix(a, b, 85), mix(a, b, 170), b};
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++)
                    frame[top + y + j][x + i] = colors[(p[4 + j] >> (2 * i)) & 3];
        }
}
static void pixel(int x, int y, Color c, int a = 255) {
    if (unsigned(x) < 1024 && unsigned(y) < 600) {
        auto &p = frame[y][x];
        p = a >= 252 ? c : mix(p, c, a);
    }
}
static void rect(int x, int y, int w, int h, Color c, int a = 255) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            pixel(i, j, c, a);
}
static void box(int x, int y, int w, int h, Color c, Color edge) {
    for (int j = 0; j < h; j++) {
        int d = std::min(j, h - 1 - j), cut = std::max(0, 6 - d);
        rect(x + cut, y + j, w - 2 * cut, 1, edge);
        if (d >= 2)
            rect(x + cut + 2, y + j, w - 2 * cut - 4, 1, c);
    }
}
static void diamond(int x, int y, int r, Color c) {
    for (int j = -r; j <= r; j++) {
        int k = r - absval(j);
        rect(x - k, y + j, 2 * k + 1, 1, c);
    }
}
static int text(int x, int y, const char *s, Color color = light, int f = 0, bool measure = false) {
    while (*s) {
        int c = (uint8_t)*s++;
        if (c >= 192 && *s)
            c = (c & 31) * 64 + (*s++ & 63);
        if (c < 32 || c > 255)
            continue;
        auto &g = fonts[f][c - 32];
        if (!measure) {
            const uint8_t *p = atlas + g.offset;
            for (int j = 0; j < g.h; j++)
                for (int i = 0; i < g.w; i++) {
                    int k = j * g.w + i;
                    pixel(x + g.left + i, y - g.top + j, color, ((p[k / 2] >> ((k & 1) * 4)) & 15) * 17);
                }
        }
        x += g.advance;
    }
    return x;
}
static void center(int x, int y, const char *s, Color c = light, int f = 0) {
    text(x - text(0, 0, s, c, f, true) / 2, y, s, c, f);
}
static int number(int x, int y, int v, Color c = light, int f = 0) {
    char buf[12];
    char *p = buf + 11;
    *p = 0;
    do {
        *--p = char('0' + v % 10);
        v /= 10;
    } while (v);
    return text(x, y, p, c, f);
}
static void sprite(int n, int x, int y, int size) {
    auto p = atlas + spritesOffset + n * (768 + 80 * 80);
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) {
            auto s = p + 3 * p[768 + (j * 80 / size) * 80 + i * 80 / size];
            if (s[2])
                pixel(x + i - size / 2, y + j - size / 2, s[0] | s[1] << 8, s[2]);
        }
}
static void button(int x, int y, int w, const char *label, bool main = false, bool disabled = false) {
    box(x, y + 3, w, 62, ink, ink);
    box(x, y, w, 62, main ? rgb(0x13615f) : panel, disabled ? panel : main ? gold : rgb(0x63808a));
    center(x + w / 2, y + 39, label, disabled ? rgb(0x77909a) : main ? gold : light, 1);
}
static void hex(Pos p, Color fill, int a, Color border, int line, int opacity) {
    int x = cx(p), y = cy(p);
    for (int j = -35; j <= 35; j++) {
        int k = std::min(38, (35 - absval(j)) * 39 / 18);
        int l = std::min(38 - line, (35 - line - absval(j)) * 39 / 18);
        if (l < 0)
            rect(x - k, y + j, 2 * k + 1, 1, border, opacity);
        else {
            if (a)
                rect(x - l, y + j, 2 * l + 1, 1, fill, a);
            rect(x - k, y + j, k - l, 1, border, opacity);
            rect(x + l + 1, y + j, k - l, 1, border, opacity);
        }
    }
}
static void terrain() {
    auto &g = game;
    panorama(false);
    int active = g.current();
    auto &s = g.all[active];
    for (int i = 0; i < cells; i++) {
        Pos p{i % width, i / width};
        if (g.rocks[i]) {
            hex(p, ink, 155, bronze, 2, 220);
            for (int k = -1; k <= 1; k++) {
                int x = cx(p) + 18 * k, y = cy(p) + k * 6;
                for (int j = -12; j < 12; j++) {
                    int w = 14 - absval(j) / 2;
                    rect(x - w, y + j, w * 2, 1, j < -6 ? rgb(0xabb6ae) : rgb(0x576471));
                    rect(x + 3, y + j, w - 3, 1, rgb(0x324352));
                }
            }
            continue;
        }
        int d = g.finder.distanceTo(p);
        if (g.phase == Ready && d > 0 && d <= s.unit.speed)
            hex(p, rgb(0x007a92), 113, mint, 1, 160);
        else
            hex(p, ink, 32, light, 1, 66);
    }
    if (g.phase == Ready) {
        hex(s.pos, gold, 86, gold, 3, 255);
        for (int i = armySize; i < stacks; i++)
            if (g.all[i].count && g.approach(i).target >= 0)
                hex(g.all[i].pos, rgb(0xbd2823), 115, red, 2, 255);
    }
    if (g.finder.isValid(g.plan.dest)) {
        Pos p = g.plan.dest;
        if (g.selected != p)
            hex(g.selected, rgb(0xe14525), 140, gold, 3, 255);
        hex(p, gold, 130, gold, 3, 255);
        while (g.finder.distanceTo(p) > 0) {
            auto next = g.finder.previous(p);
            diamond(cx(p), cy(p), 6, ink);
            diamond(cx(p), cy(p), 4, gold);
            diamond((cx(p) + cx(next)) / 2, (cy(p) + cy(next)) / 2, 3, gold);
            p = next;
        }
    }
}
static void army() {
    auto &g = game;
    int xs[stacks] = {}, ys[stacks] = {};
    for (int row = 0; row < height; row++)
        for (int n = 0; n < stacks; n++) {
            auto &s = g.all[n];
            if (!s.count || s.pos.y != row)
                continue;
            int x = cx(s.pos), y = cy(s.pos);
            bool active = n == g.current();
            if (active && g.phase == Walk && g.timer > 0) {
                Pos a = g.finder.fromStartTo(g.plan.dest,
                                             g.finder.distanceTo(g.plan.dest) - (g.timer + 99) / 100);
                Pos b = g.finder.fromStartTo(g.plan.dest, g.finder.distanceTo(a) + 1);
                int t = 100 - (g.timer - 1) % 100;
                x = cx(a) + (cx(b) - cx(a)) * t / 100;
                y = cy(a) + (cy(b) - cy(a)) * t / 100 - std::min(t, 100 - t) / 7;
            }
            if (active && g.phase == Attack) {
                int dx = cx(g.selected) - x, dy = cy(g.selected) - y, t = 240 - g.timer;
                if (g.plan.ranged) {
                    int px = x + dx * t / 240, py = y + dy * t / 240 - 16;
                    diamond(px, py, 7, gold);
                    diamond(px, py, 4, light);
                } else {
                    x += dx * std::min(t, 240 - t) / 320;
                    y += dy * std::min(t, 240 - t) / 320;
                }
            }
            for (int j = -8; j <= 8; j++) {
                int w = 32 - j * j / 2;
                rect(x - w, y + 12 + j, 2 * w, 1, ink, 120);
            }
            sprite(g.portrait[n], x, y - 17, 76);
            xs[n] = x;
            ys[n] = y;
        }
    // Contadores ficam acima dos sprites mesmo quando duas fileiras se encostam.
    for (int n = 0; n < stacks; n++) {
        const auto &s = g.all[n];
        if (!s.count)
            continue;
        bool active = n == g.current();
        int x = xs[n], y = ys[n];
        Color edge = active ? gold : n < armySize ? blue : red;
        box(x - 18, y + 9, 36, 24, n < armySize ? rgb(0x113958) : rgb(0x692525), edge);
        number(x - (s.count >= 10 ? 10 : 5), y + 27, s.count);
        if (active && g.phase == Ready) {
            for (int j = 0; j < 10; j++)
                rect(x - 10 + j, y - 71 + j, 21 - 2 * j, 1, gold);
        }
    }
    if (g.phase == Hit || g.phase == Counter) {
        bool counter = g.phase == Counter;
        Pos p = counter ? g.plan.dest : g.selected;
        int x = cx(p), y = cy(p) - 57;
        box(x - 42, y - 21, 84, 32, ink, red);
        number(text(x - 24, y + 2, "-", red, 1), y + 2, counter ? g.response : g.damage, light, 1);
    }
}
static void hud() {
    auto &g = game;
    int i = g.current();
    auto &s = g.all[i];
    rect(0, 0, 1024, 64, navy);
    rect(0, 62, 1024, 2, bronze);
    if (g.phase == Ready)
        box(9, 6, 207, 51, panel, bronze);
    diamond(33, 31, 18, gold);
    diamond(33, 31, 14, panel);
    diamond(33, 31, 7, gold);
    text(63, 39, g.phase == Ready ? "Ver tropas" : "FreeHeroes", gold, 1);
    rect(239, 13, 1, 36, bronze);
    text(262, 38, "RODADA", muted);
    number(350, 40, g.round, light, 1);
    for (int j = 0; j < g.queueSize; j++) {
        int n = g.roundQueue[j], x = 433 + j * 61;
        box(x, 6, 51, 50, n < armySize ? rgb(0x173953) : rgb(0x53252b),
            !j             ? gold
            : n < armySize ? blue
                           : red);
        sprite(g.portrait[n], x + 25, 31, 44);
    }
    center(912, 38,
           g.winner       ? "FIM"
           : i < armySize ? "SUA VEZ"
                          : "VEZ DO RIVAL",
           i < armySize ? blue : red, 1);
    rect(0, 502, 1024, 98, navy);
    rect(0, 502, 1024, 2, bronze);
    // A borda superior direita pertence ao gesto da barra do CelerOS.
    box(944, 518, 64, 62, panel, bronze);
    rect(967, 538, 6, 22, gold);
    rect(979, 538, 6, 22, gold);
    box(16, 514, 74, 74, panel, gold);
    sprite(g.portrait[i], 53, 551, 68);
    text(99, 539, s.unit.name, gold, 1);
    if (!adv.freeBattle) {
        int right = text(215, 538, "Magia ", mint);
        number(right, 538, adv.mana, blue);
    }
    int x = number(105, 570, s.effectiveHealth());
    text(x + 4, 570, "PV", muted);
    x = number(x + 46, 570, s.unit.speed);
    text(x + 4, 570, "passos", muted);
    rect(318, 518, 1, 65, rgb(0x465665));
    bool pending = g.finder.isValid(g.plan.dest);
    if (g.phase == Ready) {
        if (pending) {
            int target = g.plan.target;
            if (target >= 0) {
                x = text(340, 539, g.all[target].unit.name, red, 1);
                text(number(x + 16, 539, g.all[target].effectiveHealth()), 539, " PV", muted);
                x = text(340, 569, "Dano  ", muted);
                x = number(x, 569, g.fullDamageEstimate(i, target, g.plan.ranged, Roll::Min));
                x = number(text(x, 569, " a "), 569,
                           g.fullDamageEstimate(i, target, g.plan.ranged, Roll::Max));
                text(x + 12, 569,
                     g.plan.ranged               ? "Disparo"
                     : g.canRetaliate(i, target) ? "Pode reagir"
                                                 : "Sem reação",
                     muted);
            } else {
                text(340, 539, g.inspect < 0 ? "Mover tropa" : "Avançar até o alvo", mint, 1);
                text(340, 569, "Toque de novo para confirmar", muted);
            }
        } else if (g.inspect >= 0) {
            auto &u = g.all[g.inspect];
            text(340, 539, u.unit.name, blue, 1);
            x = number(text(340, 569, "Ataque  ", muted), 569, u.unit.attack);
            number(text(x + 20, 569, "Defesa  ", muted), 569, u.unit.defense + u.roundState.guardBonus);
        } else {
            text(340, 539, "Escolha um alvo", light, 1);
            text(340, 569, "Toque numa casa ou num rival", muted);
        }
        button(624, 518, 144, pending ? "Cancelar" : "Esperar", false, !pending && s.roundState.waited);
        button(780, 518, 150, pending ? (g.plan.target >= 0 ? "Atacar" : "Mover") : "Defender", true);
    } else {
        text(340, 558,
             g.phase == Counter ? "Contra-ataque"
             : g.phase == Think ? "Turno do rival"
             : g.phase == Walk  ? "Em movimento"
             : g.phase == Over  ? "Fim da batalha"
                                : "Ataque",
             gold, 1);
    }
}
static void modal() {
    auto &g = game;
    bool over = g.phase == Over;
    rect(0, 0, 1024, 600, ink, 146);
    box(212, 122, 600, 356, navy, bronze);
    center(512, 169, over ? (g.winner == 1 ? "Vitória" : "Derrota") : "Vale da Aurora", gold, 2);
    center(512, 207, adv.freeBattle ? arenas[g.scenario] : names[adv.target], mint);
    if (over) {
        center(512, 272, g.winner == 1 ? "O campo é seu!" : "O rival venceu.", light, 1);
        number(text(435, 320, "Rodadas  ", muted, 1), 320, g.round, gold, 1);
    } else {
        center(512, 251, "Derrote as três tropas vermelhas.", light, 1);
        center(512, 288, "Toque no alvo para prever a ação e de novo para agir.", muted);
        center(512, 318, "Esperar adia sua vez. Defender protege até a nova rodada.", muted);
        center(512, 348, "Um inimigo ao lado impede o disparo.", muted);
    }
    if (!adv.freeBattle) {
        button(256, 382, 160,
               over ? (g.winner == 1 ? (adv.target == last ? "Fim" : "Heroína") : "Cidade") : "Recuar");
        button(432, 382, 160, "Reiniciar");
        button(608, 382, 160, over ? "Mapa" : "Continuar", true);
        return;
    }
    button(256, 382, 160, "Menu");
    button(432, 382, 160, "Reiniciar");
    button(608, 382, 160, over ? "Próxima" : "Continuar", true);
}
static void roster() {
    rect(0, 0, 1024, 600, ink, 210);
    center(267, 62, "Exército de Aurora", blue, 2);
    center(757, 62, "Exército rival", red, 2);
    for (int i = 0; i < stacks; i++) {
        auto &s = game.all[i];
        auto &u = s.unit;
        int x = 35 + i / 3 * 484, y = 89 + i % 3 * 138;
        box(x, y, 467, 126, navy, s.count ? (i < 3 ? blue : red) : panel);
        sprite(game.portrait[i], x + 60, y + 63, 96);
        int r = text(x + 121, y + 35, u.name, light, 1);
        if (s.count) {
            r = number(r + 18, y + 35, s.effectiveHealth(), mint);
            text(r + 4, y + 35, "PV", mint);
            if (u.shots)
                number(text(x + 357, y + 35, "Tiros ", muted), y + 35, s.shots);
        } else
            text(r + 20, y + 35, "Eliminada", red);
        number(text(x + 121, y + 68, "ATQ ", muted), y + 68, u.attack);
        number(text(x + 214, y + 68, "DEF ", muted), y + 68, u.defense + s.roundState.guardBonus);
        number(text(x + 315, y + 68, "Passos ", muted), y + 68, u.speed);
        text(x + 121, y + 102, perks[u.trait], u.trait == Normal ? muted : gold);
    }
    button(390, 514, 244, "Voltar à batalha", true);
}
#include "world.hpp"
static void draw(CelerScreen *out) {
    if (adv.page == Combat || adv.page == Book || adv.page == Roster) {
        terrain();
        army();
        hud();
        if (game.menu || game.phase == Over)
            modal();
        if (adv.page == Roster)
            roster();
        if (adv.page == Book)
            book();
    } else
        world();
    if (adv.error) {
        rect(0, 0, 1024, 32, ink);
        center(512, 23, "Erro ao gravar no SD. Tente salvar pelo menu.", red);
    }
    for (int y = 0; y < 600; y++) {
        if (out->put)
            out->put(out->putCtx, y, frame[y]);
        else
            memcpy(out->px + y * out->stride, frame[y], 2048);
    }
}
