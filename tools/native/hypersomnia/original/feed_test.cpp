// O historico e somente de leitura. Compare dois jogos com os mesmos comandos.
#include "knockouts.hpp"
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
    assert(argc == 2);
    int owner = 0;
    unsigned samples = 0, expirations = 0;
    std::vector<gait::Snapshot> expected(2700);
    for (std::string map : {"fy_minilab", "de_silo", "de_cyberaqua"}) {
        std::ifstream file(std::string(argv[1]) + "/v08_" + map + ".hc", std::ios::binary);
        std::vector<char> data((std::istreambuf_iterator<char>(file)), {});
        assert(LZ4_decompress_safe(data.data(), (char *)&atlas, data.size(), sizeof atlas) == sizeof atlas);
        auto &level = atlas.level;
        level.quota = MaxBots;
        for (auto mode : {GunFree, PcDefusal}) {
            level.mode = mode;
            level.seconds = map == "de_cyberaqua" ? 100 : 80;
            assert(hyper_call(&owner, 1, &level));
            gait::Snapshot old{};
            for (auto &dest : expected) {
                assert(hyper_call(&owner, gait::Step, &old));
                dest = old;
            }
            hyper_call(&owner, -1, nullptr);
            assert(hyper_call(&owner, 1, &level));
            feed::Snapshot frame{};
            unsigned streak = 0;
            feed::Entry latest{};
            for (const auto &dest : expected) {
                assert(hyper_call(&owner, feed::Step, &frame));
                assert(!std::memcmp(&frame, &dest, sizeof dest));
                auto &events = frame.recent;
                if (events.count) {
                    auto &entry = events.entries[0];
                    if (std::memcmp(&entry, &latest, sizeof latest)) {
                        latest = entry;
                        streak = 0;
                    }
                    ++streak;
                    ++samples;
                } else {
                    if (streak >= 8 * Hz - 1 && streak <= 8 * Hz)
                        ++expirations;
                    streak = 0;
                }
            }
            hyper_call(&owner, -1, nullptr);
        }
    }
    printf("Historico 16200 estados identicos, passos com avisos=%u expiracoes de 8s=%u\n", samples,
           expirations);
    assert(samples && expirations);
}
