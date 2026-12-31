#pragma once
/**
 * @file TlsReserve.h
 * @brief Bloco contiguo guardado para os buffers do TLS (placas sem PSRAM).
 *
 * O TLS pede 16,7 KB + 4,4 KB contiguos. Com um app grande aberto ha RAM
 * livre, mas em pedacos: todo https falhava com 0x7002 (ssl_setup -0x008D).
 * O bloco existe desde o boot, porque os servicos tambem usam a rede, e so e
 * solto enquanto roda um app sem permissao de rede.
 */
#include "sdkconfig.h"

namespace TlsReserve {
#if CONFIG_MBEDTLS_CUSTOM_MEM_ALLOC
void init();     // registra o alocador; sem isto o mbedTLS usa o calloc comum
void hold();     // idempotente; sem bloco livre, tenta de novo na proxima chamada
void release();
bool yield();    // devolve o bloco a quem ficou sem RAM; false = nao havia bloco
#else
inline void init() {}
inline void hold() {}
inline void release() {}
inline bool yield() { return false; }
#endif
}
