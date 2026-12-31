#pragma once

#include <stdint.h>

namespace celer {

/// Limita a espera do launcher pelo primeiro timer vivo do svchost.
/// Mesma diferenca assinada de timersTick (millis da a volta). Mesmo
/// atrasado, cede ao FreeRTOS por pelo menos um tick.
template <typename Slot>
int timerDelayMs(const Slot* slots, uint16_t active, uint32_t now, int limit) {
    for (unsigned bits = active; bits; bits &= bits - 1) {
        const unsigned i = __builtin_ctz(bits);
        const int32_t left = (int32_t)(slots[i].nextFire - now);
        if (left <= 1) return 1;
        if (left < limit) limit = left;
    }
    return limit;
}

}  // namespace celer
