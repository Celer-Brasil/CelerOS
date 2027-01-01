#include "LpGame.h"
#include "LpOwner.h"
#include "esp_heap_caps.h"
#include "ulp_game.h"
#include "ulp_lp_core.h"
#include <cstring>

extern const uint8_t gameStart[] asm("_binary_ulp_game_bin_start");
extern const uint8_t gameEnd[] asm("_binary_ulp_game_bin_end");
static_assert(sizeof(CelerAgent) == 16);

LpGame::LpGame(CelerAppFrameSwarm& api) {
    api.swarmAbi = CELER_APP_SWARM_V1;
    api.swarmCtx = this;
    api.submit = submit;
    api.take = take;
    api.stop = stop;
}

LpGame::~LpGame() { stopUnchecked(); }

bool LpGame::start() {
    if (!LpOwner::claim()) return false;
    constexpr size_t bytes = (CELER_SWARM_MAX + CELER_SWARM_BATCH) * sizeof(CelerAgent);
    constexpr unsigned caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT;
    buffer = static_cast<CelerAgent*>(heap_caps_malloc(bytes, caps));
    if (buffer && ulp_lp_core_load_binary(gameStart, gameEnd-gameStart) == ESP_OK) {
        ulp_game_src = uintptr_t(buffer);
        ulp_game_dst = uintptr_t(buffer + CELER_SWARM_MAX);
        ulp_game_request = ulp_game_done = 0;
        ulp_lp_core_cfg_t cfg = {};
        cfg.wakeup_source = ULP_LP_CORE_WAKEUP_SOURCE_HP_CPU;
        if (ulp_lp_core_run(&cfg) == ESP_OK) return true;
        ulp_lp_core_stop();
    }
    heap_caps_free(buffer);
    buffer = nullptr;
    LpOwner::release();
    return false;
}

void LpGame::stopUnchecked() {
    if (!buffer) return;
    ulp_lp_core_stop();
    heap_caps_free(buffer);
    buffer = nullptr;
    pending = 0;
    LpOwner::release();
}

void LpGame::stopSession() {
    if (owner != xTaskGetCurrentTaskHandle()) return;
    stopUnchecked();
}

uint32_t LpGame::submitBatch(const CelerAgent* src, unsigned n, unsigned reqBatch) {
    if (owner != xTaskGetCurrentTaskHandle() || !src || !reqBatch || reqBatch > n ||
        reqBatch > CELER_SWARM_BATCH || n > CELER_SWARM_MAX) return 0;
    if (!buffer && !start()) return 0;
    // Nao reciclar a entrada de um lote atrasado. O HP pode seguir sozinho.
    if (pending && __atomic_load_n(&ulp_game_done, __ATOMIC_ACQUIRE) != pending) return 0;
    memcpy(buffer, src, n * sizeof(CelerAgent));
    ulp_game_count = n;
    ulp_game_batch = batch = reqBatch;
    if (!++serial) ++serial;
    pending = serial;
    __atomic_store_n(&ulp_game_request, pending, __ATOMIC_RELEASE);
    return pending;
}

int LpGame::takeBatch(uint32_t id, CelerAgent* dst, unsigned reqBatch) {
    if (owner != xTaskGetCurrentTaskHandle() || !dst || !id || id != pending ||
        reqBatch != batch || __atomic_load_n(&ulp_game_done, __ATOMIC_ACQUIRE) != id) return 0;
    memcpy(dst, buffer + CELER_SWARM_MAX, reqBatch * sizeof(CelerAgent));
    pending = 0;
    return 1;
}

void LpGame::stop(void* ctx) {
    static_cast<LpGame*>(ctx)->stopSession();
}

uint32_t LpGame::submit(void* ctx, const CelerAgent* src, unsigned n, unsigned reqBatch) {
    return static_cast<LpGame*>(ctx)->submitBatch(src, n, reqBatch);
}

int LpGame::take(void* ctx, uint32_t id, CelerAgent* dst, unsigned reqBatch) {
    return static_cast<LpGame*>(ctx)->takeBatch(id, dst, reqBatch);
}
