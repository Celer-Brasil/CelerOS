#ifdef __riscv
#include <bits/c++config.h>
#undef _GLIBCXX_HOSTED
#define _GLIBCXX_HOSTED 1
extern "C" float sqrtf(float x) noexcept {
    float y;
    asm("fsqrt.s %0, %1" : "=f"(y) : "f"(x));
    return y;
}
#endif
#include <algorithm>
#include <cstdint>
#include <cmath>
#include "bridge.hpp"
#include "flash_frame.hpp"
#include "../../common/celer_io.h"
#include "../../common/celer_screen.h"
#define LZ4_STATIC_LINKING_ONLY
#include "lz4/lz4.h"
struct Slice {
    uint32_t offset, size;
};
#include "media.inc"
static constexpr const char *guns[] = {
#include "guns.inc"
};
static constexpr struct File {
    const char *name;
    unsigned size, hash, pcSeconds;
} maps[] = {
#include "levels.inc"
};
static int options;

#include "sight_mask.hpp"
constexpr int W = ViewW, H = ViewH;
static SightMask buffers[2];
static SightMask *mask = buffers;
static int maskX, maskY;
static uint16_t floorColors[2][256];
#include "terrain.hpp"
static uint16_t canvas[H][W];
#include "poses.hpp"
#include "audio.hpp"
struct Storage {
    PackedAtlas data;
    TerrainWindow window;
};
// Fora de Storage para a leitura compactada nao sobrescrever o banco.
struct Scratch {
    Storage level;
    mixer::Clip extra[mixer::ScratchClips];
};
// Durante a leitura a janela ainda esta vazia e serve de margem ao LZ4.
static_assert(sizeof(Storage) >= sizeof(PackedAtlas) + LZ4_DECOMPRESS_INPLACE_MARGIN(sizeof(PackedAtlas)));
static_assert(W <= TerrainWindow::Width - 15 && H <= TerrainWindow::Height - 15);
// O carregador reserva imagem e BSS primeiro. Deixe as poses nesse bloco
// para reduzir a segunda alocacao contigua apos partidas de dez jogadores.
static Sequence sequences[MaxBots + 4];
// Os primeiros 6 KiB da scratch recebem CelerIO e depois PCM (ate 60 ms).
constexpr unsigned AudioSpace = 6 * 1024;
// O alinhamento do alocador ainda consome espaco no maior bloco livre.
constexpr unsigned ScratchKB = (AudioSpace + sizeof(Scratch) + 1023) / 1024;
static_assert(AudioSpace >= 60 * 441 / 10 * sizeof(int16_t));
static_assert(ScratchKB == 874, "Conferir a reserva dos carregadores JS");
static Storage *storage;
static uint16_t cols[W];
static uint32_t rows[H];
// So a janela visivel precisa de indices. Como a escala e no minimo quatro,
// o resto avanca no maximo uma celula por pixel, sem divisao no laco.
template <int Period, int Stride, class T, size_t N>
static void mapAxis(T (&dest)[N], int origin, int scale) {
    int cell = (origin * 4 / scale) % Period;
    int remainder = origin * 4 % scale;
    for (auto &offset : dest) {
        offset = cell * Stride;
        remainder += 4;
        if (remainder >= scale) {
            remainder -= scale;
            if (++cell == Period)
                cell = 0;
        }
    }
}
static inline __attribute__((always_inline)) uint16_t floorSample(int x, int y) {
    // O raster ja recortou o bloco no painel. Um bit seleciona a paleta.
    const int k = x - maskX, j = y - maskY;
    const auto index = storage->window.pixels[rows[j] + cols[k]];
    const auto word = mask->bits[j][k >> 5];
    return floorColors[(word >> (k & 31)) & 1][index];
}
// O piso usa o mesmo indice nas duas paletas. No painel direto a cor
// ja vem duplicada e com a ordem dos bytes do controlador.
static uint32_t floorPairs[2][256];
template <class Pixel, class Put>
static inline __attribute__((always_inline)) void floorTile(int x, int y, const Pixel (&colors)[2][256],
                                                            Put put) {
    const auto *src = storage->window.pixels + rows[y];
    unsigned bits = (mask->bits[y][x >> 5] >> (x & 31)) & 65535;
    if (bits == 0 || bits == 65535) {
        const auto *palette = colors[bits & 1];
#pragma GCC unroll 4
        for (int i = x; i < x + 16; ++i)
            put(i, palette[src[cols[i]]]);
    } else {
        for (int i = x; i < x + 16; ++i, bits >>= 1)
            put(i, colors[bits & 1][src[cols[i]]]);
    }
}
#define HYPER_TILED_FLOOR
#include "../engine/raster.hpp"
#undef HYPER_TILED_FLOOR

struct HyperIO {
    CelerIO io;
    uint32_t tag;
    unsigned (*call)(void *, int, void *);
};
static HyperIO ext;
static muzzle::Snapshot state;
static bool hasGait, hasFeed, hasCamera, hasTest, hasBelt, hasRecall, hasWater, hasParticles, hasLights;
static bool gunGame() { return state.mode == GunFree || state.mode == GunTeams; }
static int stepCommand;
static bool ready, paused, aimOnly, showScores;
static int fps;
static unsigned updates;
static ActorView before[MaxBots];
static muzzle::Snapshot nextFrame, intermediate;
static int inFlight;
static bool secondStarted;

static bool dispatch() {
    nextFrame.result = Result::Playing;
    return ext.call(ext.io.ctx, stepCommand + 1, &nextFrame);
}

// Durante a copia dos pixels pela CPU0, a CPU1 pode calcular o segundo
// passo, mesmo sem som. O quadro visivel e as vozes so mudam em
// finishSteps, que consome os dois resultados em ordem.
static bool startRecovery() {
    if (inFlight != 2 || secondStarted)
        return true;
    if (!ext.call(ext.io.ctx, 4, nullptr))
        return false;
    intermediate = nextFrame;
    secondStarted = dispatch();
    return secondStarted;
}

