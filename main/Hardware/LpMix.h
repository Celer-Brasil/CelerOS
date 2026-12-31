#pragma once

#include "MusicEngine.h"
#include "ulp/MixBlock.h"

namespace LpMix {

// Um bloco adiantado. O Renderer oficial so avanca se a resposta chegou
// no prazo. A task de audio e a unica dona deste estado no firmware.
class Pipeline {
public:
    explicit Pipeline(MixBlock& shared, uint32_t* output = nullptr)
        : block(shared), samples(output ? output : shared.samples) {}

    void init(uint32_t rate) {
        pending = false;
        seq = 0;
        block.request = block.done = 0;
        for (uint32_t x = 0; x < 256; ++x) {
            block.sine[x] = MusicEngine::Renderer::sinTbl(x << 24);
            // Mesmo passo de drumSample: (40 + 70 * (256-x)/256) * 2^32 / rate.
            block.kickStep[x] = (uint32_t)(((28160ULL - 70 * x) << 24) / rate);
        }
    }

    // Transicoes, ataque, release, seek e virada de loop ficam no HP.
    // Em trechos estaveis basta enviar fase e parametros de cada voz.
    bool submit(const MusicEngine::Renderer& r) {
        if (pending) return false;
        const auto& c = *r.c;
        const uint32_t at = r.pos - r.loopStart;
        if (r.pos + MIX_FRAMES > c.totalSamples || at + MIX_FRAMES > c.loopSamples)
            return false;
        MixInput in = {};
        in.noise = r.noise;
        bool noiseUsed = false;
        for (int t = 0; t < c.nTracks; ++t) {
            const auto& tr = c.tracks[t];
            if (r.idx[t] >= tr.count) continue;
            const auto& e = tr.evs[r.idx[t]];
            if (at + MIX_FRAMES <= e.start) continue;
            if (at <= e.start || at + MIX_FRAMES > e.end) return false;
            MixVoice v = {tr.wave, tr.vol, r.phase[t], r.freqStep[t], at - e.start, 0};
            if (!tr.drum) {
                if (!v.step || v.age < c.rate / 500 ||
                    e.end - (at + MIX_FRAMES - 1) < c.rate / 250) return false;
            } else {
                v.wave = e.midi <= 36 ? MIX_KICK : e.midi <= 41 ? MIX_SNARE : MIX_HAT;
                v.duration = v.wave == MIX_KICK ? c.rate / 5 :
                             v.wave == MIX_SNARE ? c.rate * 9 / 50 : c.rate / 20;
                if (v.age >= v.duration) continue;
                if (v.wave != MIX_KICK) {
                    // O original intercala o ruido compartilhado por amostra.
                    if (noiseUsed) return false;
                    noiseUsed = true;
                    if (v.wave == MIX_SNARE) v.step = (uint32_t)((190ULL << 32) / c.rate);
                }
            }
            track[in.count] = t;
            in.voices[in.count++] = v;
        }
        if (!in.count) return false;
        block.input = in;
        position = r.pos;
        pending = true;
        __atomic_store_n(&block.request, ++seq, __ATOMIC_RELEASE);
        return true;
    }

    bool take(MusicEngine::Renderer& r, int16_t* dst) {
        if (!pending || __atomic_load_n(&block.done, __ATOMIC_ACQUIRE) != seq) return false;
        pending = false;
        if (position != r.pos) return false;  // o HP ja calculou este bloco
        for (uint32_t i = 0; i < MIX_FRAMES; i += 2) {
            uint32_t pair = samples[i / 2];
            dst[i] = scale((int16_t)pair, r.master);
            dst[i + 1] = scale((int16_t)(pair >> 16), r.master);
        }
        advance(r);
        return true;
    }

    bool prepareLocal(MusicEngine::Renderer& preview) {
        if (!submit(preview)) return false;
        mixRender(&block);
        block.done = block.request;
        advance(preview);
        return true;
    }

    bool busy() const { return pending; }

private:
    void advance(MusicEngine::Renderer& r) const {
        r.noise = block.input.noise;
        for (uint32_t i = 0; i < block.input.count; ++i)
            r.phase[track[i]] = block.input.voices[i].phase;
        r.pos += MIX_FRAMES;
    }
    static int16_t scale(int32_t sample, int32_t master) {
        int32_t v = sample * master / 1024;
        return (int16_t)(v > 24000 ? 24000 : v < -24000 ? -24000 : v);
    }

    MixBlock& block;
    const uint32_t* samples;
    uint32_t position = 0, seq = 0;
    bool pending = false;
    uint8_t track[MIX_TRACKS] = {};
};
static_assert(MusicEngine::kMaxTracks == MIX_TRACKS);
static_assert(int(MusicEngine::kWaveSq) == MIX_SQ && int(MusicEngine::kWaveSq25) == MIX_SQ25 &&
              int(MusicEngine::kWaveTri) == MIX_TRI && int(MusicEngine::kWaveSaw) == MIX_SAW);

// A 44,1 kHz o ULP mais lento precisa de tres intervalos de I2S. O HP
// calcula os dois blocos intermediarios e adianta apenas uma copia do
// estado. O master e os efeitos continuam mudando a cada 256 amostras.
struct Lookahead {
    MixBlock buffers[2];
    Pipeline slots[2] = {Pipeline(buffers[0]), Pipeline(buffers[1])};
    unsigned head = 0, count = 0;

    void reset(uint32_t rate) {
        head = count = 0;
        for (auto& slot : slots) slot.init(rate);
    }

    void schedule(const MusicEngine::Renderer& r, Pipeline& lp) {
        MusicEngine::Renderer preview = r;
        head = count = 0;
        while (count < 2 && slots[count].prepareLocal(preview)) ++count;
        lp.submit(preview);
    }

    bool take(MusicEngine::Renderer& r, int16_t* dst) {
        return head < count && slots[head++].take(r, dst);
    }
};

/** A guarda AudioPlayer::acquireOutput cobre toda a vida do coprocessador. */
bool start(uint32_t rate);
void stop();
bool render(MusicEngine::Renderer& r, int16_t* dst);

struct Stats {
    uint32_t blocks = 0, hits = 0, errors = 0;
    uint32_t setupUs = 0, referenceUs = 0, parallelUs = 0, localUs = 0;
};

/** Ensaio silencioso dos tres caminhos na cadencia do I2S. */
bool benchmark(uint32_t rate, Stats& stats);
}  // namespace LpMix
