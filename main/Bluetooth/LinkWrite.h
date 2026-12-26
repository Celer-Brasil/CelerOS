#pragma once

/**
 * @file LinkWrite.h
 * @brief Envio de um quadro do CelerLink em transporte nao bloqueante.
 */

#include <stddef.h>
#include <stdint.h>

namespace linkwifi {

// O adaptador retorna bytes aceitos, kWait para WANT_READ/WANT_WRITE e
// zero para desconexao ou falha definitiva. O prazo vale pelo quadro todo.
constexpr int kWait = -1;
constexpr uint32_t kWriteBudgetMs = 8;

template <class Write, class Clock, class Yield>
bool writeFrame(const uint8_t* data, size_t len, Write write, Clock clock, Yield yield) {
    const uint32_t start = clock();
    do {
        const int n = write(data, len);
        if (n == kWait) {
            // Repete com o mesmo ponteiro e tamanho enquanto o TLS espera.
            yield();
        } else {
            if (n <= 0 || (size_t)n > len) return false;
            if ((size_t)n == len) return true;
            data += n;
            len -= n;
        }
    } while ((uint32_t)(clock() - start) < kWriteBudgetMs);
    return false;
}

}  // namespace linkwifi
