#pragma once

/**
 * @file ServoAlloc.h
 * @brief Alocacao de canais LEDC, conversao de pulso e fase escalonada (hpoint) para servos e PWM.
 *
 * Logica pura (sem dependencia do ESP-IDF) para ser exercitada no host (test/cpp/run_tests.cpp).
 */

#include <stddef.h>
#include <stdint.h>

namespace celer {

constexpr int kServoMax = 8;
constexpr int kServoPeriodUs = 20000;       // 50 Hz
constexpr uint32_t kServoDutyRes = 16384u;  // 14 bits (2^14)
constexpr int kServoMinUs = 400;
constexpr int kServoMaxUs = 2600;

// Converte pulso em microssegundos (clamp 400..2600) para duty de 14 bits
// arredondado ao inteiro mais proximo.
inline constexpr uint32_t servoDuty(int us) {
    if (us < kServoMinUs) us = kServoMinUs;
    if (us > kServoMaxUs) us = kServoMaxUs;
    return (uint32_t)(((uint64_t)(uint32_t)us * kServoDutyRes + (uint64_t)(kServoPeriodUs / 2)) /
                      (uint64_t)kServoPeriodUs);
}

// Fase inicial (hpoint) no periodo de 20 ms: escalona ate 8 servos a cada
// 2,5 ms (2048 ticks de 14 bits) para evitar que todos disparem a borda de
// subida e o pico de corrente no mesmo microssegundo.
inline constexpr uint32_t servoHpoint(int slot) {
    return (uint32_t)(slot & 7) * (kServoDutyRes / 8u);
}

// Monta a lista ordenada de canais LEDC que a placa deixa disponiveis para
// servos: primeiro os livres de perifericos (7 sem backlight PWM, 6 sem
// buzzer LEDC, 5..3 sem LED RGB), por ultimo 0..2 (compartilhados com
// analogWrite via celerLedcClaim). Retorna a contagem (3..8).
inline int buildServoChannels(bool backlightPwm, bool hasSpeakerPin, bool hasRgbLed,
                              uint8_t out[kServoMax]) {
    int n = 0;
    auto add = [&](uint8_t ch) {
        if (n < kServoMax) out[n++] = ch;
    };
    if (!backlightPwm) add(7);
    if (!hasSpeakerPin) add(6);
    if (!hasRgbLed) {
        add(5);
        add(4);
        add(3);
    }
    add(0);
    add(1);
    add(2);
    return n;
}

// Limite de canais disponiveis para analogWrite (8 bits, 5 kHz):
// 0..2 em placas com LED RGB (3..5 sao do LED); 0..5 quando a placa nao tem
// LED RGB (permite ate 3 pontes H de 2 PWM ou 4 motores + 2 auxiliares,
// coordenados com os servos via celerLedcClaim no timer 1).
inline constexpr int analogWriteChannelLimit(bool hasRgbLed) {
    return hasRgbLed ? 3 : 6;
}

// Timer LEDC de cada canal do analogWrite: 0..1 no timer 0; 2..5 no timer 1
// (mesma frequencia 5 kHz/8 bits do LED RGB — nunca encosta no timer 2 dos
// servos/tom nem no timer 3 do backlight).
inline constexpr int analogWriteTimer(int ch) {
    return ch < 2 ? 0 : 1;
}

}  // namespace celer
