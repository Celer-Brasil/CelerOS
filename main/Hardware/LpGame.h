#pragma once
#include "../../tools/native/common/celer_app.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/** Sessao APP1 ou CIO1. O LP so parte no primeiro lote, sem abrir o dispositivo de audio. */
class LpGame {
public:
    LpGame() = default;
    explicit LpGame(CelerAppFrameSwarm& api);
    ~LpGame();
    LpGame(const LpGame&) = delete;
    LpGame& operator=(const LpGame&) = delete;
    uint32_t submitBatch(const CelerAgent* src, unsigned n, unsigned batch);
    int takeBatch(uint32_t id, CelerAgent* dst, unsigned batch);
    void stopSession();
private:
    bool start();
    void stopUnchecked();
    static void stop(void*);
    static uint32_t submit(void*, const CelerAgent*, unsigned, unsigned);
    static int take(void*, uint32_t, CelerAgent*, unsigned);
    TaskHandle_t owner = xTaskGetCurrentTaskHandle();
    CelerAgent* buffer = nullptr;
    uint32_t serial = 0, pending = 0;
    unsigned batch = 0;
};
