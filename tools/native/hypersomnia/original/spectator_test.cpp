// Compara a camera com o protocolo anterior usando as mesmas entradas no Cosmos.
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
    assert(argc == 2);
    int owner = 0;
    assert(hyper_call(&owner, spectate::Query, nullptr) == spectate::Version);
    unsigned allies = 0, hidden = 0, forward = 0, back = 0, automatic = 0, restored = 0;
    constexpr unsigned Steps = 3700;
    std::vector<feed::Snapshot> frames(Steps);
    for (auto name : {"fy_minilab", "de_silo", "de_cyberaqua"}) {
        std::ifstream file(std::string(argv[1]) + "/v08_" + name + ".hc", std::ios::binary);
        std::vector<char> data((std::istreambuf_iterator<char>(file)), {});
        assert(LZ4_decompress_safe(data.data(), (char *)&atlas, data.size(), sizeof atlas) == sizeof atlas);
        auto &level = atlas.level;
        level.mode = PcDefusal;
        level.seconds = !std::strcmp(name, "de_cyberaqua") ? 100 : 80;
        level.quota = MaxBots;
        for (unsigned run = 0; run < 3; ++run) {
            level.team = run == 1;
            assert(hyper_call(&owner, 1, &level));
            spectate::Snapshot s{};
            for (unsigned i = 0; i < Steps; ++i) {
                const auto before = s.camera;
                s.keys = s.actor[0].hp > 0 ? (run == 1 ? 69 : 74) : 0;
                if (run && before.acceptsInput) {
                    if (i % 30 == 1)
                        s.keys = 16;
                    if (i % 30 == 15)
                        s.keys = 1024;
                }
                assert(hyper_call(&owner, spectate::Step, &s));
                frames[i] = s;
                auto focus = s.camera.index;
                if (focus) {
                    assert(focus < s.actors && s.actor[0].hp <= 0 && !s.summary);
                    const auto &subject = s.actor[focus];
                    assert(bool(s.camera.hideDetails) == (subject.team != s.actor[0].team));
                    if (subject.hp > 0)
                        assert(s.sight.active);
                    if (s.camera.hideDetails)
                        ++hidden;
                    else
                        ++allies;
                    if (!run)
                        ++automatic;
                    if (before.index && focus != before.index) {
                        forward += s.keys == 16;
                        back += s.keys == 1024;
                    }
                }
                if (s.actor[0].hp > 0) {
                    assert(!focus && !s.camera.acceptsInput);
                    restored += before.index != 0;
                }
            }
            hyper_call(&owner, -1, nullptr);
            assert(hyper_call(&owner, 1, &level));
            feed::Snapshot old{};
            for (const auto &frame : frames) {
                old.keys = frame.keys;
                assert(hyper_call(&owner, feed::Step, &old));
                // A mira e a visibilidade seguem o alvo. Todo o resto, inclusive os
                // eventos de dano e os comandos da mochila, deve ser identico.
                constexpr unsigned skip = sizeof(Sight) + 2 * sizeof(int16_t);
                assert(
                    !std::memcmp((const char *)&old + skip, (const char *)&frame + skip, sizeof old - skip));
            }
            hyper_call(&owner, -1, nullptr);
        }
    }
    printf("Espectador %u passos, aliado=%u rival=%u ant=%u prox=%u automatico=%u retorno=%u\n", 9 * Steps,
           allies, hidden, back, forward, automatic, restored);
    assert(allies && hidden && forward && back && automatic && restored);
}
