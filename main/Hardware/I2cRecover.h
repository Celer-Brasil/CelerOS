#pragma once

/**
 * @file I2cRecover.h
 * @brief Politica de recuperacao automatica de barramento I2C travado.
 *
 * Logica pura (sem dependencia do ESP-IDF) para ser exercitada no host.
 * Um NACK comum (dispositivo ausente) NAO dispara reset; somente falhas de
 * barramento/timeout consecutivas (ex.: slave segurando SDA em LOW apos pico
 * de corrente de servo) acionam i2c_master_bus_reset(), com cooldown para
 * evitar tempestade de resets.
 */

#include <stdint.h>

namespace celer {

struct I2cHealth {
    static constexpr uint8_t kThreshold = 2;
    static constexpr int64_t kCooldownUs = 500000;  // 500 ms

    uint8_t consecBusErrors = 0;
    int64_t lastResetUs = -kCooldownUs;
    uint32_t resets = 0;

    void reset() {
        consecBusErrors = 0;
        lastResetUs = -kCooldownUs;
        resets = 0;
    }

    void onSuccess() {
        consecBusErrors = 0;
    }

    // busFault = true apenas para timeout / estado invalido do barramento
    // (NAO para NACK normal de endereco ausente).
    // Retorna true quando o chamador deve executar i2c_master_bus_reset().
    bool onError(bool busFault, int64_t nowUs) {
        if (!busFault) {
            consecBusErrors = 0;
            return false;
        }
        if (consecBusErrors < 255) ++consecBusErrors;
        if (consecBusErrors >= kThreshold && (nowUs - lastResetUs) >= kCooldownUs) {
            consecBusErrors = 0;
            lastResetUs = nowUs;
            ++resets;
            return true;
        }
        return false;
    }
};

}  // namespace celer
