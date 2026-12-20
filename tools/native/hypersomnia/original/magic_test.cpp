#include "bridge.hpp"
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
    Frame f{};
    auto &g = f.gear;
    auto &a = f.actor[0];
    auto step = [&](int n = 1, unsigned request = 0) {
        f.request = request;
        while (n-- > 0)
            assert(hyper_call(&l, 2, &f));
    };
    auto start = [&]() {
        f = {};
        assert(hyper_call(&l, 1, &l));
        step(4);
    };
    auto end = [&]() { hyper_call(&l, -1, nullptr); };
    for (int team = 0; team < 2; team++) {
        l.team = team;
        start();
        step(6, 7);
        int second = -1;
        for (int i = 0; i < g.count; i++)
            if (g.item[i] == 4 + team)
                second = i;
        assert(second >= 0);
        step(6, SelectSecond + second);
        printf("AKIMBO t=%d primary=%d secondary=%d ammo=%d/%d slots=%d,%d\n", team, a.weapon, a.offhand,
               a.ammo, a.offAmmo, g.equipped, g.secondary);
        assert(a.weapon == 6 && a.offhand == 4 + team);
        step(6, SwapHands);
        assert(a.offhand == 6 && a.weapon == 4 + team);
        step(301);
        int old = a.offAmmo;
        f.keys = 1024;
        step(5);
        f.keys = 0;
        step(4);
        printf("SHOT primary=%d secondary=%d ammo=%d/%d\n", a.weapon, a.offhand, a.ammo, a.offAmmo);
        assert(a.offAmmo < old);
        end();
    }
    l.team = 0;
    for (unsigned i = 0; i < SpellCount; i++) {
        start();
        auto &s = g.spell[i];
        printf("SPELL id=%u price=%d cost=%d pe=%d\n", i, s.price, s.energy, g.energy);
        assert(s.price > 0 && !s.learned);
        for (int n = 0; n < 16000 && (!g.in_zone || f.credits < s.price || g.freeze < 3); n++)
            step();
        int money = f.credits;
        assert(money >= s.price && g.in_zone);
        step(1, BuySpell + i);
        assert(s.learned && f.credits == money - s.price);
        step(1, BuySpell + i);
        assert(f.credits == money - s.price);
        for (int n = 0; n < 360 && g.freeze; n++)
            step();
        assert(!g.freeze);
        step(3);
        int energy = g.energy;
        assert(bool(s.available) == (i < 4));
        step(1, CastSpell + i);
        printf("CAST id=%u energy=%d->%d wait=%d rings=%u round=%u\n", i, energy, g.energy, s.wait, f.rings,
               f.round);
        if (i < 4)
            assert(g.energy == energy - s.energy && s.wait > 0);
        else
            assert(g.energy == energy && s.wait == 0);
        if (i == 0) {
            assert(s.wait && g.energy < energy && f.rings);
            step(1, CastSpell + i);
            assert(!f.rings);
        }
        step(120);
        end();
    }
}