#include "loader.hpp"
#include "bindings.hpp"
#include "menu.hpp"
#include "sight_draw.hpp"
#include "controls.hpp"
#include "shop.hpp"
#include "feed_draw.hpp"
#include "commands.hpp"
#include "effects.hpp"
#include "flash_draw.hpp"
#include "mobile_draw.hpp"
#include "world_draw.hpp"
#include "aquarium_draw.hpp"
#include "particles.hpp"
namespace rv_display {
static uint16_t footPixel(const gait::Pose &p, int dx, int dy) {
    if (!p.phase || p.phase >= gait::Frames || unsigned(dx + 13) > 26 || unsigned(dy + 13) > 26)
        return 0;
    int x = dx * 4 - p.x, y = dy * 4 - p.y;
    int u = gait::Width / 2 + ((x * p.ux + y * p.uy) >> 10);
    int v = gait::Height / 2 + ((y * p.ux - x * p.uy) >> 10);
    if (unsigned(u) >= gait::Width || unsigned(v) >= gait::Height)
        return 0;
    if (p.flags & gait::Pose::FlipX)
        u = gait::Width - 1 - u;
    if (p.flags & gait::Pose::FlipY)
        v = gait::Height - 1 - v;
    int base = (p.flags & gait::Pose::Strafe) ? gait::Frames - 1 : 0;
    return feet[base + p.phase - 1][v][u];
}
static void actor(unsigned i) {
    const auto &a = state.actor[i];
    int x = a.x / 4 - layer.x, y = a.y / 4 - layer.y;
    if (x < -36 || x > W + 36 || y < -36 || y > H + 36)
        return;
    unsigned subject = state.camera.index;
    bool enemy =
        state.sight.active && i != subject && (state.mode == GunFree || a.team != state.actor[subject].team);
    bool center = !enemy || mask->seen(x, y);
    if (!center && (a.hp <= 0 || !mask->intersects(x, y, 32)))
        return;
    auto color = state.mode == GunFree ? (i ? Red : Ice) : (a.team ? Ice : Gold);
    if (a.hp <= 0) {
        line(x - 5, y - 5, x + 5, y + 5, color);
        line(x - 5, y + 5, x + 5, y - 5, color);
        return;
    }
    const auto &old = before[i];
    bool second =
        a.offhand >= 0 && a.offhand == old.offhand && a.offAmmo < old.offAmmo && old.offAmmo - a.offAmmo < 5;
    bool firing = a.weapon == old.weapon && a.ammo < old.ammo && old.ammo - a.ammo < 5;
    const auto &step = state.steps[i];
    int pose =
        hasGait ? step.phase % gait::Frames : (a.x != old.x || a.y != old.y ? (state.tick / 3) % 5 : 0);
    if (firing || second)
        pose = 5 + state.tick % 3;
    int swing =
        a.swing >= 5 && a.swing < 20 && a.weapon >= 28 && a.weapon < 36 ? a.swing - 5 + 15 * a.team : -1;
    // O desenho dos personagens e sequencial, entao basta um quadro descompactado.
    static uint16_t swingPixels[Sh][Sw];
    static int cachedSwing = -1;
    if (swing >= 0 && cachedSwing != swing) {
        auto offset = swingOffsets[swing];
        int bytes = LZ4_decompress_safe(reinterpret_cast<const char *>(swingData + offset),
                                        reinterpret_cast<char *>(swingPixels),
                                        swingOffsets[swing + 1] - offset, sizeof swingPixels);
        cachedSwing = bytes == sizeof swingPixels ? swing : -1;
        swing = cachedSwing;
    }
    auto &img = swing >= 0 ? swingPixels : costumes[i].get(pose);
    int u = a.ux, v = a.uy;
    auto seq = costumes[i].sequence;
    int radius = swing < 0 && seq ? seq->radius[pose] : 32;
    prepare(x - radius, y - radius, 2 * radius + 1, 2 * radius + 1);
    if (!enemy)
        disk(x + 2, y + 3, 10, Black);
    for (int j = std::max(0, y - radius); j < std::min(H, y + radius + 1); ++j)
        for (int k = std::max(0, x - radius); k < std::min(W, x + radius + 1); ++k) {
            int dx = k - x, dy = j - y;
            int ix = Sw / 2 + ((dx * u + dy * v) >> 8), iy = Sh / 2 + ((dy * u - dx * v) >> 8);
            uint16_t pixel = unsigned(ix) < Sw && unsigned(iy) < Sh ? img[iy][ix] : 0;
            if (swing >= 0) {
                auto &h = grip[swing];
                int px = ix - Sw / 2 - h[0], py = iy - Sh / 2 - h[1];
                int gx = ((px * h[2] + py * h[3] + 128) >> 8) + 11;
                int gy = ((py * h[2] - px * h[3] + 128) >> 8) + 8;
                if (unsigned(gx) < 32 && unsigned(gy) < 16 && heldItems[a.weapon][gy][gx])
                    pixel = heldItems[a.weapon][gy][gx];
            }
            if (enemy && !mask->seen(k, j))
                continue;
            if (!pixel && step.phase)
                pixel = footPixel(step, dx, dy);
            if (enemy && !pixel && (dx - 2) * (dx - 2) + (dy - 3) * (dy - 3) <= 100)
                frame[j][k] = Black;
            if (pixel)
                frame[j][k] = a.hp < old.hp ? White : pixel;
        }
    if (!center)
        return;
    if (state.carrier == int(i) && a.team == state.actor[0].team)
        label(x - 2, y - 33, "B", Gold);
    if (firing || second) {
        int offset = a.offhand >= 0 ? (second ? -8 : 8) : -5;
        int mx = x + (22 * u - offset * v) / 256, my = y + (22 * v + offset * u) / 256;
        if (!enemy || mask->seen(mx, my))
            disk(mx, my, 3, Gold);
    }
    if (!state.camera.hideDetails || (state.mode != GunFree && a.team == state.actor[0].team)) {
        rect(x - 11, y - 23, 22, 4, Black);
        rect(x - 10, y - 22, std::clamp(a.hp / 5, 0, 20), 2, color);
    }
    if (a.protectedSpawn)
        ring(x, y, 20, Ice);
    if (i == subject) {
        ring(x, y, 17, White);
        if (state.camera.hideDetails)
            return;
        int mx = x + state.aimX / 4, my = y + state.aimY / 4;
        if (!state.aimX && !state.aimY) {
            mx = x + u / 6;
            my = y + v / 6;
        }
        ring(std::clamp(mx, 4, W - 5), std::clamp(my, 4, H - 5), 3, Gold);
    }
}
static int rx(int x) { return x * GridW / storage->data.level.width; }
static int ry(int y) { return y * GridH / storage->data.level.height; }
static bool reuseRadar(bool stable) {
    // A luz de qualquer ponto do mapa pode alterar o radar. A segunda mao
    // e o marcador da bomba compartilham blocos dele no modo de desarme.
    if (!stable || (!gunGame() && state.actor[0].offhand >= 0)) {
        hud.radar.valid = false;
        return false;
    }
    for (auto bits : changedLight)
        if (bits) {
            hud.radar.valid = false;
            return false;
        }
    int markers[MaxBots]{};
    for (unsigned i = 0; i < state.actors; ++i) {
        const auto &a = state.actor[i];
        if (a.hp > 0 && (i == 0 || (state.mode != GunFree && a.team == state.actor[0].team)))
            markers[i] = 1 + rx(a.x) + 256 * ry(a.y);
    }
    return hud.radar.reuseKeys(true, 0, 111, 56, 115, markers);
}
static void radar() {
    // A grade do painel serve apenas ao desenho. O Cosmos calcula a navegacao.
    panel(8, 59, 96, 56);
    prepare(12, 63, GridW, GridH);
    for (int y = 0; y < GridH; y++) {
        int j = radarY[y] - layer.y;
        for (int x = 0; x < GridW; x++) {
            int k = radarX[x] - layer.x;
            bool visible = unsigned(j) < H && unsigned(k) < W && ((mask->bits[j][k >> 5] >> (k & 31)) & 1);
            frame[y + 63][x + 12] = storage->data.walkable[y * GridW + x] ? (visible ? Fog : Steel) : Black;
        }
    }
    for (int n = 0; state.mode == Defusal && n < storage->data.level.nareas; n++) {
        auto &s = storage->data.level.areas[n];
        if (s.letter < 0)
            continue;
        char letter[] = {char('A' + s.letter), 0};
        label(10 + rx(s.x), 60 + ry(s.y), letter, Gold);
    }
    for (unsigned i = state.actors; i > 0; i--) {
        const auto &a = state.actor[i - 1];
        if (a.hp > 0 && (i == 1 || (state.mode != GunFree && a.team == state.actor[0].team)))
            disk(12 + rx(a.x), 63 + ry(a.y), i == 1 ? 2 : 1, i == 1 ? White : Ice);
    }
}
// A tarefa de video tem prioridade menor que a da simulacao. Cada nucleo
// assume uma faixa inteira por vez. Se a CPU1 ainda estiver ocupada com os
// bots, a CPU0 pode concluir todas as linhas sem deixar uma metade pendente.
struct Stripes {
    Ink *px;
    int stride;
    unsigned next;
    bool ok = true;
};
static void paintStripes(void *arg) {
    auto &job = *static_cast<Stripes *>(arg);
    constexpr unsigned rows = 3 * TileH;
    static_assert(H % rows == 0);
    for (;;) {
        auto y = __atomic_fetch_add(&job.next, rows, __ATOMIC_RELAXED);
        if (y >= H)
            break;
        expand(job.px, job.stride, true, y, y + rows);
    }
}
// A tarefa de video da CPU1 so recebe tempo depois da simulacao.
// Recolha o primeiro resultado ali, sem parar a copia feita pela CPU0.
static void recoverAndPaint(void *arg) {
    auto &job = *static_cast<Stripes *>(arg);
    job.ok = startRecovery();
    if (job.ok)
        paintStripes(arg);
}
static int flush(CelerScreen *out, bool parallel = true) {
    const bool direct = (out->flags & 1) && out->px && out->stride >= 2 * W && !(out->stride & 1) &&
                        !(uintptr_t(out->px) & 3);
    if (direct) {
        bool all = (out->flags & 2) || panelCache.px != out->px || panelCache.stride != out->stride ||
                   panelCache.last.x != layer.x || panelCache.last.y != layer.y;
        VideoTask job{out->px, out->stride, all};
        Stripes stripes{out->px, out->stride, 0};
        if (all && inFlight && videoIO.forkFrame && videoIO.joinFrame &&
            videoIO.forkFrame(videoIO.ctx, inFlight == 2 ? recoverAndPaint : paintStripes, &stripes)) {
            paintStripes(&stripes);
            videoIO.joinFrame(videoIO.ctx);
            if (!stripes.ok)
                return 0;
        } else if (!startRecovery())
            return 0;
        else if (parallel && videoIO.forkFrame && videoIO.joinFrame &&
                 videoIO.forkFrame(videoIO.ctx, secondHalf, &job)) {
            expand(out->px, out->stride, all, 0, H / 2);
            videoIO.joinFrame(videoIO.ctx);
        } else
            expand(out->px, out->stride, all, 0, H);
        panelCache.px = out->px;
        panelCache.stride = out->stride;
        panelCache.last = layer;
        for (int i = 0; i < Bands; ++i)
            panelCache.last.tiles[i] |= ControlCache::retained.tiles[i];
    } else {
        if (!startRecovery())
            return 0;
        fallback(out);
    }
    return 1;
}
// Ajuda de toque. O motor confirma alcance, setor de interacao e imobilidade.
static bool nearBomb() {
    if (state.bombX < 0 || state.bombY < 0)
        return false;
    int x = state.actor[0].x - state.bombX, y = state.actor[0].y - state.bombY;
    return x * x + y * y <= 100 * 100;
}
// As instrucoes de coleta, plantio e desarme ocupam a mesma faixa.
static int visibleKeys() {
    const auto &p = state.actor[0];
    if (paused || page || showScores || state.summary || p.hp <= 0 ||
        (state.pickup >= 0 && state.pickup < state.looseCount) ||
        (!state.gear.freeze && (p.weapon == BombId || (state.critical >= 0 && p.team && nearBomb()))))
        return 0;
    int n = std::max(0, barCount());
    // No PC a segunda tecla vazia escolhe a outra copia da mesma pilha.
    if (n < int(HotCount))
        for (int i = 0; i < n; ++i)
            if (stacked(i))
                return n + 1;
    return n;
}
static int keyWidth(int n) { return std::min(60, 300 / n); }
static unsigned barTouch(int x) {
    int n = visibleKeys();
    if (!n)
        return 0;
    int width = keyWidth(n), offset = x - (W - width * n) / 2;
    return offset < 0 || offset >= n * width ? 0 : 1 + offset / width;
}
static void drawBar(bool stable) {
    int n = visibleKeys();
    if (!n) {
        hud.bar.valid = false;
        return;
    }
    auto &g = state.gear;
    int width = keyWidth(n);
    int primary = hasBelt ? state.bar.primary : hotKey(g.equipped);
    int secondary = hasBelt ? state.bar.secondary : hotKey(g.secondary);
    int keys[HotCount]{};
    for (int key = 0; key < n; ++key) {
        int item = barItem(key);
        if (item < 0 || item >= 40) {
            keys[key] = -1;
            continue;
        }
        int copies = 0;
        if (hasBelt)
            copies = state.bar.buttons[key].copies;
        else if (item >= 28)
            for (int i = 0; i < g.count; ++i)
                copies += item == g.item[i];
        keys[key] = 1 + item + 64 * (key == primary) + 128 * (key == secondary) + 256 * copies +
                    65536 * (hasBelt && (state.bar.depleted & (1u << key)));
    }
    int start = (W - width * n) / 2;
    if (hud.bar.reuseKeys(stable, start, start + width * n - 1, 238, 261, keys))
        return;
    for (int key = 0; key < n; ++key) {
        int x = start + width * key;
        int item = barItem(key);
        if (item < 0 || item >= 40) {
            rect(x + 1, 238, width - 2, 24, Steel);
            number(x + 4, 246, (key + 1) % 10, Fog);
            int cx = x + (width + 8) / 2;
            rect(cx - 6, 249, 13, 3, Ice);
            rect(cx - 1, 244, 3, 13, Ice);
            continue;
        }
        Ink color = key == primary ? Gold : key == secondary ? Ice : Fog;
        if (keys[key] & 65536)
            color = Red;
        rect(x + 1, 238, width - 2, 24, Black);
        rect(x + 1, 238, width - 2, 2, color);
        if (key == secondary && key == primary)
            rect(x + 1, 260, width - 2, 2, Ice);
        number(x + 4, 246, (key + 1) % 10, color);
        int w = std::min(48, width - 12);
        const auto &picture = icons[item];
        if (w == 48)
            icon(x + 10, 242, item);
        else
            for (int j = 0; j < 18; ++j)
                for (int i = 0; i < w; ++i)
                    if (auto c = picture[j][i * 48 / w])
                        frame[242 + j][x + 10 + i] = c;
        int copies = (keys[key] >> 8) & 255;
        if (copies > 1) {
            int left = x + width - (copies > 99 ? 22 : copies > 9 ? 16 : 10);
            rect(left, 251, x + width - left - 1, 11, Steel);
            number(left + 2, 253, copies, White);
        }
    }
}
// Correspondem aos mesmos gestos de tiro secundario e primario do jogo.
static void cameraButtons() {
    panel(420, 149, 84, 29);
    label(438, 160, "ANTERIOR", White);
    panel(420, 183, 84, 47);
    label(441, 203, "PROXIMO", Gold);
}
static void spectatorPanel(const ActorView &target) {
    panel(80, 246, 352, 45);
    if (state.camera.index) {
        panel(8, 30, 184, 24);
        label(16, 38, target.team ? "METROPOLIS" : "RESISTANCE", target.team ? Ice : Gold);
        label(94, 254, "OBSERVANDO", Fog);
        label(94, 268, target.name, White, 2);
        if (state.camera.lastAlive)
            label(284, 254, "ULTIMO DA EQUIPE", Gold);
        if (!state.camera.hideDetails) {
            label(102, 38, "HP", White);
            number(122, 38, std::max(0, int(target.hp)), White);
            number(162, 38, shownAmmo(target), Gold);
            label(284, 270, itemName(shownWeapon(target)), Ice);
        }
    } else {
        label(94, 254, "ELIMINADO", Gold);
        label(94, 268, "ESCOLHA QUEM ACOMPANHAR", White, 2);
    }
    if (state.camera.acceptsInput)
        cameraButtons();
}
static int present(CelerScreen *out, bool parallel = true) {
    if (!out || out->w != 2 * W || out->h != 2 * H || (!out->put && (!out->px || out->stride < 2 * W)))
        return 0;
    if (unchanged(*out))
        return 1;
    ControlCache::retained = {};
    __builtin_memset(background, 0, sizeof background);
    __builtin_memset(changedDecor, 0, sizeof changedDecor);
    if (!ready) {
        hud = {};
        menu();
        drawPointer();
        return flush(out);
    }
    auto &p = state.actor[0];
    auto &target = state.actor[state.camera.index];
    const bool watching = state.camera.index != 0;
    layer = {};
    layer.x = std::clamp(target.x / 4 - W / 2, 0, storage->data.level.width / 4 - W);
    layer.y = std::clamp(target.y / 4 - H / 2, 0, storage->data.level.height / 4 - H);
    storage->window.update(storage->data, layer.x, layer.y, W, H);
    if (layer.x != maskX)
        mapAxis<TerrainWindow::Width, 1>(cols, layer.x, storage->data.scale);
    if (layer.y != maskY)
        mapAxis<TerrainWindow::Height, TerrainWindow::Width>(rows, layer.y, storage->data.scale);
    visibility();
    bool stable = out->px && (out->flags & 3) == 1 && panelCache.px == out->px &&
                  panelCache.stride == out->stride && panelCache.last.x == layer.x &&
                  panelCache.last.y == layer.y && !page && !paused && !showScores && !state.summary &&
                  !watching && !state.camera.acceptsInput;
    bool shopping = page && !paused && !state.summary && p.hp > 0;
    if (shopping) {
        backdrop.valid = false;
        backdrop.finish(false);
    } else {
        for (int n = 0; state.mode == Defusal && n < storage->data.level.nareas; n++) {
            auto &s = storage->data.level.areas[n];
            if (s.letter < 0)
                continue;
            char letter[] = {char('A' + s.letter), 0};
            int x = s.x / 4 - layer.x, y = s.y / 4 - layer.y, w = s.w / 4, h = s.h / 4;
            rect(x - w / 2, y - h / 2, w, 1, Gold);
            rect(x - w / 2, y + h / 2, w, 1, Gold);
            rect(x - w / 2, y - h / 2, 1, h, Gold);
            rect(x + w / 2, y - h / 2, 1, h, Gold);
            label(x - 5, y - 7, letter, Gold, 2);
        }
        // Os itens no piso fazem parte do fundo. O que esta no ar continua
        // a passar diante dos personagens, mesmo no quadro da queda.
        stable &= drawMoving();
        drawLoose(false);
        backdrop.finish(stable);
        drawFlashes();
        if (state.water.count)
            drawAquarium();
        sparks::draw(true);
        if (state.bombX >= 0 && state.bombY >= 0) {
            int x = state.bombX / 4 - layer.x, y = state.bombY / 4 - layer.y;
            if (x >= 24 && x < W - 24 && y >= 10 && y < H - 10)
                icon(x - 24, y - 9, BombId);
        }
        for (unsigned i = state.actors; i > 0; i--)
            actor(i - 1);
        drawLoose(true);
        drawTraces();
        sparks::draw(false);
        if (state.heldFuse)
            fuseBar(p.x / 4 - layer.x, p.y / 4 - layer.y - 38, state.heldFuse);
        effects();
        const bool showBomb = state.bombX >= 0 && state.bombY >= 0 && (state.critical >= 0 || !p.team);
        if (!watching && !reuseRadar(stable && !showBomb))
            radar();
        if (showBomb && !watching)
            ring(12 + rx(state.bombX), 63 + ry(state.bombY), 3, Red);
    }
    const bool roundOver = state.result == Result::Resistance || state.result == Result::Metropolis;
    const unsigned roundNumber = state.round + !(roundOver || state.summary);
    // As divisoes caem na borda dos blocos. Mudar o FPS nao invalida vida e municao.
    const int shown = shownWeapon(p);
    const int charges = energyGun(shown) ? state.gear.energy : shownAmmo(p);
    if (!watching && !hud.top.reuse(stable, 0, 191, 30, 53, p.hp, shown, charges, leftOnly(p))) {
        panel(8, 30, 184, 24);
        label(15, 38, "HP", White);
        number(31, 35, p.hp, p.hp < 30 ? Red : Gold, 2);
        label(74, 38, itemName(shown), leftOnly(p) ? Ice : Fog);
        if (energyGun(shown)) {
            label(156, 38, "PE", Ice);
            number(171, 38, charges, charges ? White : Red);
        } else if (shown >= 0 && shown < 28)
            number(156, 35, charges, charges ? White : Red, 2);
    }
    if (!hud.score.reuse(stable, 192, 319, 30, 53, p.level, state.mode, state.score[0], state.score[1],
                         roundNumber, !!state.warmup)) {
        panel(192, 30, 128, 24);
        if (state.mode == QuickTest) {
            label(206, 38, options & 512 ? "TESTE + REPOSICAO" : "TESTE INDIVIDUAL", Ice);
        } else if (gunGame()) {
            label(202, 38, "NIVEL", Fog);
            number(240, 35, std::min(26, p.level + 1), Gold, 2);
            label(271, 38, "DE 26", White);
        } else if (state.warmup) {
            label(229, 38, "TREINO", Ice);
        } else {
            number(205, 35, state.score[0], Gold, 2);
            label(230, 38, "ROUND", White);
            number(264, 38, roundNumber, White);
            number(289, 35, state.score[1], Ice, 2);
        }
    }
    if (!hud.rate.reuse(stable, 320, 383, 30, 53, fps)) {
        panel(320, 30, 64, 24);
        if (fps) {
            number(327, 38, fps, Fog);
            label(347, 38, "FPS", Fog);
        }
    }
    if (!hud.menu.reuse(stable, 384, 511, 30, 53)) {
        panel(384, 30, 120, 24);
        label(395, 38, paused ? "VOLTAR" : "PAUSA", White);
        label(466, 38, "MENU", Red);
    }
    if ((watching || state.camera.acceptsInput) && !paused && !showScores && !state.summary) {
        hud = {};
        drawFeed(false);
        spectatorPanel(target);
        return flush(out, parallel);
    }
    if (shopping) {
        hud = {};
        shop();
        drawPointer();
        return flush(out, parallel);
    }
    bool bomb = state.critical >= 0;
    const auto &best = state.actor[gunGame() ? leader() : 0];
    // O aquecimento ocupa alguns blocos do botao de mira. Trate a faixa
    // como uma unica regiao e invalide nos paineis que se sobrepoem a ela.
    const bool clearClock = !state.gear.freeze && (gunGame() ? best.level <= state.lastLevel : p.offhand < 0);
    if (!hud.clock.reuse(stable && clearClock, gunGame() ? 160 : 176, 415, 56, 99, state.mode, state.seconds,
                         state.critical, aimOnly, state.warmup, state.result)) {
        panel(332, 60, 78, 24);
        label(aimOnly ? 350 : 338, 68, aimOnly ? "SO MIRA" : "MIRA E TIRO", aimOnly ? Ice : White);
        panel(215, 58, 82, 17);
        if (state.mode) {
            int sec = std::max<int>(0, state.seconds);
            number(224, 63, sec / 60, White);
            label(239, 63, "M", Fog);
            number(257, 63, sec % 60, White);
            label(272, 63, "S", Fog);
        } else if (roundOver) {
            label(222, 63, "PROXIMA", Fog);
            number(270, 63, state.seconds, White);
            const bool resistance = state.result == Result::Resistance;
            panel(181, 79, 150, 19);
            label(203, 85, resistance ? "RESISTANCE VENCEU" : "METROPOLIS VENCEU", resistance ? Gold : Ice);
        } else {
            label(222, 63, bomb ? "BOMBA" : "TEMPO", bomb ? Red : Fog);
            number(267, 63, bomb ? state.critical : state.seconds, bomb ? Red : White);
        }
        if (gunGame() || state.warmup)
            progressTime(best);
    }
    if (!hud.stick.reuse(stable, 17, 89, 193, 265, state.keys & 15)) {
        ring(53, 229, 36, White);
        ring(53, 229, 35, Black);
        int dx = !!(state.keys & 2) - !!(state.keys & 1), dy = !!(state.keys & 8) - !!(state.keys & 4);
        disk(53 + dx * 21, 229 + dy * 21, 13, Steel);
        ring(53 + dx * 21, 229 + dy * 21, 13, Ice);
    }
    if (!hud.fire.reuse(stable, 425, 489, 190, 254, shown, state.keys & 16)) {
        ring(457, 222, 32, Gold);
        ring(457, 222, 31, Black);
        if (shown == BombId) {
            panel(433, 214, 48, 17);
            label(437, 219, "PLANTAR", state.keys & 16 ? Gold : White);
        } else {
            panel(441, 214, 32, 17);
            label(446, 219, shown >= 28 || shown < 0 ? "USAR" : "TIRO", state.keys & 16 ? Gold : White);
        }
    }
    if (gunGame()) {
        int key[10] = {state.mode, best.level};
        __builtin_memcpy(key + 2, best.name, sizeof best.name);
        if (!hud.ranking.reuseKeys(stable, 0, 111, 116, 167, key))
            ranking(best);
        if (!hud.nextGun.reuse(stable, 416, 511, 60, 111, state.nextWeapon,
                               !!(state.warmup || state.gear.freeze)))
            nextGun();
    } else
        quickBar(stable);
    if (!hud.secondary.reuse(stable, 416, 511, 148, 179)) {
        panel(420, 151, 84, 28);
        label(433, 161, "SECUNDARIO", Ice);
    }
    equipmentBar(stable);
    throwButtons(stable);
    // A faixa de eliminacao cobre a direita deste botao.
    if (!hasRecall || p.hp <= 0)
        hud.recall.valid = false;
    else if (!hud.recall.reuse(stable, 112, 187, 152, 179)) {
        panel(112, 152, 76, 28);
        label(126, 162, "ANTERIOR", Ice);
    }
    if (!hud.motion.reuse(stable, 112, 187, 183, 233, state.silent, bool(state.gear.freeze),
                          bool(state.dashMs), state.stamina))
        movementButtons();
    bool defuse = bomb && p.team && nearBomb();
    bool loose = state.pickup >= 0 && state.pickup < state.looseCount;
    bool pick = loose || (!bomb && !p.team && nearBomb());
    if (!state.gear.freeze && (defuse || p.weapon == BombId)) {
        panel(158, 239, 196, 18);
        label(166, 245, defuse ? "PARE E SEGURE DESARMAR" : "NO ALVO PARE E SEGURE PLANTAR", Ice);
    } else if (loose) {
        panel(158, 239, 196, 18);
        label(166, 245, "PEGAR", Ice);
        label(205, 245, itemName(state.loose[state.pickup].item), White);
    }
    drawBar(stable);
    int alt = state.mode ? alternative() : -1;
    if (!hud.bottom.reuse(stable, 113, 503, 267, 292, p.weapon, p.level, state.mode, defuse, pick,
                          state.keys & 128, alt < 0 ? -1 : state.gear.item[alt])) {
        panel(113, 267, 104, 26);
        label(134, 277, "INVENTARIO", White);
        panel(416, 267, 88, 26);
        label(430, 277, "RECARREGAR", White);
        if (gunGame())
            progressButtons(alt);
        else {
            panel(322, 267, 86, 26);

            label(345, 277,
                  defuse ? "DESARMAR"
                  : pick ? "PEGAR"
                         : "USAR",
                  state.keys & 128 ? Gold
                  : defuse || pick ? Ice
                                   : White);
            panel(225, 267, 89, 26);
            if (state.mode == QuickTest)
                label(249, 277, "TROCAR", alt < 0 ? Fog : White);
            else
                label(254, 277, "BOMBA", White);
        }
    }
    if (!paused && !state.summary && !showScores)
        // A faixa de morte toca os blocos do historico na linha 176.
        drawFeed(stable && p.hp > 0);
    else
        hud.feed.valid = false;
    if (paused || state.summary || showScores)
        gunGame() ? progressScores() : scoreboard();
    else if (p.hp <= 0) {
        panel(130, 124, 252, 53);
        label(173, 129, "ELIMINADO", Gold, 2);
        if (auto loss = lastLoss()) {
            if (loss->flags & feed::Entry::Suicide)
                label(173, 148, "AUTOELIMINACAO", Red);
            else {
                label(173, 148, "POR", Fog);
                feedName(198, 148, loss->killer, nameLength(loss->killer, 11));
                int id = loss->tool;
                if (id >= 0 && id < feed::SpellBase + SpellCount)
                    label(272, 148, id >= feed::SpellBase ? spellNames[id - feed::SpellBase] : itemName(id),
                          White);
            }
        }
        label(173, 160, state.mode || state.warmup ? "VOLTANDO A ARENA" : "AGUARDE A RODADA", White);
    }
    if (paused)
        drawPointer();
    return flush(out, parallel);
}
// Durante A2DP a pilha Bluetooth ocupa grande parte da CPU0. O servico do
// Cosmos ja concluiu o passo e a CPU1 pode desenhar sem disputar a CPU0.
struct Paint {
    CelerScreen *out;
    int result;
};
static void worker(void *arg) {
    auto &job = *static_cast<Paint *>(arg);
    CelerScreen direct = *job.out;
    direct.put = nullptr;
    direct.putCtx = nullptr;
    job.result = present(&direct, false);
}
static int draw(CelerScreen *out) {
    Paint job{out, 0};
    if (ready && (options & 256) && out && out->px && (out->flags & 1) && out->stride >= 2 * W &&
        videoIO.forkFrame && videoIO.joinFrame && videoIO.forkFrame(videoIO.ctx, worker, &job)) {
        videoIO.joinFrame(videoIO.ctx);
        return job.result;
    }
    return present(out);
}
} // namespace rv_display

