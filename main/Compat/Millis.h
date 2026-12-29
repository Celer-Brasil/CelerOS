#pragma once

#include <stdint.h>

/// Tempo desde o boot, com volta a cada 2^32 ms.
uint32_t millis(void);

namespace celer {

/// Equivale a uint32_t(us / 1000) sem divisao de 64 bits no ESP32.
constexpr uint32_t millis32(uint64_t us) {
    // 2^32 us = 4294967 ms + 296 us. Mil blocos completos somam
    // exatamente uma volta do contador. Divide os restos por 8 antes
    // de somar: cabem em 32 bits e 1000 tambem e multiplo de 8.
    const uint32_t blocks = uint32_t(us >> 32) % 1000u;
    return blocks * 4294967u + ((uint32_t(us) >> 3) + blocks * 37u) / 125u;
}

}  // namespace celer
