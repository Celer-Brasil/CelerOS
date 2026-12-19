#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace BtAudio {
/** PCM interativo. Ao acordar o radio ou sair de congestionamento, manter
 * apenas os ultimos 32 ms. A margem ate 64 ms absorve o jitter de quadros. */
inline size_t staleSamples(size_t pending, uint32_t rate) {
    return pending > rate * 64 / 1000 ? pending - rate * 32 / 1000 : 0;
}

/** Tentativas de boot limitadas. A primeira acao manual cancela a agenda. */
struct Reconnect {
    int left = 3;
    int64_t next = 5000000;
    bool due(int64_t now) const { return left && now >= next; }
    void attempted(int64_t now) {
        --left;
        next = now + (left == 2 ? 25000000 : 60000000);
    }
    void cancel() { left = 0; }
};

/** O enlace pode continuar pronto sem codificar silencio. Tempos em us. */
struct Media {
    enum Phase { Paused, Starting, Playing, Suspending };
    Phase phase = Paused;
    int64_t next = 0;

    void started(int64_t now) {
        phase = Playing;
        next = now + 1200000;
    }
    void paused() { phase = Paused; next = 0; }
    // Sair de sniff levou 1,33 s nos Buds. O limite curto so vale
    // depois do START, para detectar o codec parado com a fila cheia.
    int64_t writeTimeout() const { return phase == Playing ? 900000 : 5000000; }
    bool requestStart(int64_t now) {
        if (phase == Playing || now < next) return false;
        phase = Starting;
        next = now + 2500000;
        return true;
    }
    bool requestPause(int64_t now, size_t queued) {
        if (phase != Playing || queued || now < next) return false;
        phase = Suspending;
        next = now + 500000;
        return true;
    }
};

/** Conversao incremental de PCM16 estereo. A fase atravessa blocos de tamanho variavel. */
struct Converter {
    uint32_t src = 0, dst = 0, phase = 0;
    int16_t last[2] = {};
    bool first = true;

    template<class Emit>
    bool convert(const void* input, size_t bytes, Emit emit) {
        if (!src || !dst || bytes % 4) return false;
        auto p = static_cast<const uint8_t*>(input);
        for (size_t i = 0; i < bytes; i += 4) {
            int16_t v[2];
            memcpy(v, p + i, 4);
            if (src == dst) {
                if (!emit(v[0], v[1])) return false;
                continue;
            }
            if (first) { memcpy(last, v, 4); first = false; }
            while (phase < dst) {
                auto sample = [&](int c) {
                    return int16_t(last[c] + int64_t(v[c] - last[c]) * phase / dst);
                };
                if (!emit(sample(0), sample(1))) return false;
                phase += src;
            }
            phase -= dst;
            memcpy(last, v, 4);
        }
        return true;
    }
};
} // namespace BtAudio
