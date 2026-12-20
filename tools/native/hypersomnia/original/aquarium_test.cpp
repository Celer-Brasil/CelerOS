#include "aquarium_frame.hpp"
#include "lz4/lz4.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <vector>

extern "C" unsigned hyper_call(void *, int, void *);
static Atlas atlas;
int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    std::ofstream trace;
    if (argc == 3) {
        trace.open(argv[2], std::ios::binary);
        assert(trace);
    }
    int owner = 0;
    assert(hyper_call(&owner, aquarium::Query, nullptr) == aquarium::Version);
    for (bool lab : {true, false}) {
        std::ifstream file(std::string(argv[1]) + (lab ? "/v08_fy_minilab.hc" : "/v08_de_cyberaqua.hc"),
                           std::ios::binary);
        std::vector<char> data((std::istreambuf_iterator<char>(file)), {});
        assert(LZ4_decompress_safe(data.data(), reinterpret_cast<char *>(&atlas), data.size(),
                                   sizeof atlas) == sizeof atlas);
        auto &l = atlas.level;
        l.mode = PcDefusal;
        l.quota = 6;
        l.seconds = lab ? 80 : 100;
        assert(hyper_call(&owner, aquarium::Open, &l));
        aquarium::Snapshot s{};
        unsigned changed[40]{}, moved[40]{};
        int maxX = 0, maxY = 0;
        using Counts = std::array<unsigned, 6>;
        const Counts expected = lab ? Counts{12, 8, 0, 6, 4, 4} : Counts{12, 8, 6, 6, 4, 4};
        for (int i = 0; i < 1500; ++i) {
            const auto before = s.water;
            assert(hyper_call(&owner, aquarium::Step, &s));
            assert(s.water.count == (lab ? 34 : 40));
            Counts counts{};
            for (unsigned j = 0; j < s.water.count; ++j) {
                auto &p = s.water.fish[j];
                assert(p.kind < 6 && p.image < (p.kind < 3 ? 8 : p.kind == 3 ? 14 : 12));
                ++counts[p.kind];
                if (lab)
                    assert((p.y > 1536) == (p.kind == 1 || p.kind == 5));
                maxX = std::max(maxX, std::abs(p.x - (lab ? 3328 : 5064)));
                maxY = std::max(maxY, std::abs(p.y - (lab ? (p.y < 1536 ? 544 : 2528) : 3712)));
                if (i) {
                    const auto &q = before.fish[j];
                    assert(q.kind == p.kind);
                    changed[j] += q.image != p.image;
                    moved[j] += q.x != p.x || q.y != p.y;
                }
            }
            assert(counts == expected);
            if (argc == 3)
                assert(trace.write(reinterpret_cast<const char *>(&s.water), sizeof s.water));
        }
        printf("Aquario %u peixes max %d %d primeiro moveu %u mudou %u\n", s.water.count, maxX, maxY,
               moved[0], changed[0]);
        assert(maxX <= 384 && maxY <= (lab ? 192 : 384));
        for (unsigned j = 0; j < s.water.count; ++j)
            assert(changed[j] > 100 && moved[j] > 1200);
        hyper_call(&owner, -1, nullptr);
    }
}
