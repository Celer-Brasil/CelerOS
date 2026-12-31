#pragma once

#include <stdint.h>
#include <stddef.h>
#include "sdkconfig.h"

namespace MemoryManager {

/// Medidas de uma unica classe de memoria. O maior bloco ja considera o TLSF.
struct Region {
    uint32_t free, largest;
    unsigned fragmentation() const {
        return free && largest < free ? (uint64_t)(free - largest) * 100 / free : 0;
    }
    const char* reason(size_t bytes) const {
        return free < bytes ? "capacidade" : largest < bytes ? "fragmentacao" : "alinhamento/outro";
    }
};

/// A suspensao por pressao nunca equivale a uma parada manual.
struct Pause {
    uint32_t since = 0;
    bool active = false;
    bool due(uint32_t now, bool foreground) const {
        return active && !foreground && now - since >= 15000;
    }
    bool resume(uint32_t now, Region ram) {
        since = now;
        if (ram.free < 128 * 1024 || ram.largest < 32 * 1024) return false;
        active = false;
        return true;
    }
};

/// Uma chamada periodica tambem pode executar trabalho. So parar entre giros.
inline bool eligible(bool restartable, bool running, bool pending, uint32_t idleMs) {
    return restartable && running && !pending && idleMs >= 10000;
}

#if CONFIG_SPIRAM
struct Stats {
    Region internal, external;
    uint32_t attempts, recovered, pauses;
};
Stats stats();
Region psram();
/// Executar apenas no contexto do app, fora de callbacks do alocador.
void reclaim(const char* operation, size_t bytes, unsigned alignment);
void result(bool success);
#endif

template<class Allocate>
auto retry(const char* operation, size_t bytes, unsigned alignment, Allocate allocate) {
    auto p = allocate();
#if CONFIG_SPIRAM
    if (!p) {
        reclaim(operation, bytes, alignment);
        p = allocate();
        result(p != nullptr);
    }
#endif
    return p;
}
}  // namespace MemoryManager
