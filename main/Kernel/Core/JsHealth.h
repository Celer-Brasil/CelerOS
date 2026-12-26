#pragma once

#include <stdint.h>

namespace celer {

/// Janela do executor por heap. Um timeout fica travado ate a proxima
/// entrada do host. O instante zero tambem e valido no wrap de millis().
struct ExecWindow {
    uint32_t start = 0;
    bool armed = false;
    bool expired = false;

    void renew(uint32_t now) {
        start = now;
        armed = true;
        expired = false;
    }

    bool timeout(uint32_t now, uint32_t limit) {
        if (!armed) renew(now);
        if (now - start > limit) expired = true;
        return expired;
    }
};

/// Blocos do Duktape do app, do create_heap ao destroy_heap. O svchost
/// tem outro udata e nao interfere no pico nem nas falhas da sessao.
struct AppMemory {
    uint32_t live = 0;
    uint32_t peak = 0;
    uint32_t failures = 0;

    void allocated() {
        if (++live > peak) peak = live;
    }
    void released() { --live; }
};

}  // namespace celer
