/**
 * @file celer_inplace.c
 * @brief Liga main/OTA/OtaInPlace.h ao bootloader (placa de slot unico).
 *
 * Roda antes da escolha da imagem. Sem pacote armado, custa uma leitura da
 * tabela de particoes e uma do setor de controle.
 */
#include "sdkconfig.h"

#if CONFIG_CELEROS_OTA_INPLACE

#include "esp_private/bootloader_flash_internal.h"
#include "esp_flash_partitions.h"
#include "esp_rom_sys.h"
#include "hal/wdt_hal.h"
#include "miniz.h"

#define IP_TINFL tinfl_decompressor
#define ip_tinfl_init(r) tinfl_init(r)
static int ip_tinfl(IP_TINFL* r, const uint8_t* in, size_t* inLen, uint8_t* base, uint8_t* out, size_t* outLen) {
    return (int)tinfl_decompress(r, in, inLen, base, out, outLen, TINFL_FLAG_HAS_MORE_INPUT);
}
#include "OtaInPlace.h"

// DRAM do app, livre ate o bootloader carregar a imagem.
#if CONFIG_IDF_TARGET_ESP32
// Longe da pilha e dos dados do bootloader (0x3FFE0000 em diante) e da area da
// ROM (ate 0x3FFB0000).
#define WORK ((IpWork*)0x3FFC0000)
#elif CONFIG_IDF_TARGET_ESP32S3
// O bootloader comeca em 0x3FCD8700 (iram_seg visto pelo barramento de dados)
// e a area da ROM em 0x3FCD7E00.
#define WORK ((IpWork*)0x3FCA0000)
#else
#error "slot unico: defina a area de trabalho do bootloader para este chip"
#endif
_Static_assert(sizeof(IpWork) < 0x10000, "area de trabalho");

static uint32_t s_at[2];

static bool io_read(void* ctx, int area, uint32_t off, void* dst, uint32_t n) {
    (void)ctx;
    uint32_t b[16], at = s_at[area] + off;
    uint8_t* p = (uint8_t*)dst;
    while (n) {
        if (((at | (uint32_t)p) & 3) == 0 && n >= 4) {
            const uint32_t k = n & ~3u;
            if (bootloader_flash_read(at, p, k, false) != ESP_OK) return false;
            at += k, p += k, n -= k;
            continue;
        }
        const uint32_t skew = at & 3;
        uint32_t k = sizeof(b) - skew;
        if (k > n) k = n;
        if (bootloader_flash_read(at - skew, b, (skew + k + 3) & ~3u, false) != ESP_OK) return false;
        memcpy(p, (uint8_t*)b + skew, k);
        at += k, p += k, n -= k;
    }
    return true;
}

static bool io_write(void* ctx, int area, uint32_t off, const void* src, uint32_t n) {
    (void)ctx;
    return bootloader_flash_write(s_at[area] + off, (void*)src, n, false) == ESP_OK;
}

static bool io_erase(void* ctx, int area, uint32_t off) {
    (void)ctx;
    return bootloader_flash_erase_sector((s_at[area] + off) / IP_SECTOR) == ESP_OK;
}

static void io_tick(void* ctx) {
    (void)ctx;
    wdt_hal_context_t wdt = RWDT_HAL_CONTEXT_DEFAULT();
    wdt_hal_write_protect_disable(&wdt);
    wdt_hal_feed(&wdt);
    wdt_hal_write_protect_enable(&wdt);
}

// O linker do bootloader procura este nome: traz o arquivo e o gancho juntos
void bootloader_hooks_include(void) {}

void bootloader_after_init(void) {
    IpIo io = {.read = io_read, .write = io_write, .erase = io_erase, .tick = io_tick};
    for (uint32_t i = 0; i < ESP_PARTITION_TABLE_MAX_ENTRIES; i++) {
        esp_partition_info_t p;
        if (bootloader_flash_read(ESP_PARTITION_TABLE_OFFSET + i * sizeof(p), &p, sizeof(p), false) != ESP_OK ||
            p.magic != ESP_PARTITION_MAGIC)
            break;
        if (p.type == PART_TYPE_APP && p.subtype == PART_SUBTYPE_FACTORY) {
            s_at[0] = p.pos.offset;
            io.appSize = p.pos.size;
        } else if (p.type == PART_TYPE_DATA && p.subtype == CONFIG_CELEROS_OTA_INPLACE_SUBTYPE) {
            s_at[1] = p.pos.offset;
            io.updSize = p.pos.size;
        }
    }
    if (!io.appSize || !io.updSize) return;
    for (int t = 0; t < 3; t++) {
        if (ip_boot(WORK, &io)) return;
        esp_rom_printf("celer: atualizacao interrompida, tentando de novo\n");
    }
}

#endif  // CONFIG_CELEROS_OTA_INPLACE
