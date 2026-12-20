#include "bridge.hpp"
#include "lz4/lz4.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>
#include <malloc.h>
extern "C" unsigned hyper_call(void *, int, void *);
static Atlas atlas;
int main(int argc, char **argv) {
    assert(argc >= 2);
    int owner = 1;
    int map = 0;
    for (auto name : {"fy_minilab", "de_silo", "de_cyberaqua"}) {
        std::ifstream file(std::string(argv[1]) + "/v08_" + name + ".hc", std::ios::binary);
        std::vector<char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        assert(LZ4_decompress_safe(data.data(), (char *)&atlas, data.size(), sizeof atlas) == sizeof atlas);
        for (int gun = 0; gun <= 28; ++gun) {
            auto &l = atlas.level;
            l.weapon = gun;
            l.team = gun % 2;
            // As cadeiras de Silo ficam junto a base da Metropolis e deixam as balas passar.
            if (map == 1 && gun == 0)
                l.team = 1;
            printf("TEST %s gun=%d team=%d\n", name, gun, l.team);
            assert(hyper_call(&owner, 1, &l));
            Frame f{};
            int events = 0, bullets = 0, moved = 0;
            constexpr unsigned counts[] = {19, 8, 38};
            for (int i = 0; i < (gun == 0 ? 6000 : 180); i++) {
                f.keys = i % 150 < 55 ? 18 : i % 150 == 60 ? 32 : 0;
                if (map == 1 && gun == 0 && i >= 300 && i < 348)
                    f.keys = 1 | 64;
                f.dx = l.team ? -600 : 600;
                assert(hyper_call(&owner, 2, &f));
                if (i == 2)
                    assert(f.actors >= 2);
                if (i == 2 && gun > 0)
                    assert(f.actor[0].weapon == gun - 1);
                assert(f.moving == counts[map]);
                for (unsigned k = 0; k < f.moving; k++) {
                    auto &m = f.bodies[k];
                    assert(m.index < l.count);
                    const auto &wall = l.walls[m.index];
                    assert(!l.profile[wall.profile].is_static);
                    auto dx = m.x - wall.x, dy = m.y - wall.y;
                    moved += dx * dx + dy * dy > 16 * 16;
                }
                events += f.events;
                bullets += f.missiles;
            }
            if (gun == 0) {
                printf("Movimento %s corpos=%u amostras com deslocamento >16=%d\n", name, f.moving, moved);
                assert(moved);
            }
            auto m = mallinfo2();
            printf("OK %s gun=%d round=%u fx=%d proj=%d heap=%zu\n", name, gun, f.round, events, bullets,
                   m.uordblks + m.hblkhd);
            hyper_call(&owner, -1, nullptr);
        }
        map++;
    }
}
