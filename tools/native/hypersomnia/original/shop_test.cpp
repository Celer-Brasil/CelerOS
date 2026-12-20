#include "bridge.hpp"
#include "inventory_page.hpp"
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
    int owner = 0;
    for (auto name : {"fy_minilab", "de_silo", "de_cyberaqua"})
        for (int team = 0; team < 2; team++) {
            std::ifstream file(std::string(argv[1]) + "/v08_" + name + ".hc", std::ios::binary);
            std::vector<char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            assert(LZ4_decompress_safe(data.data(), (char *)&atlas, data.size(), sizeof atlas) ==
                   sizeof atlas);
            auto &l = atlas.level;
            l.team = team;
            Frame f{};
            auto step = [&](int ticks, int cmd = 0) {
                f.request = cmd;
                while (ticks-- > 0)
                    assert(hyper_call(&owner, 2, &f));
            };
            auto &g = f.gear;
            auto original = l.seconds;
            l.mode = PcDefusal;
            l.seconds = 0;
            assert(!hyper_call(&owner, 1, &l));
            l.seconds = original == 100 ? 100 : 80;
            l.weapon = 2;
            assert(!hyper_call(&owner, 1, &l));
            l.weapon = 0;
            assert(hyper_call(&owner, 1, &l));
            auto count = [&](int id) { return std::count(g.item, g.item + g.count, id); };
            step(4);
            assert(f.warmup == 15 && !g.freeze && !g.in_zone && !g.time);
            assert(f.actor[0].weapon == (team ? 2 : 18) && count(36) == 2 && count(33) == 1);
            auto credits = f.credits;
            step(6, 7);
            assert(f.credits == credits && !count(6));
            step(15 * Hz);
            assert(!f.warmup && g.freeze == 4 && !g.time && f.seconds == l.seconds);
            step(4 * Hz);
            assert(g.freeze == 10 && g.time == 40 && g.in_zone && f.credits == 2000);
            assert(!count(36) && !count(33) && count(team ? 30 : 32) == 1);
            assert(f.actor[0].weapon == 4 + team && f.seconds == l.seconds);
            step(6, 7);
            assert(f.credits == 500 && count(6));
            step(10 * Hz);
            assert(!g.freeze && g.time == 30 && f.seconds == l.seconds);
            step(Hz);
            assert(f.seconds == l.seconds - 1);
            printf("Desarme PC %s equipe=%d ok\n", name, team);
            hyper_call(&owner, -1, nullptr);
            l.mode = Defusal;
            l.seconds = original;
            f = {};
            assert(hyper_call(&owner, 1, &l));
            step(4);
            auto dump = [&](const char *s) {
                printf("%s %s t=%d pos=%d,%d zone=%d time=%d money=%d held=%d items=", s, name, team,
                       f.actor[0].x, f.actor[0].y, g.in_zone, g.time, f.credits, g.equipped);
                for (int n = 0; n < g.count; n++)
                    printf(" %d", g.item[n]);
                puts("");
            };
            dump("SHOP");
            assert(g.freeze == 10 && g.time == 40 && g.in_zone && f.credits == 2000);
            printf("BOMB %d %d %d\n", f.carrier, f.bombX, f.bombY);
            if (f.carrier < 0)
                assert(f.bombX >= 0 && f.bombY >= 0 && f.bombX < l.width && f.bombY < l.height);
            else
                assert(f.carrier < int(f.actors) && f.bombX == -1 && f.bombY == -1);
            assert(g.price[6] == 1500 && g.price[AmmoId] == 80 && !g.price[team ? 4 : 5]);
            step(6, 4); // LEWS custa mais do que o saldo inicial.
            assert(f.credits == 2000);
            step(6, EmptyHands);
            assert(g.equipped < 0 && f.actor[0].weapon < 0);
            int melee = -1;
            for (unsigned i = 0; i < g.count; i++)
                if (g.item[i] >= 28 && g.item[i] < 36)
                    melee = i;
            assert(melee >= 0);
            step(6, SelectFirst + melee);
            assert(g.equipped >= 0 && f.actor[0].weapon == (team ? 30 : 32));
            step(6, 7);
            dump("BUY");
            assert(f.credits == 500 && f.actor[0].weapon == 6 && g.equipped >= 0 && g.item[g.equipped] == 6);
            step(6, 7);
            assert(f.credits == 500);
            int price = g.price[AmmoId];
            assert(price > 0 && price < 500);
            step(6, AmmoId + 1);
            assert(f.credits == 500 - price);
            hyper_call(&owner, -1, nullptr);
            // Sem zona, o proprio modo precisa recusar uma compra valida.
            Level outside = l;
            for (int i = 0; i < outside.nareas; i++)
                if (outside.areas[i].letter < 0)
                    outside.areas[i].x = outside.areas[i].y = 0;
            assert(hyper_call(&owner, 1, &outside));
            f = {};
            step(4);
            assert(!g.in_zone && g.time > 0 && g.price[6] > 0);
            step(5, 7);
            assert(f.credits == 2000 && f.actor[0].weapon == 4 + team);
            hyper_call(&owner, -1, nullptr);
            // Compras pelo modo real devem alcancar a segunda pagina em ambas as equipes.
            l.quota = 2;
            assert(hyper_call(&owner, 1, &l));
            f = {};
            step(8);
            for (int i = 0; i < 14; ++i)
                step(1, AmmoId + 1);
            backpack::Page page{};
            auto read = [&](unsigned offset) {
                page.offset = offset;
                assert(hyper_call(&owner, backpack::Read, &page) == backpack::Version);
                assert(page.offset == offset && page.total == unsigned(g.count + 16));
            };
            read(0);
            assert(page.total > MaxCarry && page.rows[g.equipped].charges == f.actor[0].ammo);
            read(backpack::Cells);
            for (unsigned i = 0; i < backpack::Cells; ++i) {
                const auto &r = page.rows[i];
                if (page.offset + i < page.total)
                    assert(r.item == AmmoId && r.flags == backpack::Magazine &&
                           r.charges == (team ? 22 : 19));
                else
                    assert(!r.flags && !r.charges && !r.name[0]);
            }
            read(page.total);
            assert(!page.rows[0].flags && !page.rows[0].charges);
            printf("Mochila %s equipe=%d itens=%u OK\n", name, team, page.total);
            hyper_call(&owner, -1, nullptr);
            // A bala na camara faz parte da arma, nunca de um carregador de reserva.
            l.mode = PcDefusal;
            l.seconds = original == 100 ? 100 : 80;
            assert(hyper_call(&owner, 1, &l));
            f = {};
            step(32);
            auto ammo = [&]() {
                page = {};
                assert(hyper_call(&owner, backpack::Read, &page) == backpack::Version);
                assert(page.total == unsigned(g.count + 4) && page.total <= backpack::Cells);
                assert(g.equipped >= 0 && page.rows[g.equipped].charges == f.actor[0].ammo);
                int reserve = 0;
                for (unsigned i = g.count; i < page.total; ++i) {
                    assert(page.rows[i].flags & backpack::Magazine);
                    reserve += page.rows[i].charges;
                }
                return reserve;
            };
            int full = f.actor[0].ammo, initial = ammo();
            assert(initial == 4 * (full - 1));
            f.keys = 16;
            step(15);
            f.keys = 0;
            step(4);
            int spent = full - f.actor[0].ammo;
            assert(spent > 0 && ammo() == initial);
            f.keys = 32;
            step(1);
            f.keys = 0;
            step(114);
            assert(f.actor[0].ammo == full && ammo() == initial - spent);
            printf("Recarga %s equipe=%d tiros=%d reserva=%d OK\n", name, team, spent, ammo());
            hyper_call(&owner, -1, nullptr);
        }
}
