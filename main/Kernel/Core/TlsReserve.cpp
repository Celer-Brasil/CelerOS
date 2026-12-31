#include "TlsReserve.h"

#if CONFIG_MBEDTLS_CUSTOM_MEM_ALLOC
#include "../../USBDevice/LogSink.h"
#include <atomic>
#include <esp_heap_caps.h>
#include <mbedtls/platform.h>
#include <stdint.h>

namespace {
// Registros de 16 KB (entrada) e 4 KB (saida) com cabecalho, IV e MAC
constexpr size_t kSize = CONFIG_MBEDTLS_SSL_IN_CONTENT_LEN + CONFIG_MBEDTLS_SSL_OUT_CONTENT_LEN + 1024;
constexpr size_t kLarge = CONFIG_MBEDTLS_SSL_OUT_CONTENT_LEN;
constexpr size_t kDramFloor = 14 * 1024;
constexpr uint32_t kIram = MALLOC_CAP_INTERNAL | MALLOC_CAP_IRAM_8BIT;
constexpr uint32_t kDram = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

std::atomic<void*> s_block{nullptr};
std::atomic<bool> s_wanted{false};

void take() {
    if (s_block.load()) return;
    void* p = heap_caps_malloc(kSize, kIram);
    void* expected = nullptr;
    if (p && !s_block.compare_exchange_strong(expected, p)) heap_caps_free(p);
}
}  // namespace

void TlsReserve::hold() {
    s_wanted = true;
    take();
}

void TlsReserve::release() {
    s_wanted = false;
    heap_caps_free(s_block.exchange(nullptr));
}

// A intencao de guardar continua: o proximo hold() ou o fim de uma sessao TLS
// tenta refazer o bloco.
bool TlsReserve::yield() {
    void* p = s_block.exchange(nullptr);
    heap_caps_free(p);
    return p != nullptr;
}

namespace {
// Politica do CONFIG_MBEDTLS_IRAM_8BIT_MEM_ALLOC (esp_mem.c): buffers grandes
// na IRAM, o resto na DRAM. A reserva entra ANTES da DRAM, que o handshake usa.
void* tlsCalloc(size_t n, size_t size) {
    const size_t bytes = n * size;
    void* p = nullptr;
    if (bytes >= kLarge) {
        p = heap_caps_calloc(n, size, kIram);
        if (!p) {
            heap_caps_free(s_block.exchange(nullptr));
            p = heap_caps_calloc(n, size, kIram);
        }
    }
    // O handshake soma ~25 KB em blocos pequenos: esvaziava a DRAM, de que o
    // Wi-Fi e o lwIP dependem. Abaixo do piso ele tambem vai para a IRAM.
    if (!p && heap_caps_get_free_size(kDram) < kDramFloor + bytes) p = heap_caps_calloc(n, size, kIram);
    if (!p) p = heap_caps_calloc(n, size, kDram);
    if (!p) celer_log_printf("[tls] sem %u B (iram %u, dram %u)\n", (unsigned)bytes,
                             (unsigned)heap_caps_get_largest_free_block(kIram),
                             (unsigned)heap_caps_get_largest_free_block(kDram));
    return p;
}

void tlsFree(void* p) {
    const bool refill = p && s_wanted && heap_caps_get_allocated_size(p) >= kLarge;
    heap_caps_free(p);
    if (refill) take();
}
}  // namespace

// O CUSTOM_MEM_ALLOC do IDF so tira o alocador dele: o mbedTLS parte do calloc
// da libc ate alguem registrar outro. Blocos ja entregues continuam validos,
// porque os dois liberam pelo mesmo heap.
void TlsReserve::init() {
    mbedtls_platform_set_calloc_free(tlsCalloc, tlsFree);
    hold();  // no boot a IRAM ainda esta inteira
}
#endif
