/**
 * @file CodeCache.cpp
 * @brief Cola do CodeLog com a flash: a sobra depois da imagem no slot em execucao.
 *
 * O CI exige 64 KB livres no slot OTA. No slot em execucao essa sobra nunca e
 * lida nem gravada: o OTA escreve no OUTRO slot e apaga o que for usar. A
 * assinatura e o hash da imagem cobrem so o image_len, entao o conteudo da
 * sobra nao interfere no boot nem no rollback.
 */
#include "CodeCache.h"

#if CONFIG_CELEROS_JS_CODE_FLASH

#include <esp_flash.h>
#include <esp_heap_caps.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_private/esp_flash_internal.h>
#include <string.h>

#include "../../USBDevice/LogSink.h"
#include "CodeLog.h"

// Faixa do codigo na flash, lida pelos macros do duktape.c (celeros_patch.py)
extern "C" {
uintptr_t celer_code_lo = 0;
uintptr_t celer_code_len = 0;
const uint32_t* celer_code_store(void* udata, const void* ins, size_t stride, size_t n);
}

namespace {

constexpr uint32_t kSector = 4096;
// A sobra real do slot em execucao limita o cache (slot unico da CYD: ~525
// KB; A/B: ~65 KB). O teto so precisa cobrir o maior app + deps da CYD.
constexpr uint32_t kMax = 384 * 1024;
// App novo so entra num log com esta folga; senao o log e apagado antes
constexpr uint32_t kWant = 48 * 1024;
// Com mais RAM livre que isto o codigo fica nela: le sem passar pelo cache,
// que no ESP32 instrucao e dado dividem com o interpretador.
constexpr size_t kPlentyRam = 100 * 1024;
// App grande (Ajustes 2.10 = 41 KB + ~23 KB de deps): a RAM e mais curta que
// a velocidade; guarda TODAS as instrucoes na flash desde a primeira funcao.
constexpr size_t kBigApp = 24 * 1024;
bool s_force = false;  // sessao atual (app grande ou svchost): cache-first

celer::CodeLog s_log;
uint32_t s_addr = 0, s_size = 0;
bool s_tried = false;

// O driver recusa (abort) escrita em qualquer ponto do slot em execucao. A
// trava sai so durante a operacao, e so para enderecos dentro da sobra.
bool guarded(uint32_t off, uint32_t len, const void* data) {
    if (!s_size || off > s_size || len > s_size - off) return false;
    esp_flash_t* chip = esp_flash_default_chip;
    esp_flash_set_dangerous_write_protection(chip, false);
    const esp_err_t e = data ? esp_flash_write(chip, data, s_addr + off, len)
                             : esp_flash_erase_region(chip, s_addr + off, len);
    esp_flash_set_dangerous_write_protection(chip, true);
    return e == ESP_OK;
}

void open() {
    s_tried = true;
    const esp_partition_t* run = esp_ota_get_running_partition();
    if (!run || run->encrypted) return;
    const esp_partition_pos_t pos = {run->address, run->size};
    esp_image_metadata_t meta;
    if (esp_image_get_metadata(&pos, &meta) != ESP_OK || meta.image_len == 0) return;
    // +1 setor de folga: hash/assinatura ja contam no image_len, mas nada
    // justifica encostar na imagem
    const uint32_t off = ((meta.image_len + kSector - 1) & ~(kSector - 1));
    if (off >= run->size) return;
    uint32_t size = run->size - off;
    if (size > kMax) size = kMax;
    if (size < 16 * 1024) return;
    const void* p = nullptr;
    esp_partition_mmap_handle_t h;
    if (esp_partition_mmap(run, off, size, ESP_PARTITION_MMAP_DATA, &p, &h) != ESP_OK) return;
    s_addr = run->address + off;
    s_size = size;
    const celer::CodeLog::Ops ops = {
        [](uint32_t o, const uint32_t* d, uint32_t n) { return guarded(o * 4, n * 4, d); },
        [] { return guarded(0, s_size, nullptr); }};
    s_log.attach((const uint32_t*)p, size / 4, ops);
    celer_code_lo = (uintptr_t)p;
    celer_code_len = size;
}

}  // namespace

void CodeCache::beginApp(const char* src, size_t len) {
    if (!s_tried) open();
    s_force = len >= kBigApp;
    if (!s_log.ready()) return;
    uint32_t tag = 2166136261u;
    for (size_t i = 0; i + 4 <= len; i += 4) {
        uint32_t w;
        memcpy(&w, src + i, 4);
        tag = (tag ^ w) * 16777619u;
    }
    const bool wiped = s_log.begin(tag ^ (uint32_t)len, kWant / 4);
    celer_log_printf("[duk] codigo na flash: %u de %u KB%s\n", (unsigned)(s_log.used() / 256),
                     (unsigned)(s_log.words() / 256), wiped ? " (apagado)" : "");
}

void CodeCache::beginServices() {
    if (!s_tried) open();
    s_force = true;
    if (!s_log.ready()) return;
    // Um conjunto de servicos por vez: no no-PSRAM o svchost morre em
    // suspendForApp antes de qualquer app e so renasce depois que o heap do
    // app foi destruido — nenhum bytecode em uso quando o log e reaproveitado.
    static constexpr uint32_t kSvcTag = 0x53564331u;  // "SVC1"
    const bool wiped = s_log.begin(kSvcTag, 16 * 1024 / 4);
    celer_log_printf("[duk] codigo na flash: %u de %u KB%s\n", (unsigned)(s_log.used() / 256),
                     (unsigned)(s_log.words() / 256), wiped ? " (apagado)" : "");
}

const uint32_t* celer_code_store(void* udata, const void* ins, size_t stride, size_t n) {
    (void)udata;
    if (!s_log.ready()) return nullptr;
    if (!s_force &&
        heap_caps_get_free_size(MALLOC_CAP_8BIT) + heap_caps_get_free_size(MALLOC_CAP_IRAM_8BIT) > kPlentyRam)
        return nullptr;
    return s_log.store(ins, stride, n);
}

#endif  // CONFIG_CELEROS_JS_CODE_FLASH
