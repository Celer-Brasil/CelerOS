// Partida real em Minilab, 1 x 1. A rotina so envia entradas do jogador.
// Nunca desloca entidades nem muda regras, tempos, dinheiro ou resultado.
#include "bridge.hpp"
static void playObjective(Frame &f, int n, bool defend) {
    auto &p = f.actor[0];
    auto go = [&](int x, int y) {
        int dx = x - p.x, dy = y - p.y;
        f.dx = dx;
        f.dy = dy;
        f.keys = (dx > 18 ? 2 : dx < -18 ? 1 : 0) | (dy > 18 ? 8 : dy < -18 ? 4 : 0);
    };
    f.keys = 0;
    if (!defend) {
        if (n <= 302)
            return;
        if (f.carrier == 0) {
            if (p.x < 2320)
                go(2400, 985);
            else if (p.x < 3030)
                go(3120, 825);
            else
                go(3230, 865);
            if (p.weapon != BombId)
                f.keys |= 256;
            else if (!f.keys)
                f.keys = 16;
        } else if (f.bombX >= 0 && f.critical < 0) {
            go(f.bombX, f.bombY);
            f.keys |= 128;
        }
    } else if (n >= 460) {
        if (f.critical < 0) {
            go(3670, 1310);
            return;
        }
        go(f.bombX + 50, f.bombY + 15);
        f.dx = f.bombX - p.x;
        f.dy = f.bombY - p.y;
        if (!f.keys)
            f.keys = 128;
        auto &bot = f.actor[1];
        if (bot.hp > 0) {
            f.dx = bot.x - p.x;
            f.dy = bot.y - p.y;
            f.keys = (f.keys & 15) | (n < 560 ? 0 : p.ammo ? 16 : 32);
        } else if (p.weapon >= 0)
            f.request = EmptyHands;
    }
}
#ifdef __riscv
// Executavel de teste separado. Reutiliza o carregamento e a tela do modulo.
#include "view.cpp"
extern "C" __attribute__((aligned(4))) uint32_t core_objective(void *scratch, int cmd, uintptr_t arg) {
    if (cmd != -20)
        return core_hyper(scratch, cmd, arg);
    if (!ready)
        return 0;
    playObjective(state, updates, storage->data.level.team);
    if (!ext.call(ext.io.ctx, 2, &state))
        return 0;
    ++updates;
    rv_display::trackEffects();
    for (unsigned i = 0; i < state.actors; i++) {
        auto &a = state.actor[i];
        if (a.hp > 0 && !equip(ext.io, i, a.weapon, a.team, a.offhand))
            return 0;
    }
    return 1u | (unsigned(state.carrier == 0) << 1) | (unsigned(state.actor[0].weapon == BombId) << 2) |
           ((state.keys & 128) ? 8 : 0) | ((state.critical + 1) << 8) | (state.score[1] << 16) |
           (state.score[0] << 20);
}
#else
#include "lz4/lz4.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>
extern "C" unsigned hyper_call(void *, int, void *);
static Atlas atlas;
int main(int argc, char **argv) {
    assert(argc == 2);
    std::ifstream file(std::string(argv[1]) + "/v08_fy_minilab.hc", std::ios::binary);
    std::vector<char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    assert(LZ4_decompress_safe(data.data(), (char *)&atlas, data.size(), sizeof atlas) == sizeof atlas);
    auto &l = atlas.level;
    l.quota = 2;
    for (int t = 0; t < 2; ++t) {
        l.team = t;
        Frame f{};
        assert(hyper_call(&l, 1, &l));
        bool wielded = false;
        int planted = -1, usingBomb = 0;
        for (int n = 0; n < 1650; ++n) {
            playObjective(f, n, t);
            if (f.critical > 0 && (f.keys & 128))
                ++usingBomb;
            assert(hyper_call(&l, 2, &f));
            if (n > 4)
                assert(f.actors == 2);
            wielded |= f.carrier == 0 && f.actor[0].weapon == BombId;
            if (f.critical > 0 && planted < 0) {
                planted = n;
                printf("Minilab equipe=%d plantada=%d segundos=%d\n", t, n, f.critical);
                assert(f.critical == 35 && f.bombX >= 0);
                if (!t)
                    break;
            }
            if (f.score[1])
                break;
        }
        assert(planted > 0);
        if (!t)
            assert(wielded);
        else {
            printf("Desarme passos=%d placar=%u-%u\n", usingBomb, f.score[0], f.score[1]);
            assert(usingBomb >= 100 && f.score[1] == 1 && f.score[0] == 0 && f.actor[0].hp > 0);
        }
        hyper_call(&l, -1, nullptr);
    }
}
#endif
