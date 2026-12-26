#pragma once
/**
 * @file TlsReserve.h
 * @brief Bloco contiguo guardado para os buffers do TLS (placas sem PSRAM).
 *
 * O TLS pede 16,7 KB + 4,4 KB contiguos. Com um app grande aberto ha RAM
 * livre, mas em pedacos: todo https falhava com 0x7002 (ssl_setup -0x008D).
 */
#include "sdkconfig.h"

namespace TlsReserve {
#if CONFIG_MBEDTLS_CUSTOM_MEM_ALLOC
void hold();     // idempotente; sem bloco livre, tenta de novo na proxima chamada
void release();  // fim do app
#else
inline void hold() {}
inline void release() {}
#endif
}