// CPU1 escreve apenas o proximo quadro. O painel e o banco continuam com
// a CPU0 ate a barreira. Um passo extra de recuperacao usa a mesma entrada.
static int finishSteps(int count, bool dispatched) {
    auto &io = ext.io;
    const bool pair = secondStarted;
    secondStarted = false;
    for (int i = 0; i < MaxBots; ++i)
        before[i] = state.actor[i];
    for (int i = 0; i < count; ++i) {
        if (!i && pair) {
            state = intermediate;
        } else if (dispatched && (!i || pair)) {
            if (!ext.call(io.ctx, 4, nullptr))
                return 0;
            state = nextFrame;
        } else {
            state.result = Result::Playing;
            if (!ext.call(io.ctx, stepCommand, &state))
                return 0;
        }
        if (state.camera.index >= state.actors || state.camera.index >= MaxBots)
            state.camera = {};
        if (options & 256)
            mixer::play(state, io);
        ++updates;
        if (hasParticles)
            sparks::step();
        rv_display::trackEffects();
        rv_display::checkDrag();
    }
    if (rv_display::barCount() < 2 || !state.actors || state.actor[0].hp <= 0)
        rv_display::arranging = -2;
    if (!state.actors || state.actor[0].hp <= 0 || before[0].hp <= 0)
        rv_display::previousWeapon = -1;
    else if (before[0].weapon >= 0 && before[0].weapon != state.actor[0].weapon)
        rv_display::previousWeapon = before[0].weapon;
    for (unsigned i = 0; i < state.actors; ++i) {
        auto &a = state.actor[i];
        if (a.hp > 0 && !equip(io, i, a.weapon, a.team, a.offhand))
            return 0;
    }
    return 1;
}

