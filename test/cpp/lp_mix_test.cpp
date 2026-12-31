// Mesmo nucleo C do RISC-V. Simula resposta em dia, atrasada e ausente.
// g++ -std=c++17 -O2 test/cpp/lp_mix_test.cpp -o /tmp/lp_mix && /tmp/lp_mix
#include "../../main/Hardware/LpMix.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>

int main() {
    std::mt19937 gen(895);
    MixBlock mem{};
    uint32_t ram[MIX_FRAMES / 2];
    unsigned hits = 0, blocks = 0, stale = 0, queued = 0;
    LpMix::Lookahead ahead{};
    for (uint32_t rate : {16000u, 44100u}) {
        const bool direct = rate == 16000;
        LpMix::Pipeline pipe(mem, direct ? ram : nullptr);
        for (unsigned pass = 0; pass < 100; ++pass) {
            MusicEngine::Song song{};
            song.nTracks = 4;
            song.loops = 2;
            song.bpm = 60 + gen() % 141;
            for (int i = 0; i < 4; ++i) {
                auto& tr = song.tracks[i];
                tr.wave = i;
                tr.drum = (i == 3 && pass % 5) || (i == 2 && pass % 7 == 0);
                tr.vol = pass % 3 ? 100 : gen() % 101;
                tr.count = 6;
                for (int j = 0; j < tr.count; ++j) {
                    uint8_t midi = tr.drum ? 36 + j % 3 * 3 : 1 + gen() % 96;
                    tr.notes[j] = {(uint8_t)(gen() % 5 ? midi : 0), (uint8_t)(1 + gen() % 3)};
                }
            }
            MusicEngine::Compiled c{};
            assert(MusicEngine::compile(song, rate, c));
            MusicEngine::Renderer ref, test;
            ref.reset(&c, 100);
            if (pass % 2) ref.seek(gen() % c.loopSamples);
            test = ref;
            pipe.init(rate);
            const bool buffered = !direct && pass % 2 == 0;
            ahead.reset(rate);
            while (ref.pos < c.totalSamples) {
                int16_t expected[MIX_FRAMES], got[MIX_FRAMES];
                ref.master = test.master = (gen() % 101) * 200;
                ref.render(expected, MIX_FRAMES);
                bool late = false;
                bool ready = buffered && ahead.take(test, got);
                if (!ready && pipe.busy() && gen() % 4) {
                    if (direct) mixRenderTo(&mem, ram);
                    else mixRender(&mem);
                    mem.done = mem.request;
                    late = true;
                }
                if (ready) ++queued;
                else if (pipe.take(test, got)) ++hits;
                else {
                    if (late) ++stale;
                    test.render(got, MIX_FRAMES);
                }
                ++blocks;
                assert(memcmp(expected, got, sizeof got) == 0);
                assert(test.pos == ref.pos && test.loopStart == ref.loopStart && test.noise == ref.noise);
                assert(memcmp(ref.phase, test.phase, sizeof ref.phase) == 0);
                assert(memcmp(ref.freqStep, test.freqStep, sizeof ref.freqStep) == 0);
                assert(memcmp(ref.idx, test.idx, sizeof ref.idx) == 0);
                if (!ready && !pipe.busy()) {
                    if (buffered) ahead.schedule(test, pipe);
                    else pipe.submit(test);
                }
                if (pipe.busy()) assert(!pipe.submit(test));
            }
        }
    }
    assert(hits > blocks / 4 && stale > 100 && queued > 100);
    printf("LP mix OK: %u blocos, %u no LP, %u na fila, %u atrasados descartados\n",
           blocks, hits, queued, stale);
}
