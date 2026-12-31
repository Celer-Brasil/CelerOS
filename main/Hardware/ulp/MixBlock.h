#pragma once

#include <stdint.h>

// ABI comum ao HP e aos dois RISC-V. So palavras de 32 bits na interface
// RTC. Sem ponteiros para PSRAM, objetos C++ ou callbacks do aplicativo.
enum { MIX_FRAMES = 256, MIX_TRACKS = 4 };
enum { MIX_SQ, MIX_SQ25, MIX_TRI, MIX_SAW, MIX_KICK, MIX_SNARE, MIX_HAT };

typedef struct {
    uint32_t wave, volume, phase, step, age, duration;
} MixVoice;

typedef struct {
    uint32_t count, noise;
    MixVoice voices[MIX_TRACKS];
} MixInput;

typedef struct {
    uint32_t request, done;
    MixInput input;
    int32_t sine[256];
    uint32_t kickStep[256];
    uint32_t samples[MIX_FRAMES / 2];
} MixBlock;

// Cada voz contribui no maximo 512. A soma antes do volume geral cabe
// em int16_t. O HP ainda pode aplicar mudancas de volume e efeitos na hora.
static inline void mixRenderTo(MixBlock* block, uint32_t* samples) {
    MixInput* in = &block->input;
    int16_t sum[MIX_FRAMES];
    uint32_t noise = in->noise;
    for (uint32_t i = 0; i < MIX_FRAMES; ++i) sum[i] = 0;
    for (uint32_t t = 0; t < in->count; ++t) {
        const MixVoice v = in->voices[t];
        uint32_t ph = v.phase;
        const int32_t vol = (int32_t)v.volume;
        // Escolher o timbre POR VOZ evita ate 1024 switches por bloco.
        // A onda quadrada dispensa o produto e a divisao por 256.
        if (v.wave <= MIX_SQ25) {
            uint32_t limit = v.wave == MIX_SQ ? 0x80000000u : 0x40000000u;
            for (uint32_t i = 0; i < MIX_FRAMES; ++i) {
                ph += v.step;
                sum[i] += ph < limit ? vol : -vol;
            }
        } else if (v.wave <= MIX_SAW) {
            for (uint32_t i = 0; i < MIX_FRAMES; ++i) {
                ph += v.step;
                int32_t p = (int32_t)(ph >> 24);
                int32_t s = v.wave == MIX_SAW ? p * 2 - 256 :
                            p < 128 ? p * 4 - 256 : 768 - p * 4;
                sum[i] += s * vol / 256;
            }
        } else {
            // Incrementar quociente e resto e exato, inclusive na ultima
            // amostra. A menor duracao e 800 amostras a 16 kHz.
            uint32_t x = v.age * 256 / v.duration;
            uint32_t rem = v.age * 256 - x * v.duration;
            for (uint32_t i = 0; i < MIX_FRAMES && x < 256; ++i) {
                int32_t env = 256 - (int32_t)x;
                int32_t s;
                if (v.wave == MIX_KICK) {
                    ph += block->kickStep[x];
                    s = block->sine[ph >> 24] * (env * env / 256) / 256;
                } else {
                    noise ^= noise << 13;
                    noise ^= noise >> 17;
                    noise ^= noise << 5;
                    int32_t r = (int32_t)(noise >> 24) - 128;
                    if (v.wave == MIX_SNARE) {
                        ph += v.step;
                        s = (r * env / 128 + block->sine[ph >> 24] * env / 256) / 2;
                    } else {
                        s = r * env / 64;
                    }
                }
                sum[i] += s * vol / 256;
                rem += 256;
                if (rem >= v.duration) {
                    rem -= v.duration;
                    ++x;
                }
            }
        }
        in->voices[t].phase = ph;
    }
    in->noise = noise;
    for (uint32_t i = 0; i < MIX_FRAMES; i += 2)
        samples[i / 2] = (uint16_t)sum[i] | ((uint32_t)sum[i + 1] << 16);
}

static inline void mixRender(MixBlock* block) {
    mixRenderTo(block, block->samples);
}
