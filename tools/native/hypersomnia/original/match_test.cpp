// Partida completa com nove bots, sem injetar pontos ou alterar o relogio.
#include "bridge.hpp"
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
    for (std::string name : {"fy_minilab", "de_silo", "de_cyberaqua"}) {
        std::ifstream file(std::string(argv[1]) + "/v08_" + name + ".hc", std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(file)), {});
        assert(LZ4_decompress_safe(bytes.data(), (char *)&atlas, bytes.size(), sizeof atlas) == sizeof atlas);
        auto &l = atlas.level;
        l.quota = MaxBots;
        l.mode = PcDefusal;
        l.seconds = name == "de_cyberaqua" ? 100 : 80;
        assert(hyper_call(&owner, 1, &l));
        Frame f{};
        bool swapped = false, halftime = false, roundEnd = false;
        unsigned score[2]{};
        int tick = 0;
        for (; tick < 160000; ++tick) {
            assert(hyper_call(&owner, 2, &f));
            assert(f.mode == Defusal && f.actors <= MaxBots);
            if (tick == 5)
                assert(f.actors == MaxBots);
            if (f.result == Result::Final)
                break;
            if (f.result == Result::Halftime) {
                assert(f.summary && f.round == 15 && f.seconds >= 0 && f.seconds <= 8);
                if (!halftime) {
                    assert(f.seconds == 8 && !f.actor[0].team);
                    score[0] = f.score[0];
                    score[1] = f.score[1];
                    halftime = true;
                }
            } else if (f.result == Result::Resistance || f.result == Result::Metropolis) {
                assert(!f.summary && f.seconds >= 0 && f.seconds <= 5);
                assert(f.score[f.result == Result::Metropolis] > 0);
                roundEnd |= f.seconds == 5;
            } else if (halftime && !swapped) {
                // Os bots podem sair e voltar. Confira a troca no primeiro
                // passo apos o intervalo, sem aguardar uma arena lotada.
                assert(f.actors && f.round == 15);
                assert(f.gear.freeze && f.actor[0].team == 1);
                assert(score[0] == f.score[1] && score[1] == f.score[0]);
                swapped = true;
            }
        }
        assert(roundEnd && halftime && swapped && f.summary && f.result == Result::Final);
        assert(std::max(f.score[0], f.score[1]) >= 16 || (f.score[0] == 15 && f.score[1] == 15));
        printf("Partida %s passos=%d placar=%u-%u intervalo e troca OK\n", name.c_str(), tick + 1, f.score[0],
               f.score[1]);
        hyper_call(&owner, -1, nullptr);
    }
}
