#pragma once

/**
 * @file ServiceHealth.h
 * @brief Progresso de cada servico e supervisao do relogio sem alocacao.
 */
#include <atomic>
#include <stdint.h>

namespace AppServices {

struct Activity {
    uint32_t callbacks = 0;
    uint32_t lastMs = 0;
    uint32_t worstMs = 0;

    void finish(uint32_t now, uint32_t elapsed) {
        ++callbacks;
        lastMs = now;
        if (elapsed > worstMs) worstMs = elapsed;
    }
};

// O Nucleo roda a cada segundo. A janela tambem vale a partir do boot.
// Segundos monotonicos do esp_timer nao voltam a zero apos 49 dias.
class ClockWatch {
    std::atomic<uint32_t> lastSec{0};
public:
    void noteSuccess(uint32_t nowSec) { lastSec.store(nowSec, std::memory_order_relaxed); }
    bool stale(uint32_t nowSec) const {
        const uint32_t last = lastSec.load(std::memory_order_relaxed);
        return nowSec >= last && nowSec - last >= 15u * 60u;
    }
};

// Nao consultar todos os heaps em cada present() enquanto falta memoria.
struct HeapRetry {
    uint32_t since = 0;
    bool waiting = false;
    void defer(uint32_t now) { since = now; waiting = true; }
    bool ready(uint32_t now) const { return !waiting || now - since >= 1000; }
};

}  // namespace AppServices