extern "C" __attribute__((aligned(4))) uint32_t core_hyper(void *scratch, int cmd, uintptr_t arg) {
    if (cmd == -5 && !ready) {
        auto *io = static_cast<CelerIO *>(scratch);
        if (!io || io->magic != CELER_IO_V1 || io->size < sizeof(ext))
            return 0;
        ext = *static_cast<HyperIO *>(scratch);
        if (ext.tag != HyperTag || !ext.call)
            return 0;
        rv_display::videoIO = ext.io;
        if (arg != ScratchKB)
            return 0;
        hasGait = ext.call(ext.io.ctx, gait::Query, nullptr) == gait::Version;
        hasFeed = hasGait && ext.call(ext.io.ctx, feed::Query, nullptr) == feed::Version;
        hasCamera = hasFeed && ext.call(ext.io.ctx, spectate::Query, nullptr) == spectate::Version;
        hasTest = hasCamera && ext.call(ext.io.ctx, practice::Query, nullptr) == practice::Version;
        hasBelt = hasTest && ext.call(ext.io.ctx, belt::Query, nullptr) == belt::Version;
        hasRecall = hasBelt && ext.call(ext.io.ctx, recall::Query, nullptr) == recall::Version;
        hasWater = hasRecall && ext.call(ext.io.ctx, aquarium::Query, nullptr) == aquarium::Version;
        hasParticles = hasWater && ext.call(ext.io.ctx, sparks::Query, nullptr) == sparks::Version;
        hasLights = hasParticles && ext.call(ext.io.ctx, muzzle::Query, nullptr) == muzzle::Version;
        stepCommand = hasBelt     ? belt::Step
                      : hasCamera ? spectate::Step
                      : hasFeed   ? feed::Step
                      : hasGait   ? gait::Step
                                  : 2;
        auto *memory = reinterpret_cast<Scratch *>(static_cast<uint8_t *>(scratch) + AudioSpace);
        storage = &memory->level;
        mixer::extra = memory->extra;
        for (auto &clip : memory->extra)
            clip.id = clip.size = clip.last = 0;
        rv_display::frame = canvas;
        return 1;
    }
    if (ext.tag != HyperTag || !ext.call || !rv_display::frame)
        return 0;
    auto &io = ext.io;
    if (cmd == -24 && !ready)
        return ext.call(io.ctx, 6, nullptr);
    if (cmd == -32 && !ready)
        return hasTest ? practice::Version : 0;
    if (cmd == -33 && !ready)
        return hasRecall ? recall::Version : 0;
    if (cmd == -28 && !ready)
        return rv_display::setSettingsView(arg);
    if (cmd == -29 && !ready)
        return rv_display::setVisibleValue(arg);
    if (cmd == -20 && !inFlight) {
        rv_display::touchGuide = arg & (1u << 19);
        rv_display::guide = !ready && (arg & (1u << 18));
        rv_display::pointer = int(arg & 0x3ffffu);
        return 1;
    }
    if (cmd == -7 && !ready)
        return configure(arg);
    if (cmd == -1 && !ready) {
        if (!configure(arg) || !loadAssets(io)) {
            io.open(io.ctx, nullptr);
            return 0;
        }
        const bool water = hasWater && (options & 3) != 1;
        if (hasWater)
            stepCommand = hasLights      ? muzzle::Step
                          : hasParticles ? sparks::Step
                          : water        ? aquarium::Step
                                         : belt::Step;
        auto bytes = ext.call(io.ctx, water ? aquarium::Open : 1, &storage->data.level);
        if (!bytes || (storage->data.level.mode == QuickTest && (options & 512) &&
                       !ext.call(io.ctx, practice::Refill, nullptr))) {
            ext.call(io.ctx, -1, nullptr);
            io.open(io.ctx, nullptr);
            return 0;
        }
        rv_display::lightPalette();
        aimOnly = showScores = rv_display::guide = false;
        rv_display::previousWeapon = -1;
        rv_display::pointer = 0;
        ready = true;
        paused = false;
        updates = mixer::count = 0;
        for (auto &r : rv_display::waves)
            r = {};
        rv_display::secondMode = false;
        rv_display::bagItems = {};
        rv_display::detailedBag = false;
        rv_display::drag.page = 0;
        rv_display::arranging = -2;
        rv_display::quickSpell = -1;
        rv_display::preferredGrenade = 0;
        state = {};
        sparks::reset();
        rv_display::page = rv_display::pending = rv_display::feedbackEnd = 0;
        rv_display::panelCache = {};
        rv_display::backdrop = {};
        rv_display::hud = {};
        return bytes;
    }
    if (cmd == -8 && ready) {
        rv_display::drag.page = 0;
        mixer::stop();
        ext.call(io.ctx, -1, nullptr);
        io.open(io.ctx, nullptr);
        inFlight = 0;
        secondStarted = false;
        ready = false;
        return 1;
    }
    if (cmd == -2) {
        auto *out = reinterpret_cast<CelerScreen *>(arg);
        if (ready && !inFlight)
            rv_display::updateBag();
        return inFlight ? rv_display::present(out, false) : rv_display::draw(out);
    }
    if (cmd == -15 && ready) {
        int n = inFlight;
        inFlight = 0;
        return n ? finishSteps(n, true) : 1;
    }
    // Somente a CPU0 acessa as vozes. Os eventos do proximo quadro
    // entram em finishSteps, depois de concluir a mistura do quadro visivel.
    if (cmd == -9 && ready)
        return !paused && (options & 256) ? mixer::render(static_cast<int16_t *>(scratch), arg) : 0;
    if (cmd == -22 && ready) {
        options &= ~256;
        mixer::stop();
        return 1;
    }
    if (inFlight || !ready)
        return 0;
    if (cmd == -31)
        return rv_display::throwTouch(arg & 511, (arg >> 9) & 511);
    // Leitura de bancada. O indice se refere ao quadro visivel da arena.
    if (cmd == -30)
        return state.camera.index | (state.camera.acceptsInput << 8) | (state.camera.hideDetails << 9) |
               (state.camera.lastAlive << 10) | ((state.actors && state.actor[0].hp <= 0) << 11);
    if (cmd == -18)
        return rv_display::shortcut(unsigned(arg));
    if (cmd == -23)
        return arg < W ? rv_display::barTouch(int(arg)) : 0;
    if (cmd == -19)
        return state.dashMs | (unsigned(state.stamina) << 16) | (unsigned(state.silent) << 24);
    if (cmd == -11)
        return rv_display::action(arg & 511, (arg >> 9) & 511);
    if (cmd == -25)
        return rv_display::beginDrag(arg & 511, (arg >> 9) & 511);
    if (cmd == -26) {
        rv_display::moveDrag(arg & 511, (arg >> 9) & 511);
        return 1;
    }
    if (cmd == -27)
        return rv_display::endDrag(arg != 0);
    if (cmd == -17) {
        unsigned shifted = 0;
        for (unsigned i = 0; i < state.moving; i++) {
            auto &m = state.bodies[i];
            const auto &b = storage->data.level.walls[m.index];
            float dx = m.x - b.x, dy = m.y - b.y;
            shifted += dx * dx + dy * dy > 16 * 16;
        }
        return (shifted << 8) | state.moving;
    }
    if (cmd == -16)
        return state.looseCount | ((state.pickup + 1) << 8) | (state.heldFuse << 16);
    if (cmd == -14)
        return (state.actor[0].level & 255) | ((state.actor[rv_display::leader()].level & 255) << 8) |
               (unsigned(uint16_t(state.actor[0].deaths)) << 16);
    if (cmd == -13)
        return (unsigned(state.gear.energy) << 16) | ((state.actor[0].offhand + 1) << 8) |
               (state.actor[0].offAmmo & 255);
    if (cmd == -12)
        return (unsigned(state.credits) << 8) | (state.actor[0].weapon + 1);
    if (cmd == -10)
        return mixer::count;
    if (cmd == -3)
        return updates;
    if (cmd == -4)
        return (state.actors << 24) | (state.actor[0].ammo << 16) | unsigned(uint16_t(state.actor[0].x));
    if (cmd == -6)
        return (state.round << 16) | (state.score[0] << 8) | state.score[1];
    if (cmd < 0)
        return 0;
    if (state.mode == QuickTest && state.summary)
        return 1;
    paused = arg & (1u << 31);
    if (paused)
        rv_display::drag.page = 0;
    fps = cmd & 255;
    aimOnly = cmd & 1024;
    showScores = cmd & (1 << 20);
    if (paused)
        mixer::stop();
    if (!paused) {
        bool overlap = (cmd & 512) && updates && storage->data.level.quota >= 6;
        if (overlap)
            rv_display::updateBag();
        if (overlap)
            nextFrame = state;
        auto &target = overlap ? nextFrame : state;
        target.keys = (arg & 511) | rv_display::pending | ((arg >> 17) & 1024);
        target.keys |= (cmd & 0xff000) | ((cmd & (1 << 21)) ? 512 : 0) | ((cmd & (1 << 22)) ? 2048 : 0);
        rv_display::pending = 0;
        int x = (arg >> 9) & 511, y = (arg >> 18) & 511;
        target.dx = x ? (x + rv_display::layer.x) * 4 - state.actor[0].x : 0;
        target.dy = x ? (y + rv_display::layer.y) * 4 - state.actor[0].y : 0;
        // A mira analogica e relativa ao personagem, inclusive na borda do mapa.
        if (cmd & 2048) {
            target.dx = (x - 256) * 4;
            target.dy = (y - 256) * 4;
        }
        if (!x && (target.keys & 128) && rv_display::nearBomb() &&
            bool(state.actor[0].team) == (state.critical >= 0)) {
            target.dx = state.bombX - state.actor[0].x;
            target.dy = state.bombY - state.actor[0].y;
        }
        int count = (cmd & 256) ? 2 : 1;
        if (!overlap)
            return finishSteps(count, false);
        if (!dispatch())
            return 0;
        inFlight = count;
    }
    return 1;
}
