#pragma once
static inline uint16_t floorSample(int x, int y) { return scene.ground[y][x]; }
#include "raster.hpp"
namespace rv_display {
static const Gear *gear;
static void soldier(const Character &a, int id, int ox, int oy, unsigned tick) {
    const int x = int(a.pos.x / 4) - ox, y = int(a.pos.y / 4) - oy;
    if (x < -36 || x > W + 36 || y < -36 || y > H + 36)
        return;
    const Ink color = team(id) ? Ice : Gold;
    if (!a.health.is_positive()) {
        line(x - 4, y - 4, x + 4, y + 4, color);
        line(x - 4, y + 4, x + 4, y - 4, color);
        return;
    }
    auto dir = vec2(a.aim.base_offset + a.aim.recoil.position).normalize();
    int pose = a.flash ? 5 + (3 - a.flash) : a.vel.length_sq() > 1600 ? (tick / 4) % 5 : 0;
    const auto &img = a.equipped ? gear->poses[a.equipped - 1][pose] : scene.sprites[team(id)][pose];
    int u = int(dir.x * 256), v = int(dir.y * 256);
    prepare(x - 32, y - 32, 65, 65);
    disk(x + 1, y + 3, 9, Black);
    for (int j = std::max(0, y - 32); j < std::min(H, y + 33); j++)
        for (int i = std::max(0, x - 32); i < std::min(W, x + 33); i++) {
            int dx = i - x, dy = j - y;
            int ix = Sw / 2 + ((dx * u + dy * v) >> 8), iy = Sh / 2 + ((dy * u - dx * v) >> 8);
            if (unsigned(ix) >= Sw || unsigned(iy) >= Sh)
                continue;
            auto c = img[iy][ix];
            if (c)
                frame[j][i] = a.hurt > 4 ? White : c;
        }
    if (a.flash) {
        int reach = a.equipped == 2 ? 27 : 24;
        int tx = x + dir.x * reach - dir.y * 5, ty = y + dir.y * reach + dir.x * 5;
        disk(tx, ty, a.flash + 1, Gold);
        disk(tx, ty, 2, White);
    }
    rect(x - 11, y - 18, 22, 4, Black);
    rect(x - 10, y - 17, int(20 * a.health.get_ratio()), 2, color);
    if (!id) {
        line(x - 3, y - 25, x, y - 22, White);
        line(x, y - 22, x + 3, y - 25, White);
        for (int sign : {-1, 1}) {
            rect(x + sign * 14, y - 2, 1, 5, White);
            rect(x - 2, y + sign * 14, 5, 1, White);
        }
    }
}
static void arsenal(const Character &a) {
    panel(22, 60, 468, 196);
    rect(26, 64, 460, 188, Black);
    rect(26, 64, 4, 26, Gold);
    label(40, 71, "ARSENAL", White, 2);
    label(295, 75, "TOQUE NA ARMA PARA EQUIPAR", Fog);
    for (int i = 0; i < WeaponCount; ++i) {
        const auto &w = weapons[i];
        int x = 36 + i * 150;
        bool selected = i == a.equipped;
        Ink accent = selected ? Gold : Ice;
        rect(x, 98, 140, 142, selected ? Gold : Steel);
        rect(x + 2, 100, 136, 138, selected ? 0x19a5 : 0x10e5);
        int length = 0;
        while (w.name[length])
            ++length;
        label(x + 71 - 6 * length, 109, w.name, accent, 2);
        for (int j = 0; j < IconH; j++)
            for (int k = 0; k < IconW; k++)
                if (auto pixel = gear->icons[i][j][k])
                    frame[133 + j][x + 12 + k] = pixel;
        rect(x + 12, 169, 116, 1, Steel);
        label(x + 12, 178, "DANO", Fog);
        number(x + 12, 190, int(w.damage + .5f), White, 2);
        label(x + 63, 178, "BALAS", Fog);
        number(x + 63, 190, a.slots[i].ammo, White, 2);
        line(x + 89, 203, x + 94, 190, Fog);
        number(x + 99, 190, w.magazine, White, 2);
        rect(x, 213, 140, 27, selected ? Gold : Steel);
        label(x + 47, 223, selected ? "EM USO" : "EQUIPAR", selected ? Black : White);
    }
}
static void drawObjects(const Match &m) {
    int ox = m.viewX(), oy = m.viewY();
    const auto &a = m.c.actors[0];

    for (auto &s : m.c.physics.shots)
        if (s.ticks) {
            auto p = pixels(*s.body) * .25f - vec2(ox, oy);
            auto old = p - vec2(s.body->GetLinearVelocity()) * .33f;
            line(p.x, p.y, old.x, old.y, team(s.owner - 1) ? Ice : Gold);
            disk(p.x, p.y, 1, White);
        }
    for (int i = Players - 1; i >= 0; --i)
        soldier(m.c.actors[i], i, ox, oy, m.c.clk.now.step);
    panel(0, 0, W, 26);
    panel(0, H - 26, W, 26);
    label(10, 6, "MINILAB", White, 2);
    label(109, 10, "2V2", Gold);
    number(207, 6, m.score[0], Gold, 2);
    label(232, 10, "ATE 5", White);
    number(279, 6, m.score[1], Ice, 2);
    if (m.fps) {
        number(459, 10, m.fps, White);
        label(476, 10, "FPS", Fog);
    }
    rect(396, 32, 56, 22, Steel);
    label(408, 40, m.paused || m.arsenal ? "VOLTAR" : "PAUSA", White);
    rect(458, 32, 48, 22, 0x6005);
    label(470, 40, "SAIR", White);
    // Radar com a mesma geometria de navegacao do mapa.
    panel(8, 32, 92, 52);
    for (int i = 0; i < Cells; i++) {
        int x = 10 + i % GridW, y = 34 + i / GridW;
        if (!scene.walkable[i])
            frame[y][x] = Steel;
    }
    for (int i = 0; i < Players; ++i) {
        auto &actor = m.c.actors[i];
        if (!actor.health.is_positive())
            continue;
        int idx = cell(actor.pos);
        disk(10 + idx % GridW, 34 + idx / GridW, i ? 2 : 3, !i ? White : team(i) ? Ice : Gold);
    }
    int dx = int(m.buttons & 3) - 1, dy = int((m.buttons >> 2) & 3) - 1;
    ring(52, 223, 36, Black);
    ring(52, 223, 35, White);
    ring(52, 223, 33, Steel);
    disk(52 + dx * 17, 223 + dy * 17, 12, Steel);
    ring(52 + dx * 17, 223 + dy * 17, 12, White);
    ring(460, 223, 35, Black);
    ring(460, 223, 34, Gold);
    ring(460, 223, 32, Gold);
    disk(460, 223, 18, m.buttons & 16 ? Red : Black);
    ring(460, 223, 10, Gold);
    disk(460, 223, 3, White);
    rect(459, 209, 2, 6, White);
    rect(459, 232, 2, 6, White);
    label(10, 284, "HP", White);
    number(30, 280, int(a.health.get_value()), White, 2);
    rect(70, 284, 82, 6, Black);
    rect(71, 285, int(a.health.get_ratio() * 80), 4, a.health.get_value() < 35 ? Red : Gold);
    rect(172, 277, 84, 20, Gold);
    label(197, 284, m.arsenal ? "FECHAR" : "ARMAS", Black);
    if (a.slot().reload.lasts(m.c.clk))
        label(315, 284, "RECARREGANDO", Gold);
    else
        label(323, 284, a.weapon().name, White);
    number(400, 280, a.slot().ammo, Gold, 2);
    rect(435, 277, 73, 20, Steel);
    label(443, 284, "RECARREGAR", White);
    if (m.arsenal)
        arsenal(a);
    else if (!m.started || m.paused || m.countdown || !a.health.is_positive()) {
        panel(123, 222, 266, 34);
        if (m.paused)
            label(228, 232, "PAUSA", White, 2);
        else if (!m.started) {
            label(148, 229, "MOVA NO DIRECIONAL OU TOQUE PARA MIRAR", White);
            label(168, 243, "SEGURE A MIRA PARA ATIRAR", Gold);
        } else if (m.countdown) {
            bool end = m.score[0] >= 5 || m.score[1] >= 5;
            label(178, 232,
                  m.winner < 0    ? "EMPATE"
                  : m.winner == 0 ? (end ? "VITORIA" : "PONTO ALIADO")
                                  : (end ? "DERROTA" : "PONTO RIVAL"),
                  m.winner == 1 ? Ice : Gold, 2);
        } else
            label(160, 236, "AGUARDE A PROXIMA RODADA", White);
    }
}
static void draw(const Match &m) {
    layer = {{}, m.viewX(), m.viewY()};
    drawObjects(m);
}
static int present(CelerScreen *out, const Match &m) {
    if (!out || out->w != W * 2 || out->h != H * 2 || (!out->put && (!out->px || out->stride < W * 2)))
        return 0;
    // A imagem direta persiste somente ate uma intervencao do compositor.
    const bool direct = (out->flags & 1) && out->px && out->stride >= 2 * W && !(out->stride & 1) &&
                        !(uintptr_t(out->px) & 3);
    const bool reuse =
        direct && !(out->flags & 2) && panelCache.px == out->px && panelCache.stride == out->stride;
    // Distinguir a espera inicial do fim da rodada evita manter o placar da partida anterior.
    const unsigned idle =
        (!m.started ? 1u : 0u) | (m.paused ? 2u : 0u) | (m.arsenal ? 4u : 0u) | (m.countdown ? 8u : 0u);
    const unsigned controls = m.buttons & 31u;
    if (reuse && idle && idle == panelCache.idle && panelCache.equipped == m.c.actors[0].equipped &&
        panelCache.tick == m.c.clk.now.step && controls == panelCache.buttons && m.fps == panelCache.fps)
        return 1;
    draw(m);
    if (direct) {
        bool all = !reuse || panelCache.last.x != layer.x || panelCache.last.y != layer.y;
        // Cada nucleo escreve linhas disjuntas. O quadro e as mascaras sao
        // imutaveis ate joinFrame. A task auxiliar pode estar indisponivel.
        VideoTask job{out->px, out->stride, all};
        if (videoIO.forkFrame && videoIO.forkFrame(videoIO.ctx, secondHalf, &job)) {
            expand(out->px, out->stride, all, 0, H / 2);
            videoIO.joinFrame(videoIO.ctx);
        } else
            expand(out->px, out->stride, all, 0, H);
        panelCache = {out->px,  out->stride, layer, m.c.clk.now.step,
                      controls, m.fps,       idle,  m.c.actors[0].equipped};
    } else {
        fallback(out);
    }
    return 1;
}
} // namespace rv_display
