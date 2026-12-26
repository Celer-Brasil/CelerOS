// Preenchimento e copia de faixas de largura cheia por GDMA.
//
// Pela cache, cada linha escrita na PSRAM e LIDA antes (write-allocate): um
// memset de tela cheia (460 KB) levava 25 ms e o present outros 20. A GDMA
// escreve direto. So entram faixas contiguas (largura = linha do buffer) a
// partir de kMinBytes; o resto, e qualquer falha, segue pela CPU do LGFX.
#include "BoardDisplay.h"

#include <esp_async_memcpy.h>
#include <esp_heap_caps.h>
#include <esp_memory_utils.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace {

constexpr size_t kLine = CONFIG_ESP32S3_DATA_CACHE_LINE_SIZE;
constexpr size_t kMinBytes = 16 * 1024;
constexpr size_t kColorBytes = 4096;   // padrao de cor na RAM interna
constexpr size_t kCopyBytes = 16 * 1024;
constexpr int kInFlight = 4;

async_memcpy_handle_t s_dma = nullptr;
SemaphoreHandle_t s_slots = nullptr;   // vagas na fila da GDMA
SemaphoreHandle_t s_owner = nullptr;   // uma operacao por vez
uint16_t* s_color = nullptr;

bool IRAM_ATTR onDone(async_memcpy_handle_t, async_memcpy_event_t*, void*) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_slots, &woken);
    return woken == pdTRUE;
}

/// Envia [dst, dst+n) em pedacos; `fixedSrc` repete a mesma origem (cor).
/// Bloqueia ate o ultimo pedaco. Um envio recusado cai em memcpy.
void transfer(uint8_t* dst, const uint8_t* src, size_t n, size_t chunk, bool fixedSrc) {
    for (size_t off = 0; off < n; off += chunk) {
        const size_t len = n - off < chunk ? n - off : chunk;
        const uint8_t* from = fixedSrc ? src : src + off;
        xSemaphoreTake(s_slots, portMAX_DELAY);
        if (esp_async_memcpy(s_dma, dst + off, const_cast<uint8_t*>(from), len, onDone, nullptr) != ESP_OK) {
            memcpy(dst + off, from, len);
            esp_cache_msync(dst + off, len, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
            xSemaphoreGive(s_slots);
        }
    }
    for (int i = 0; i < kInFlight; i++) xSemaphoreTake(s_slots, portMAX_DELAY);
    for (int i = 0; i < kInFlight; i++) xSemaphoreGive(s_slots);
}

bool contiguous(const void* dst, unsigned stride, unsigned rows, unsigned x, unsigned y, unsigned w, unsigned h) {
    return s_dma != nullptr && x == 0 && w == stride && y + h <= rows &&
           (size_t)w * h * 2 >= kMinBytes && esp_ptr_external_ram(dst);
}

}  // namespace

void BoardDisplay::initAccelerators() {
    if (s_dma != nullptr) return;
    s_color = (uint16_t*)heap_caps_aligned_alloc(kLine, kColorBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    s_slots = xSemaphoreCreateCounting(kInFlight, kInFlight);
    s_owner = xSemaphoreCreateMutex();
    async_memcpy_config_t cfg = ASYNC_MEMCPY_DEFAULT_CONFIG();
    cfg.backlog = kInFlight;
    cfg.dma_burst_size = 32;  // rajada curta: a varredura do painel divide a PSRAM
    if (s_color == nullptr || s_slots == nullptr || s_owner == nullptr ||
        esp_async_memcpy_install_gdma_ahb(&cfg, &s_dma) != ESP_OK) {
        s_dma = nullptr;  // sem canal: tudo pela CPU
    }
}

bool BoardDisplay::fillLines(void* dst, unsigned stride, unsigned rows, unsigned x, unsigned y,
                           unsigned w, unsigned h, uint32_t raw) {
    if (!contiguous(dst, stride, rows, x, y, w, h)) return false;
    if (xSemaphoreTake(s_owner, 0) != pdTRUE) return false;
    uint8_t* p = (uint8_t*)dst + (size_t)y * stride * 2;
    size_t n = (size_t)w * h * 2;
    const uint16_t c = (uint16_t)raw;
    // Bordas fora da linha de cache pela CPU: a GDMA so ve linhas inteiras.
    for (; (uintptr_t)p % kLine; p += 2, n -= 2) *(uint16_t*)p = c;
    for (; n % kLine; n -= 2) *(uint16_t*)(p + n - 2) = c;
    if (s_color[0] != c || s_color[1] != c) {
        for (size_t i = 0; i < kColorBytes / 2; i++) s_color[i] = c;
    }
    transfer(p, (const uint8_t*)s_color, n, kColorBytes, true);
    xSemaphoreGive(s_owner);
    return true;
}

bool BoardDisplay::blitLines(void* dst, unsigned stride, unsigned rows, unsigned x, unsigned y,
                           unsigned w, unsigned h, const lgfx::pixelcopy_t* src) {
    if (!contiguous(dst, stride, rows, x, y, w, h) || !src->no_convert ||
        src->transp != lgfx::pixelcopy_t::NON_TRANSP || src->src_bits != 16 ||
        src->src_x != 0 || src->src_y < 0 || src->src_bitwidth != w ||
        !esp_ptr_external_ram(src->src_data)) return false;
    const size_t n = (size_t)w * h * 2;
    uint8_t* to = (uint8_t*)dst + (size_t)y * stride * 2;
    const uint8_t* from = (const uint8_t*)src->src_data + (size_t)src->src_y * w * 2;
    if ((uintptr_t)to % kLine || (uintptr_t)from % kLine || n % kLine) return false;
    if (from < to + n && to < from + n) return false;  // sobreposto
    if (xSemaphoreTake(s_owner, 0) != pdTRUE) return false;
    transfer(to, from, n, kCopyBytes, false);
    xSemaphoreGive(s_owner);
    return true;
}

void CelerPanel::accelerate() { BoardDisplay::initAccelerators(); }

void CelerPanel::writeImage(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h,
                            lgfx::pixelcopy_t* src, bool dma) {
    uint8_t* fb = fbLine(0);
    if (_internal_rotation == 0 && fb != nullptr && fbLine(479) == fb + 479 * 960 &&
        BoardDisplay::blit565(fb, 480, 480, x, y, w, h, src)) return;
    lgfx::Panel_ST7701_guition_esp32_4848S040::writeImage(x, y, w, h, src, dma);
}
