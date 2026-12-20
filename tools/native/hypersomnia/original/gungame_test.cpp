// Exercita a progressao usando entradas normais, sem injetar abates ou mudar os niveis.
#include "knockouts.hpp"
#include "lz4/lz4.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>
extern "C" unsigned hyper_call(void *, int, void *);
static Atlas atlas;
int main(int argc, char **argv) {
    assert(argc == 2);
    int owner = 0, victories = 0;
    unsigned full = 0, assists = 0, headshots = 0, walls = 0, mine = 0;
    assert(hyper_call(&owner, feed::Query, nullptr) == feed::Version);
    for (auto name : {"fy_minilab", "de_silo", "de_cyberaqua"}) {
        std::ifstream file(std::string(argv[1]) + "/v08_" + name + ".hc", std::ios::binary);
        std::vector<char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        assert(LZ4_decompress_safe(data.data(), (char *)&atlas, data.size(), sizeof atlas) == sizeof atlas);
        auto &l = atlas.level;
        l.mode = PcDefusal + 1;
        assert(!hyper_call(&owner, 1, &l));
        for (int mode : {GunFree, GunTeams}) {
            l.mode = mode;
            l.team = mode == GunTeams;
            l.quota = MaxBots;
            assert(hyper_call(&owner, 1, &l));
            feed::Snapshot f{};
            bool found = false, dagger = false;
            int maxLevel = 0, respawns = 0, swings = 0;
            bool dead[MaxBots] = {}, protectedSpawn = false, first = false, final = false;
            for (int i = 0; i < 15500; ++i) {
                assert(hyper_call(&owner, feed::Step, &f));
                assert(f.recent.count <= feed::Limit);
                full += f.recent.count == feed::Limit;
                if (f.recent.count) {
                    const auto &k = f.recent.entries[0];
                    assert(k.victim.name[0] && k.killer.name[0]);
                    assert(!k.victim.name[11] && !k.killer.name[11] && !k.assist.name[11]);
                    assert(k.tool >= -1 && k.tool < feed::SpellBase + SpellCount);
                    if (k.tool >= 0 && k.tool < 28)
                        found = true;
                    dagger |= k.tool == 32;
                    assists += k.assist.name[0] != 0;
                    headshots += !!(k.flags & feed::Entry::Headshot);
                    walls += !!(k.flags & feed::Entry::Wallbang);
                    mine += !!((k.killer.flags | k.victim.flags) & feed::Participant::Local);
                }
                assert(f.mode == mode && f.lastLevel == 25 && f.actors <= MaxBots);
                assert(f.carrier < 0 && f.bombX < 0 && !f.gear.time && !f.gear.in_zone);
                if (i == 5)
                    assert(f.warmup == 15 && f.actors == MaxBots && f.actor[0].weapon == (l.team ? 2 : 0));
                auto &p = f.actor[0];
                if (!f.warmup && !f.gear.freeze && p.level == 0 && p.weapon == 12 && f.nextWeapon == 21)
                    first = true;
                int best = 2000000000;
                f.keys = 0;
                for (unsigned j = 0; j < f.actors; ++j) {
                    auto &a = f.actor[j];
                    maxLevel = std::max(maxLevel, int(a.level));
                    if (a.hp > 0 && a.protectedSpawn)
                        protectedSpawn = true;
                    if (a.level == 25 && a.weapon == 32)
                        final = true;
                    if (a.swing >= 5 && a.swing < 20 && a.weapon == 32)
                        swings++;
                    if (dead[j] && a.hp > 0 && i > 600)
                        respawns++;
                    dead[j] = a.hp <= 0;
                    if (j == 0 || a.hp <= 0 || (mode == GunTeams && a.team == p.team))
                        continue;
                    int dx = a.x - p.x, dy = a.y - p.y, d = dx * dx + dy * dy;
                    if (d < best) {
                        best = d;
                        f.dx = dx;
                        f.dy = dy;
                        f.keys = p.weapon >= 28 ? (d < 22500 && i % 9 < 6 ? 16 : 64) : (p.ammo > 0 ? 16 : 32);
                        if (d > (p.weapon >= 28 ? 1200 : 100000))
                            f.keys |= (dx > 50 ? 2 : dx < -50 ? 1 : 0) | (dy > 50 ? 8 : dy < -50 ? 4 : 0);
                    }
                }
                if (maxLevel > 25) {
                    for (int j = 0; j < 3; j++)
                        assert(hyper_call(&owner, feed::Step, &f));
                    assert(f.score[0] + f.score[1] > 0);
                    victories++;
                    break;
                }
            }
            printf("Gun Game %s modo=%d inicial=%d protegido=%d nivel=%d retornos=%d adaga=%d golpes=%d "
                   "placar=%u-%u\n",
                   name, mode, first, protectedSpawn, maxLevel, respawns, final, swings, f.score[0],
                   f.score[1]);
            assert(first && protectedSpawn && maxLevel > 0 && respawns > 0 && found && dagger);
            if (maxLevel > 25)
                assert(final && swings > 0);
            hyper_call(&owner, -1, nullptr);
        }
    }
    assert(victories == 6);
    printf("Historico em passos com cinco linhas=%u assistencia=%u cabeca=%u parede=%u local=%u\n", full,
           assists, headshots, walls, mine);
    assert(full && mine && headshots && assists);
}
