/**
 * @file TinflRom.c
 * @brief tinfl da ROM no lugar da copia do LovyanGFX (ESP32 sem PSRAM).
 *
 * AppZip, PNG e o delta de OTA chamam lgfx_tinfl_decompress, 4 KB de codigo no
 * slot OTA da CYD. A ROM do ESP32 traz a mesma funcao do mesmo miniz, com os
 * mesmos argumentos, flags e retornos. So o buffer de bits difere (32 bits na
 * ROM, 64 na copia): a struct da ROM e menor, cabe na que o chamador aloca, e
 * o init das duas so zera m_state, o primeiro campo. O main/CMakeLists.txt
 * redireciona as chamadas para ca (--wrap).
 *
 * Fica fora das placas com PSRAM: a ROM nao tem o contorno do bug de cache do
 * ESP32 rev. 0/1, e essas placas tem slot de sobra.
 */
#include <stddef.h>
#include <stdint.h>

#include "miniz.h"

_Static_assert(offsetof(tinfl_decompressor, m_state) == 0, "tinfl_init zera m_state");
_Static_assert(sizeof(tinfl_decompressor) <= 11000, "maior que a struct do LovyanGFX");

int __wrap_lgfx_tinfl_decompress(void* r, const uint8_t* in, size_t* inLen, uint8_t* outStart,
                                 uint8_t* outNext, size_t* outLen, uint32_t flags) {
    return tinfl_decompress((tinfl_decompressor*)r, in, inLen, outStart, outNext, outLen, flags);
}
