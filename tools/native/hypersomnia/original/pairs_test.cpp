// Compare todos os campos do painel do jogador, inclusive visao, historico e camera.
#include "spectator.hpp"
#include "lz4/lz4.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

extern "C" unsigned hyper_call(void *, int, void *);
static Atlas atlas;

int main(int argc, char **argv) {
    assert(argc == 4);
    const bool save = std::string(argv[2]) == "gravar";
    assert(save || std::string(argv[2]) == "comparar");
    std::fstream reference(argv[3], std::ios::binary | (save ? std::ios::out : std::ios::in));
    assert(reference);
    int owner = 0;
    unsigned total = 0;
    for (std::string name : {"fy_minilab", "de_silo", "de_cyberaqua"}) {
        std::ifstream file(std::string(argv[1]) + "/v08_" + name + ".hc", std::ios::binary);
        std::vector<char> data((std::istreambuf_iterator<char>(file)), {});
        assert(LZ4_decompress_safe(data.data(), (char *)&atlas, data.size(), sizeof atlas) == sizeof atlas);
        auto &level = atlas.level;
        level.quota = MaxBots;
        level.seconds = name == "de_cyberaqua" ? 100 : 80;
        for (auto mode : {Defusal, GunFree, GunTeams, PcDefusal}) {
            level.mode = mode;
            for (int side : {0, 1}) {
                level.team = side;
                assert(hyper_call(&owner, 1, &level));
                spectate::Snapshot s{};
                for (int i = 0; i < 2700; ++i) {
                    s.keys = i < 550 ? 0 : i % 180 < 90 ? 81 : i % 180 < 145 ? 82 : 0;
                    s.dx = side ? -540 : 540;
                    s.dy = i % 200 - 100;
                    assert(hyper_call(&owner, spectate::Step, &s));
                    if (save) {
                        reference.write(reinterpret_cast<const char *>(&s), sizeof s);
                    } else {
                        char previous[sizeof s];
                        reference.read(previous, sizeof s);
                        if (!reference || std::memcmp(previous, &s, sizeof s)) {
                            std::fprintf(stderr, "Divergencia %s modo=%d equipe=%d passo=%d\n", name.c_str(),
                                         int(mode), side, i + 1);
                            return 1;
                        }
                    }
                    ++total;
                }
                hyper_call(&owner, -1, nullptr);
            }
        }
    }
    if (!save && reference.peek() != EOF)
        return 1;
    reference.close();
    assert(!reference.fail() && total == 64800);
    std::printf("Pares %u estados %s\n", total, save ? "gravados" : "iguais");
}
