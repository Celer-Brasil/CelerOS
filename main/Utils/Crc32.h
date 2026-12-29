#pragma once

/** @file Crc32.h
 *  @brief CRC incremental comum ao HostLink e a releitura do microSD.
 */
#ifdef ESP_PLATFORM
#include "esp_rom_crc.h"
#else
#include <array>
#endif
#include <cstddef>
#include <cstdint>

namespace celer::checksum {

// Polinomio 0xEDB88320 — mesmo resultado do zlib.crc32 (verificado nos
// testes host), para o celerctl validar com a stdlib do Python.

#ifdef ESP_PLATFORM
// A ROM recebe e devolve o CRC ja complementado, como zlib.crc32.
// Evita uma segunda tabela de 1 KiB no slot OTA.
inline uint32_t crc32(const uint8_t* d, size_t n, uint32_t crc = 0) {
    return esp_rom_crc32_le(crc, d, n);
}
#else
namespace detail {

constexpr std::array<uint32_t, 256> makeCrcTable() {
    std::array<uint32_t, 256> t{};
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        t[i] = c;
    }
    return t;
}

// inline: uma copia so no binario (sem inline cada TU que inclui o header
// ganhava a SUA tabela de 1 KB no flash — o CYD carregava duas)
inline constexpr auto kCrcTable = makeCrcTable();

}  // namespace detail

// crc=0 inicia; o retorno alimenta a proxima chamada (crc32(a||b))
inline uint32_t crc32(const uint8_t* d, size_t n, uint32_t crc = 0) {
    crc ^= 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) crc = detail::kCrcTable[(crc ^ d[i]) & 0xFFu] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

#endif

}  // namespace celer::checksum
