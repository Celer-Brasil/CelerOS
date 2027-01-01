#include "LpMix.h"
#include "LpOwner.h"

#include "AudioPlayer.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstring>
#include <new>

#include "sdkconfig.h"
#include "esp_attr.h"
#include "ulp_mix.h"
#if CONFIG_ULP_COPROC_TYPE_LP_CORE
#include "ulp_lp_core.h"
#else
#include "ulp_riscv.h"
#include "ulp_common.h"
#endif

extern const uint8_t binaryStart[] asm("_binary_ulp_mix_bin_start");
extern const uint8_t binaryEnd[] asm("_binary_ulp_mix_bin_end");
// O IDF exporta um vetor de palavras. Verificar o tamanho da ABI entre os ELFs.
static_assert(sizeof(ulp_mix_block) == sizeof(MixBlock));

namespace LpMix {
namespace {
bool running = false;
unsigned late = 0;
#if CONFIG_ULP_COPROC_TYPE_RISCV
EXT_RAM_BSS_ATTR Lookahead ahead;
#endif
#if CONFIG_ULP_COPROC_TYPE_LP_CORE && !CONFIG_ULP_LP_CORE_MEMPROT
// O LP escreve o resultado diretamente na SRAM interna. Ler 128 palavras
// pela ponte RTC no caminho quente custa mais que sintetizar no proprio HP.
static uint32_t pcm[MIX_FRAMES / 2];
Pipeline pipeline(*reinterpret_cast<MixBlock*>(ulp_mix_block), pcm);
#else
Pipeline pipeline(*reinterpret_cast<MixBlock*>(ulp_mix_block));
#endif

void halt() {
#if CONFIG_ULP_COPROC_TYPE_LP_CORE
    ulp_lp_core_stop();
#else
    ulp_riscv_halt();  // desarma tambem o timer de partida
#endif
}
}  // namespace

void stop() {
    if (!running) return;
    halt();
    running = false;
    LpOwner::release();
}

bool start(uint32_t rate) {
    stop();
    if (!LpOwner::claim()) return false;
    const size_t size = binaryEnd - binaryStart;
#if CONFIG_ULP_COPROC_TYPE_LP_CORE
    if (ulp_lp_core_load_binary(binaryStart, size) != ESP_OK) {
        LpOwner::release();
        return false;
    }
#if !CONFIG_ULP_LP_CORE_MEMPROT
    ulp_mix_dest = (uintptr_t)pcm;
#endif
    ulp_lp_core_cfg_t cfg = {};
    cfg.wakeup_source = ULP_LP_CORE_WAKEUP_SOURCE_HP_CPU;
#else
    if (rate == 44100) ahead.reset(rate);
    if (ulp_riscv_load_binary(binaryStart, size) != ESP_OK ||
        ulp_set_wakeup_period(0, 1000) != ESP_OK) {
        LpOwner::release();
        return false;
    }
#endif
    pipeline.init(rate);
    late = 0;
#if CONFIG_ULP_COPROC_TYPE_LP_CORE
    running = ulp_lp_core_run(&cfg) == ESP_OK;
#else
    running = ulp_riscv_run() == ESP_OK;
#endif
    if (!running) {
        halt();
        LpOwner::release();
    }
    return running;
}

bool render(MusicEngine::Renderer& r, int16_t* dst) {
#if CONFIG_ULP_COPROC_TYPE_RISCV
    if (running && r.c->rate == 44100 && ahead.take(r, dst)) return false;
#endif
    bool hit = running && pipeline.take(r, dst);
    if (hit) {
        late = 0;
    } else {
        if (running && pipeline.busy() && ++late >= 12) stop();
        r.render(dst, MIX_FRAMES);
    }
    if (running && !pipeline.busy()) {
#if CONFIG_ULP_COPROC_TYPE_RISCV
        if (r.c->rate == 44100) ahead.schedule(r, pipeline);
        else
#endif
        pipeline.submit(r);
    }
    return hit;
}

bool benchmark(uint32_t rate, Stats& stats) {
    if ((rate != 16000 && rate != 44100) || !AudioPlayer::acquireOutput()) return false;
    struct Buffers {
        MusicEngine::Song song;
        MusicEngine::Compiled compiled;
        MixBlock local;
        int16_t ref[MIX_FRAMES], result[MIX_FRAMES], control[MIX_FRAMES];
    };
    auto* b = new (std::nothrow) Buffers{};
    if (!b) {
        AudioPlayer::releaseOutput();
        return false;
    }
    // Vetor sintetico, sem saida de audio. Quatro vozes, transicoes e
    // tres tipos de percussao. A referencia roda enquanto o LP trabalha.
    stats = {};
    b->song.nTracks = MIX_TRACKS;
    for (int t = 0; t < MIX_TRACKS; ++t) {
        auto& v = b->song.tracks[t];
        v.wave = t;
        v.drum = t == 3;
        v.count = 4;
        for (int i = 0; i < 4; ++i)
            v.notes[i] = {(uint8_t)(v.drum ? 36 + 3 * i : 45 + t), 2};
    }
    MusicEngine::compile(b->song, rate, b->compiled);
    MusicEngine::Renderer ref, test, control;
    ref.reset(&b->compiled, 80);
    test.reset(&b->compiled, 80);
    control.reset(&b->compiled, 80);
    Pipeline local(b->local);
    local.init(rate);
    int64_t startUs = esp_timer_get_time();
    bool ok = start(rate);
    stats.setupUs = esp_timer_get_time() - startUs;
    if (ok) {
        TickType_t base = xTaskGetTickCount();
        for (uint32_t n = 1; n <= 96; ++n) {
            int64_t a = esp_timer_get_time();
            ref.render(b->ref, MIX_FRAMES);
            int64_t mid = esp_timer_get_time();
            stats.hits += render(test, b->result);
            stats.parallelUs += esp_timer_get_time() - mid;
            stats.referenceUs += mid - a;
            // Controle: mesmo algoritmo inteiro, executado inteiramente no HP.
            int64_t cpu = esp_timer_get_time();
            if (local.submit(control)) {
                mixRender(&b->local);
                b->local.done = b->local.request;
                local.take(control, b->control);
            } else {
                control.render(b->control, MIX_FRAMES);
            }
            stats.localUs += esp_timer_get_time() - cpu;
            stats.blocks++;
            if (memcmp(b->ref, b->control, sizeof b->ref) != 0 ||
                memcmp(b->ref, b->result, sizeof b->ref) != 0 || ref.noise != test.noise ||
                memcmp(ref.phase, test.phase, sizeof ref.phase) != 0) ++stats.errors;
            const TickType_t due = n * MIX_FRAMES * configTICK_RATE_HZ / rate;
            const TickType_t elapsed = xTaskGetTickCount() - base;
            if (elapsed < due) vTaskDelay(due - elapsed);
        }
        stop();
    }
    delete b;
    AudioPlayer::releaseOutput();
    return ok;
}
}  // namespace LpMix
