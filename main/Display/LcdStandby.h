#pragma once

#include <stdint.h>

/** LCD com PWM e varredura continua. O timeout zero desativa as duas etapas. */
namespace LcdStandby {
constexpr int defaultBrightness = 70;
constexpr uint32_t defaultTimeoutMs = 60000;

constexpr bool dimDue(uint32_t idleMs, uint32_t timeoutMs) {
    return timeoutMs && idleMs >= (timeoutMs < 30000 ? timeoutMs / 2 : 15000);
}

/** Quarto do brilho escolhido, com piso de 5% e escala do driver 0..255. */
constexpr int dimRaw(int brightness) {
    return (brightness < 20 ? 20 : brightness) * 255 / 400;
}
}  // namespace LcdStandby
