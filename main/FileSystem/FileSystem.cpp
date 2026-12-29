#include "../Utils/ManifestFilter.h"
#include "../Utils/AppManifest.h"
#include "FileSystem.h"
#include "FileReplace.h"
#include <mutex>
#include "../Utils/StrUtils.h"
#include "../USBDevice/LogSink.h"
#include "../Boards/Board.h"

#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <vector>

#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_random.h"
#include "esp_heap_caps.h"
#include "SdFormat.h"
#include "esp_littlefs.h"
#include "esp_vfs_fat.h"
#include "diskio_sdmmc.h"
#include "diskio_impl.h"
#include "sdmmc_cmd.h"
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "driver/gpio.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"

static const char* FS_TAG = "celer.fs";

#if CONFIG_CELEROS_SD_CARD
// Handle do cartao para unmount; bus SPI inicializada sob demanda
static sdmmc_card_t* s_sd_card = nullptr;
static bool s_spi_bus_ready = false;

// Contagem de clusters livres do FAT. Com o FSInfo do cartao valido o
// f_getfree e instantaneo; invalido (0xFFFFFFFF), o FatFs varre a FAT
// INTEIRA — no SDSPI e 1 CMD17 por setor: um cartao de 32 GB com cluster
// de 4 KB passou de 45 s (bancada esp32-cam 2026-10-10). Na task main isso
// estourava o task WDT (15 s) a cada boot via LogPersist, e a varredura,
// morta no meio, nunca chegava a gravar o FSInfo: crash-loop permanente.
// Agora a varredura roda UMA vez por montagem numa task propria; quando
// termina o FatFs guarda a contagem (f_getfree vira O(1)) e o proximo sync
// de escrita grava o FSInfo — boots seguintes nem varrem.
static volatile bool s_sdFreeReady = false;  // contagem em cache no FatFs
static volatile bool s_sdFreeBusy = false;   // varredura em curso (segura o volume)

// Em cartao montado, so o mesmo CID e capacidade podem receber o mkfs.
// O pedido antigo (sd_fmt) nunca autorizava apagar um FAT legivel.
namespace sf = celer::sd_format;
#if CONFIG_CELEROS_SD_DIAGNOSTICS
static constexpr bool sdDiagnostics = true;
#else
static constexpr bool sdDiagnostics = false;
#endif
static const char* const sdKey = "sd_format_v2";
static char sdResult[200] = {};
static uint32_t sdIdentity(const sdmmc_card_t* card) {
    return celer::checksum::crc32(reinterpret_cast<const uint8_t*>(&card->cid), sizeof(card->cid));
}

static sf::Request takeFormatRequest() {
    nvs_handle_t h;
    if (nvs_open("fs", NVS_READWRITE, &h) != ESP_OK) return {};
    sf::Request req;
    size_t len = sizeof(req);
    const esp_err_t status = nvs_get_blob(h, sdKey, &req, &len);
    // Consumir ANTES do mount, mesmo sem cartao. Queda de energia, troca
    // de cartao ou erro de montagem nao devem repetir um pedido destrutivo.
    const bool consumed = status != ESP_ERR_NVS_NOT_FOUND &&
        nvs_erase_key(h, sdKey) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    if (!consumed || status != ESP_OK || len != sizeof(req) || esp_reset_reason() != ESP_RST_SW)
        return {};
    return req;
}

// O FAT pode ja ter sido perdido. O caminho limitado usa o slot nativo
// antes do VFS e nao depende de conseguir montar ou do tamanho do FAT antigo.
struct LimitedFormat {
    sf::Request request;
    uint32_t limit = 0;
    unsigned failed = 0;
    bool retrySlow = false;
};

static esp_err_t formatLimited(sdmmc_card_t* card, void* context) {
    auto& job = *static_cast<LimitedFormat*>(context);
    const auto& req = job.request;
    if (!req.matches(sdIdentity(card), card->csd.capacity) || card->csd.sector_size != 512) {
        snprintf(sdResult, sizeof(sdResult), "cancelado: cartao diferente");
        return ESP_ERR_INVALID_STATE;
    }
    std::unique_ptr<uint32_t[], decltype(&free)> storage(static_cast<uint32_t*>(
        heap_caps_malloc(4096, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA)), free);
    uint32_t* buf = storage.get();
    if (!buf) return ESP_ERR_NO_MEM;
    unsigned transfers = 0;
    auto write = [&](uint32_t n, const void* data) {
        if (!(++transfers % 128)) vTaskDelay(1);
        return n < req.limit && sdmmc_write_sectors(card, data, n, 1) == ESP_OK;
    };
    auto read = [&](uint32_t n, void* data) {
        if (!(++transfers % 128)) vTaskDelay(1);
        return n < req.limit && sdmmc_read_sectors(card, data, n, 1) == ESP_OK;
    };
    // Conferir tambem a releitura imediata em setores alinhados e vizinhos.
    auto test = [&]() {
        unsigned failures = 0;
        for (uint32_t n : {127u, 128u, 129u, 2048u, 8192u, 16384u, 32768u, 65536u}) {
            const uint32_t seed = esp_random();
            for (unsigned w = 0; w < 128; ++w) buf[w] = seed + w;
            const bool wrote = write(n, buf);
            memset(buf, 0, 512);
            if (!wrote || !read(n, buf)) { ++failures; continue; }
            for (unsigned w = 0; w < 128; ++w) {
                if (buf[w] != seed + w) { ++failures; break; }
            }
        }
        return failures;
    };
    const unsigned failed = test();
    if (!job.retrySlow && failed) {
        job.failed = failed;
        job.retrySlow = true;
        snprintf(sdResult, sizeof(sdResult), "releitura direta falhou: %u/8", failed);
        return ESP_ERR_INVALID_RESPONSE;
    }
    if (failed) {
        // Somente no pedido destrutivo, so dentro do teto autorizado.
        const esp_err_t erase = sdmmc_erase_sectors(card, 0, req.limit, SDMMC_ERASE_ARG);
        const unsigned after = test();
        if (after) {
            snprintf(sdResult, sizeof(sdResult), "formato cancelado: erros diretos normal=%u/8 "
                     "400kHz=%u/8 CMD38=%s apos=%u/8", job.failed, failed, esp_err_to_name(erase), after);
            return ESP_FAIL;
        }
    }

    uint32_t limit = req.limit, firstRejected = 0;
    sf::Sample sample;
    for (;;) {
        sample = sf::probePrefix(limit, esp_random(), buf, write, read);
        if (!sample.errors && sample.checked) break;
        if (!firstRejected) firstRejected = sample.firstBad;
        const uint32_t next = sf::smallerPrefix(limit, sample.firstBad);
        if (!next) {
            snprintf(sdResult, sizeof(sdResult), "formato cancelado: setores=%lu amostras=%u erros=%u "
                     "primeiro_rejeitado=%lu", (unsigned long)limit, sample.checked, sample.errors,
                     (unsigned long)firstRejected);
            return ESP_FAIL;
        }
        limit = next;
    }
    // GET_SECTOR_COUNT consulta a capacidade em setores do handle temporario.
    // O FatFs desconta o inicio da particao ao gravar o MBR e o BPB.
    BYTE drive = FF_DRV_NOT_USED;
    if (ff_diskio_get_drive(&drive) != ESP_OK || drive >= FF_VOLUMES) return ESP_ERR_INVALID_STATE;
    card->csd.capacity = limit;
    ff_diskio_register_sdmmc(drive, card);
    const char path[] = {char('0' + drive), ':', 0};
    const MKFS_PARM opts = {FM_FAT32, 2, 0, 0, limit >= 150000 ? 1024u : 512u};
    const FRESULT rc = f_mkfs(path, &opts, buf, 4096);
    ff_diskio_unregister(drive);
    card->csd.capacity = req.sectors;
    if (rc != FR_OK || !read(0, buf) || sf::partitionEnd(reinterpret_cast<uint8_t*>(buf), limit) != limit) {
        snprintf(sdResult, sizeof(sdResult), "formato falhou: mkfs=%d ou MBR fora do limite", int(rc));
        return ESP_FAIL;
    }
    job.limit = limit;
    snprintf(sdResult, sizeof(sdResult), "MBR OK limite_setores=%lu amostras=%u erros=0 primeiro_rejeitado=%lu",
             (unsigned long)limit, sample.checked, (unsigned long)firstRejected);
    return ESP_OK;
}

static bool formatMounted(const sf::Request& req) {
    auto* card = s_sd_card;
    if (!req.matches(sdIdentity(card), card->csd.capacity)) {
        snprintf(sdResult, sizeof(sdResult), "cancelado: cartao diferente");
        return true;  // deixa o volume intacto e disponivel
    }
    if (!sdDiagnostics && req.mode != sf::Mode::Erase) return false;
    sf::Sample sample;
    if (req.mode == sf::Mode::ProbeAndErase) {
        // O boot ainda nao iniciou servicos, varredura do FAT nem apps.
        std::unique_ptr<uint32_t[], decltype(&free)> storage(static_cast<uint32_t*>(
            heap_caps_malloc(512, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA)), free);
        const BYTE drive = ff_diskio_get_pdrv_card(card);
        const char path[] = {char('0' + drive), ':', 0};
        if (!storage || drive >= FF_VOLUMES || card->csd.sector_size != 512 ||
            card->csd.capacity <= 32768 || f_mount(nullptr, path, 0) != FR_OK) {
            snprintf(sdResult, sizeof(sdResult), "cancelado: falha ao preparar amostra");
            FileSystem::unmountSD();
            return false;
        }
        sample = sf::probe(card->csd.capacity, esp_random(), storage.get(),
            [card](uint32_t n, const void* data) { return sdmmc_write_sectors(card, data, n, 1) == ESP_OK; },
            [card](uint32_t n, void* data) { return sdmmc_read_sectors(card, data, n, 1) == ESP_OK; });
    }
    // format_if_mount_failed ignora FAT valido. Formatar explicitamente e
    // conferir a remontagem: no IDF 6.2 o retorno pode refletir so o mkfs.
    const esp_err_t err = esp_vfs_fat_sdcard_format("/sd", card);
    DIR* root = err == ESP_OK ? opendir("/sd") : nullptr;
    bool clean = false;
    if (root) {
        errno = 0;
        clean = readdir(root) == nullptr && errno == 0;
        if (closedir(root) != 0) clean = false;
    }
    snprintf(sdResult, sizeof(sdResult), "formato=%s", clean ? "OK" : "FALHOU");
    if (req.mode == sf::Mode::ProbeAndErase) {
        const size_t at = strlen(sdResult);
        snprintf(sdResult + at, sizeof(sdResult) - at,
                 " amostras=%u erros=%u sobreposicoes=%u primeiro_setor_ruim=%lu",
                 sample.checked, sample.errors, sample.aliases, (unsigned long)sample.firstBad);
    }
    if (!clean || sample.errors) {
        // Uma amostra ruim torna inseguro iniciar apps mesmo com mkfs OK.
        // Quando a remontagem falha o IDF ja pode ter liberado o card.
        if (err != ESP_OK || root) FileSystem::unmountSD();
        else s_sd_card = nullptr;
        ESP_LOGE(FS_TAG, "%s", sdResult);
        return false;
    }
    ESP_LOGI(FS_TAG, "%s", sdResult);
    return true;
}

static void sdFreeScanTask(void*) {
    FATFS* fs = nullptr;
    DWORD freeClusters = 0;
    int64_t t0 = esp_timer_get_time();
    FRESULT r = f_getfree("0:", &freeClusters, &fs);
    int ms = (int)((esp_timer_get_time() - t0) / 1000);
    if (r == FR_OK) s_sdFreeReady = true;
    if (ms > 1000) celer_log_printf("SD: contagem de livres levou %d ms (FSInfo invalido)\n", ms);
    s_sdFreeBusy = false;
    vTaskDelete(nullptr);
}
#endif
static bool s_localMountFailed = false;

// Flag NVS do primeiro mount de fabrica: sem ela, format_if_mount_failed
// apagava TUDO (apps/configs do usuario) numa corrupcao silenciosa. Agora:
// particao crua de fabrica formata UMA vez; depois disso, falha de montagem
// preserva os dados e o boot segue sem /local (toast no launcher).
static const char* NVS_NS = "celer";
static const char* NVS_FLAG = "fs_mounted";

// Inicializa a NVS com o mesmo tratamento do Storage/NVS (erase + retry).
// Sem isto, uma NVS sem paginas livres/versao nova fazia a leitura da flag
// falhar e o mount com format_if_mount_failed podia apagar /local inteiro
// (apps/configs do usuario). Retorno false = NVS nao confiavel: nesse caso
// NUNCA se formata por ausencia de flag.
static bool nvsReady() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(FS_TAG, "NVS: %s; apagando a NVS (settings voltam ao padrao)",
                 esp_err_to_name(err));
        if (nvs_flash_erase() != ESP_OK) {
            ESP_LOGE(FS_TAG, "NVS: erase falhou; /local sera preservado");
            return false;
        }
        err = nvs_flash_init();
    }
    if (err != ESP_OK) {
        ESP_LOGE(FS_TAG, "NVS: init falhou (%s); /local sera preservado",
                 esp_err_to_name(err));
        return false;
    }
    return true;
}

static bool littlefsEverMounted() {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return false;
    uint8_t v = 0;
    bool set = nvs_get_u8(h, NVS_FLAG, &v) == ESP_OK && v == 1;
    nvs_close(h);
    return set;
}

static void markLittlefsMounted() {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    uint8_t one = 1;
    nvs_set_u8(h, NVS_FLAG, one);
    nvs_commit(h);
    nvs_close(h);
}

bool FileSystem::localMountFailed() {
    return s_localMountFailed;
}

// O barramento do SD e sempre o SPI2 (FSPI no S3, HSPI no ESP32 classico);
// pinos e velocidade vem do perfil da placa (Boards/<placa>/Board.cpp).
#define CELEROS_SD_SPI_HOST SPI2_HOST

bool FileSystem::init() {
    bool success = true;
    const bool nvs = nvsReady();  // flag do primeiro mount (idempotente: WebManager repete)

    // --- LittleFS em /local ---
    esp_vfs_littlefs_conf_t lfsc = {};
    lfsc.base_path = "/local";
    lfsc.partition_label = "littlefs";
    // Formata so quando a NVS esta confiavel E a flag diz "nunca montou":
    // NVS ilegivel nao pode virar licenca para apagar os dados do usuario.
    lfsc.format_if_mount_failed = nvs && !littlefsEverMounted();
    lfsc.dont_mount = false;
    esp_err_t err = esp_vfs_littlefs_register(&lfsc);
    if (err != ESP_OK) {
        ESP_LOGE(FS_TAG, "LittleFS mount falhou: %s (dados preservados)",
                 esp_err_to_name(err));
        s_localMountFailed = true;
        success = false;
    } else {
        size_t total = 0, used = 0;
        esp_littlefs_info("littlefs", &total, &used);
        ESP_LOGI(FS_TAG, "LittleFS montado em /local (%u/%u usado)", (unsigned)used, (unsigned)total);
        markLittlefsMounted();
        mkdir("/local/apps");  // ignora EEXIST
    }

    // --- SD em /sd ---
    if (!mountSD(true)) {
        ESP_LOGW(FS_TAG, "SD Card Mount Failed");
        success = false;
    }

    return success;
}

#if CONFIG_CELEROS_SD_CARD
static bool prepareSdSpi(const SdConfig& sd, sdmmc_host_t& host, sdspi_device_config_t& slot) {
    // Host do perfil: -1 = SPI2 (classico). Placas com display no SPI2
    // (ex.: QSPI do watch) apontam o SPI3 no perfil.
    spi_host_device_t sdHost = (sd.spiHost >= 0)
        ? (spi_host_device_t)sd.spiHost : (spi_host_device_t)CELEROS_SD_SPI_HOST;

    // RESET + PULL-UP so no CS ANTES de tocar no bus. O boot log da
    // 4848 (2026-10-18) mostrou "failed to mount card" com o CS (GPIO42)
    // preso na funcao de IOMUX de UART1 ("gpio conflict found") — um pino
    // em funcao de periferico nao responde como CS e o CMD0 nunca volta.
    // As outras 3 linhas ficam: SCK/MOSI/MISO podem pertencer a um bus SPI
    // ja em pe (compartilhado com o display no CYD/4848) e gpio_reset_pin
    // as despluga do controlador sem ninguem as reconfigurar depois.
    if (sd.cs >= 0) {
        gpio_reset_pin((gpio_num_t)sd.cs);               // IOMUX -> GPIO, pull-up
        gpio_set_pull_mode((gpio_num_t)sd.cs, GPIO_PULLUP_ONLY);
    }

    if (!s_spi_bus_ready) {
        spi_bus_config_t buscfg = {};
        buscfg.mosi_io_num = sd.mosi;
        buscfg.miso_io_num = sd.miso;
        buscfg.sclk_io_num = sd.sck;
        buscfg.quadwp_io_num = -1;
        buscfg.quadhd_io_num = -1;
        buscfg.max_transfer_sz = 4092;
        esp_err_t err = spi_bus_initialize(sdHost, &buscfg, SPI_DMA_CH_AUTO);
        if (err == ESP_ERR_INVALID_STATE) {
            // BUS COMPARTILHADO COM O DISPLAY (ex.: microSD do CYD classico,
            // que divide o HSPI com o TFT): o LovyanGFX ja inicializou o host
            // (spi_bus_initialize + spi_device_add_device no boot) e, em modo
            // IDF, adquire/libera o bus por transacao via
            // spi_device_acquire_bus. O sdspi adicionado pelo mount abaixo
            // segue o mesmo lock — as transferencias de video e de cartao se
            // serializam sozinhas. Contrato: os pinos do perfil DEVEM ser os
            // mesmos do barramento do display (a config de pinos aqui seria
            // ignorada: o host ja esta de pe com os pinos do display).
            ESP_LOGI(FS_TAG, "SPI%d ja pertence ao display: SD em bus compartilhado",
                     (int)sdHost + 1);
            s_spi_bus_ready = true;
        } else if (err != ESP_OK) {
            ESP_LOGE(FS_TAG, "spi_bus_initialize falhou: %s", esp_err_to_name(err));
            return false;
        } else {
            s_spi_bus_ready = true;
        }
    }

    // IDF 6: esp_vfs_fat_sdspi_mount continua "all-in-one" — anexa o
    // dispositivo do slot_config no bus indicado por host.slot. O detalhe
    // critico e slot.host_id: com zero-init vai para o SPI1 (flash!) e falha
    // com "invalid host".
    static bool s_isr_installed = false;
    if (!s_isr_installed) {
        gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
        s_isr_installed = true;
    }

    slot.host_id = sdHost;
    slot.gpio_cs = (gpio_num_t)Board::profile().sd.cs;
    slot.gpio_cd = GPIO_NUM_NC;

    host.slot = sdHost;
    return true;
}
#endif

bool FileSystem::mountSD(bool boot) {
#if CONFIG_CELEROS_SD_CARD
    if (s_sd_card != nullptr) return true;

    const sf::Request request = boot ? takeFormatRequest() : sf::Request{};
    if (request.mode != sf::Mode::None) snprintf(sdResult, sizeof(sdResult), "montagem falhou");
    const SdConfig& sd = Board::profile().sd;
    if (request.mode == sf::Mode::Limited) {
        if (!sdDiagnostics || !sd.rawNative) return false;
        LimitedFormat job{request};
        esp_err_t outcome = sd.rawNative(sd.freqKhz, formatLimited, &job);
        if (outcome == ESP_ERR_INVALID_RESPONSE && job.retrySlow)
            outcome = sd.rawNative(400, formatLimited, &job);
        if (outcome != ESP_OK || !job.limit) return false;
    }
    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    if (!sd.mountNative && !prepareSdSpi(sd, host, slot)) return false;

    esp_vfs_fat_mount_config_t mountcfg = {};
    mountcfg.format_if_mount_failed = request.mode == sf::Mode::Initialize;
    mountcfg.max_files = 5;
    mountcfg.allocation_unit_size = 16 * 1024;

    // Tentativa 1 no clock do perfil; tentativa 2 em 400 kHz. Cartao
    // grande/oxidado responde CMD no clock baixo e o mount degrade so o
    // throughput (nao sobe de volta sozinho: o proximo boot tenta 1o).
    const int kHz[2] = { (Board::profile().sd.freqKhz > 0) ? Board::profile().sd.freqKhz : 4000, 400 };
    esp_err_t err = ESP_FAIL;
    esp_err_t err1 = ESP_FAIL;
    for (int i = 0; i < 2; i++) {
        host.max_freq_khz = kHz[i];
        err = sd.mountNative ? sd.mountNative(kHz[i], &mountcfg, &s_sd_card)
                             : esp_vfs_fat_sdspi_mount("/sd", &host, &slot, &mountcfg, &s_sd_card);
        if (err == ESP_OK) break;
        if (i == 0) err1 = err;
        ESP_LOGW(FS_TAG, "SD mount falhou a %d kHz: %s", kHz[i],
                 esp_err_to_name(err));
        s_sd_card = nullptr;
        if (i == 0) {
            // CS de volta ao GPIO com pull-up e DESELECIONADO antes da 2a
            // tentativa (o mount falho pode ter deixado o CS em IOMUX).
            // SCK/MISO/MOSI ficam intocados: resetar as linhas do bus aqui
            // as despluga do controlador SPI (o spi_bus_initialize nao roda
            // de novo) e a 2a tentativa jamais veria o cartao — era o 0x108
            // em TODO retry, inclusive no FS.mountSD() de runtime, que
            // sustentou a conclusao errada de que "o cartao so responde no
            // boot" (4848, 2026-10-18).
            if (sd.cs >= 0) {
                gpio_reset_pin((gpio_num_t)sd.cs);
                gpio_set_pull_mode((gpio_num_t)sd.cs, GPIO_PULLUP_ONLY);
                gpio_set_direction((gpio_num_t)sd.cs, GPIO_MODE_OUTPUT);
                gpio_set_level((gpio_num_t)sd.cs, 1);    // desseleciona
            }
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }
    if (err != ESP_OK) {
        if (err1 == ESP_FAIL)
            // o card init passou e o f_mount devolveu FR_NO_FILESYSTEM (13):
            // exFAT ou virgem (o FatFs do IDF nao le exFAT)
            ESP_LOGW(FS_TAG, "SD: cartao OK mas SEM volume FAT32 (exFAT ou "
                             "virgem) — `sd format` formata (APAGA TUDO)");
        else
            ESP_LOGW(FS_TAG, "SD: cartao sem resposta (%s) — veja contato/"
                             "cartao", esp_err_to_name(err1));
        return false;
    }
    if (request.mode == sf::Mode::Initialize) {
        snprintf(sdResult, sizeof(sdResult), "volume montado (inicializacao somente se necessario)");
    } else if (request.mode != sf::Mode::None && request.mode != sf::Mode::Limited && !formatMounted(request)) {
        return false;
    }
    ESP_LOGI(FS_TAG, "SD montado em /sd (%s)", s_sd_card->cid.name);
    // Contagem de livres fora do caminho de quem chamou (ver sdFreeScanTask).
    // Prioridade 1, sem pino de nucleo (CYD/cam unicore ou dual).
    s_sdFreeReady = false;
    s_sdFreeBusy = true;
    if (xTaskCreate(sdFreeScanTask, "sd_free", 3072, nullptr, 1, nullptr) != pdPASS) {
        s_sdFreeBusy = false;  // sem RAM p/ a task: espaco do SD fica "desconhecido"
    }
    // Layout padrao do cartao, o mesmo trato do mkdir("/local/apps"): o
    // launcher, Installer, App Store e o celerctl (apps list) escaneiam
    // /sd/apps. Sem a pasta, um cartao de dados puro (gcode, wallpaper)
    // montava numa boa mas o celerctl rotulava "sd: sem cartao".
    mkdir("/sd/apps");  // ignora EEXIST
    return true;
#else
    return false;
#endif
}

void FileSystem::unmountSD() {
#if CONFIG_CELEROS_SD_CARD
    if (s_sd_card != nullptr) {
        // varredura segurando o volume: desmontar no meio dela solta o FATFS
        // debaixo do f_getfree
        while (s_sdFreeBusy) vTaskDelay(pdMS_TO_TICKS(50));
        esp_vfs_fat_sdcard_unmount("/sd", s_sd_card);
        s_sd_card = nullptr;
        s_sdFreeReady = false;
    }
#endif
}

bool FileSystem::detachSDForHost() {
#if CONFIG_CELEROS_SD_CARD
    if (s_sd_card == nullptr) return false;
    while (s_sdFreeBusy) vTaskDelay(pdMS_TO_TICKS(50));
    // Tira o FATFS do drive e o caminho do VFS, mas NAO toca no card/host:
    // o sdmmc_card_t segue valido para o blockdev do modo pen drive (MSC).
    f_mount(nullptr, "", 0);
    esp_vfs_fat_unregister_path("/sd");
    s_sdFreeReady = false;
    return true;
#else
    return false;
#endif
}

sdmmc_card_t* FileSystem::sdCard() {
#if CONFIG_CELEROS_SD_CARD
    return s_sd_card;
#else
    return nullptr;
#endif
}

// Flag one-shot do modo pen drive: mesmo namespace/chave do formato de SD
// (nvs "fs"), consumida no boot (usbMscFlagConsume) para o modo valer UMA vez.
static bool usbMscFlagGet() {
    nvs_handle_t h;
    if (nvs_open("fs", NVS_READONLY, &h) != ESP_OK) return false;
    uint8_t v = 0;
    nvs_get_u8(h, "usb_msc", &v);
    nvs_close(h);
    return v != 0;
}

void FileSystem::usbMscFlagSet(bool on) {
    nvs_handle_t h;
    if (nvs_open("fs", NVS_READWRITE, &h) != ESP_OK) return;
    if (on) nvs_set_u8(h, "usb_msc", 1);
    else nvs_erase_key(h, "usb_msc");
    nvs_commit(h);
    nvs_close(h);
}

bool FileSystem::usbMscFlagConsume() {
    if (!usbMscFlagGet()) return false;
    usbMscFlagSet(false);
    return true;
}

const char* FileSystem::sdFormatResult() {
#if CONFIG_CELEROS_SD_CARD
    return sdResult;
#else
    return "";
#endif
}

bool FileSystem::formatSD(bool probe, uint32_t limitSectors) {
#if CONFIG_CELEROS_SD_CARD
    sf::Request req;
    const auto& sd = Board::profile().sd;
    if (!sdDiagnostics && (probe || limitSectors)) return false;
    if (limitSectors && !sd.rawNative) return false;
    if (!s_sd_card && limitSectors) {
        // So identificar. A escrita ocorre no boot depois de comparar o CID.
        req.mode = sf::Mode::Limited;
        req.limit = limitSectors;
        const auto identify = [](sdmmc_card_t* card, void* ctx) -> esp_err_t {
            auto& id = *static_cast<sf::Request*>(ctx);
            id.cid = sdIdentity(card);
            id.sectors = card->csd.capacity;
            return id.matches(id.cid, id.sectors) ? ESP_OK : ESP_ERR_INVALID_SIZE;
        };
        if (sd.rawNative(sd.freqKhz, identify, &req) != ESP_OK) return false;
    } else if (s_sd_card) {
        req.mode = limitSectors ? sf::Mode::Limited : probe ? sf::Mode::ProbeAndErase : sf::Mode::Erase;
        req.cid = sdIdentity(s_sd_card);
        req.sectors = s_sd_card->csd.capacity;
        req.limit = limitSectors;
        if (!req.matches(req.cid, req.sectors)) return false;
    } else {
        if (probe || limitSectors) return false;
        req.mode = sf::Mode::Initialize;
    }
    nvs_handle_t h;
    if (nvs_open("fs", NVS_READWRITE, &h) != ESP_OK) return false;
    const bool ok = nvs_set_blob(h, sdKey, &req, sizeof(req)) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
#else
    (void)probe;
    (void)limitSectors;
    return false;
#endif
}

// ---------------------------------------------------------------------------
// Helpers locais
// ---------------------------------------------------------------------------

static bool pathOk(const char* path) {
    // O prefixo tem que ser um SEGMENTO inteiro: "/localfoo"/"/sdcard"
    // passavam no strncmp e caíam fora do jail (F6).
    if (path == nullptr) return false;
    // Teto para caminhos vindos de JS, HostLink e web. Os temporarios
    // internos acrescentam quatro bytes depois desta validacao.
    if (strlen(path) >= 512) return false;
    if (strncmp(path, "/local", 6) == 0) return path[6] == '\0' || path[6] == '/';
    if (strncmp(path, "/sd", 3) == 0) return path[3] == '\0' || path[3] == '/';
    return false;
}

// Sonda antes de um std::string grande: sem excecoes, o new aborta. O volatile
// e obrigatorio: o GCC elimina um par malloc/free sem uso e assume sucesso,
// e a sonda sumia do binario em todas as placas.
static bool canAlloc(size_t n) {
    void* volatile p = malloc(n);
    const bool ok = p != nullptr;
    free(p);
    return ok;
}

std::string FileSystem::readTextFile(const char* path) {
    if (!pathOk(path)) return "";

    FILE* f = fopen(path, "rb");
    if (f == nullptr) return "";

    struct stat st;
    if (fstat(fileno(f), &st) != 0 || st.st_size <= 0 || S_ISDIR(st.st_mode)) {
        fclose(f);
        return "";
    }
    // Teto: arquivo enorme (SD) no std::string sem excecoes aborta o aparelho.
    // 256 KB cobre historico, app.json, deps e service.js. Acima disso o
    // chamador ve arquivo ilegivel, igual a falta de bloco.
    constexpr size_t kMaxRead = 256 * 1024;
    if ((uint64_t)st.st_size > kMaxRead) {
        fclose(f);
        celer_log_printf("readTextFile: %u B acima do teto de %u (%s)\n",
                         (unsigned)st.st_size, (unsigned)kMaxRead, path);
        return "";
    }

    // Sem excecoes, o new do std::string ABORTA quando nao ha bloco contiguo
    // (sem PSRAM + heap fragmentado: FS.readTextFile de arquivo grande
    // derrubava o aparelho). Sonda com alocacao real (o TLSF pode recusar
    // mesmo com o "maior bloco livre" acima); sem bloco: "" como ilegivel.
    if (!canAlloc((size_t)st.st_size + 1)) {
        fclose(f);
        celer_log_printf("readTextFile: sem bloco p/ %u B (%s)\n", (unsigned)st.st_size, path);
        return "";
    }

    // UMA leitura direto no destino: em fatias de 512 B cada fread virava
    // uma ida ao VFS/LittleFS (~100 por modulo de 48 KB) mais a copia do
    // buffer de pilha para a string
    std::string content;
    content.resize((size_t)st.st_size);
    size_t total = 0;
    while (total < content.size()) {
        size_t n = fread(&content[total], 1, content.size() - total, f);
        if (n == 0) break;
        total += n;
    }
    // Um manifesto ou configuracao parcial nao e uma leitura valida.
    const bool complete = total == content.size() && !ferror(f);
    if (fclose(f) != 0 || !complete) return "";
    return content;
}

std::string FileSystem::readManifest(const char* path) {
    if (!pathOk(path)) return {};
    FILE* f = fopen(path, "rb");
    if (!f) return "";
    std::string out = celer::readFilteredManifest(f, canAlloc);
    if (fclose(f) != 0) return {};
    return out;
}

// Caminhos ja validados. No SD, protege a sequencia de renames entre
// tasks. O LittleFS faz a troca em uma unica operacao.
static bool replaceFile(const char* from, const char* to) {
    const bool sd = strncmp(to, "/sd/", 4) == 0;
    if (sd != (strncmp(from, "/sd/", 4) == 0)) return false;
    if (!sd) return rename(from, to) == 0;
    static std::mutex sdMux;
    std::lock_guard<std::mutex> lock(sdMux);
    return celer::file_replace::replaceFat(from, to, rename);
}

static bool finishWrite(FILE* f, const char* tmp, const char* dest, bool ok,
                        uint64_t length, uint32_t crc) {
    // Erro de disco cheio pode aparecer apenas no flush.
    if (fclose(f) != 0) ok = false;
    if (ok && strncmp(dest, "/sd/", 4) == 0 && !celer::file_replace::matches(tmp, length, crc)) {
        ESP_LOGE(FS_TAG, "SD: releitura falhou, destino preservado: %s", dest);
        ok = false;
    }
    if (ok && replaceFile(tmp, dest)) return true;
    unlink(tmp);
    return false;
}

bool FileSystem::writeTextFile(const char* path, const char* content) {
    return content && writeFileAtomic(path, content, strlen(content));
}

bool FileSystem::writeFileAtomic(const char* path, const void* data, size_t len) {
    if (!pathOk(path) || (data == nullptr && len > 0)) return false;
    celer::file_replace::Path tmp;
    FILE* f = celer::file_replace::openTemp(path, tmp);
    if (!f) return false;
    const bool wrote = len == 0 || fwrite(data, 1, len, f) == len;
    const uint32_t crc = wrote && strncmp(path, "/sd/", 4) == 0
        ? celer::checksum::crc32(static_cast<const uint8_t*>(data), len) : 0;
    return finishWrite(f, tmp.get(), path, wrote, len, crc);
}

bool FileSystem::appendTextFile(const char* path, const char* content) {
    if (!pathOk(path) || content == nullptr) return false;

    FILE* f = fopen(path, "ab");
    if (f == nullptr) return false;

    size_t len = strlen(content);
    bool ok = (fwrite(content, 1, len, f) == len);
    ok = (fclose(f) == 0) && ok;  // flush no fclose: disco cheio aparece aqui
    return ok;
}

bool FileSystem::exists(const char* path) {
    if (!pathOk(path)) return false;
    struct stat st;
    return stat(path, &st) == 0;
}

bool FileSystem::deleteFile(const char* path) {
    if (!pathOk(path)) return false;
    return unlink(path) == 0;
}

bool FileSystem::formatLittleFS() {
    ESP_LOGI(FS_TAG, "Formatando LittleFS...");
    return esp_littlefs_format("littlefs") == ESP_OK;
}

int FileSystem::listDir(const char* dirPath, std::string* resultFiles, int maxFiles) {
    // Mesmo jail das demais entradas publicas; "/" fica porque e a raiz
    // sintetica do VFS do IDF (lista os pontos de montagem — o `ls /` do
    // shell depende disso, ver CelerShell cmdLs).
    if (dirPath == nullptr || resultFiles == nullptr) return 0;
    if (!pathOk(dirPath) && strcmp(dirPath, "/") != 0) return 0;

    DIR* dir = opendir(dirPath);
    if (dir == nullptr) return 0;

    int count = 0;
    struct dirent* ent;
    while ((ent = readdir(dir)) != nullptr && count < maxFiles) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;

        std::string fullPath = dirPath;
        if (!kstr::endsWith(fullPath, "/")) fullPath += "/";
        fullPath += ent->d_name;
        resultFiles[count++] = fullPath;
    }
    closedir(dir);
    return count;
}

int FileSystem::listDirectory(const char* dirPath, FileEntry* entries, int maxEntries) {
    // Mesmo jail das demais entradas publicas; "/" fica por causa do `ls /`
    // do shell (raiz sintetica do VFS — ver listDir).
    if (dirPath == nullptr || entries == nullptr) return 0;
    if (!pathOk(dirPath) && strcmp(dirPath, "/") != 0) return 0;

    DIR* dir = opendir(dirPath);
    if (dir == nullptr) return 0;

    int count = 0;
    struct dirent* ent;
    while ((ent = readdir(dir)) != nullptr && count < maxEntries) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;

        entries[count].name = ent->d_name;

        std::string fullPath = dirPath;
        if (!kstr::endsWith(fullPath, "/")) fullPath += "/";
        fullPath += entries[count].name;
        entries[count].path = fullPath;

        if (ent->d_type == DT_DIR) {
            entries[count].isDir = true;
        } else if (ent->d_type == DT_UNKNOWN) {
            struct stat st;
            entries[count].isDir = (stat(fullPath.c_str(), &st) == 0 && S_ISDIR(st.st_mode));
        } else {
            entries[count].isDir = false;
        }

        count++;
    }
    closedir(dir);
    return count;
}

bool FileSystem::readCalData(uint16_t* calData) {
    FILE* f = fopen("/local/touch_cal_p.bin", "rb");
    if (f == nullptr) return false;
    bool ok = (fread(calData, 1, 10, f) == 10);
    fclose(f);
    return ok;
}

bool FileSystem::writeCalData(uint16_t* calData) {
    // Atomico (tmp + rename): o "wb" direto truncava a calibracao valida e
    // um reset/disco cheio no meio deixava o arquivo com menos de 10 bytes
    // — o boot seguinte caia no calibrador. Erro de fwrite/fclose (disco
    // cheio) volta como false.
    return writeFileAtomic("/local/touch_cal_p.bin", calData, 10);
}

bool FileSystem::copyFile(const char* srcPath, const char* dstPath) {
    if (!pathOk(srcPath) || !pathOk(dstPath)) return false;

    FILE* src = fopen(srcPath, "rb");
    if (src == nullptr) return false;

    struct stat st;
    if (fstat(fileno(src), &st) != 0 || !S_ISREG(st.st_mode)) {
        fclose(src);
        return false;
    }

    celer::file_replace::Path tmp;
    FILE* dst = celer::file_replace::openTemp(dstPath, tmp);
    if (dst == nullptr) {
        fclose(src);
        return false;
    }

    // 4 KB = setor/bloco tipico do FAT e do LittleFS: ~4-8x menos chamadas
    // que os 512 B de antes (instalar app do SD ficava lento)
    constexpr size_t BUF = 4096;
    uint8_t* buf = (uint8_t*)malloc(BUF);
    bool ok = buf != nullptr;
    size_t n;
    uint64_t copied = 0;
    uint32_t crc = 0;
    const bool sd = strncmp(dstPath, "/sd/", 4) == 0;
    while (ok && (n = fread(buf, 1, BUF, src)) > 0) {
        if (sd) crc = celer::checksum::crc32(buf, n, crc);
        copied += n;
        if (fwrite(buf, 1, n, dst) != n) ok = false;
    }
    if (ferror(src) || copied != (uint64_t)st.st_size) ok = false;
    free(buf);
    if (fclose(src) != 0) ok = false;
    return finishWrite(dst, tmp.get(), dstPath, ok, copied, crc);
}

// Teto de profundidade dos caminhadores recursivos: o mesmo motivo do
// removeTreeDepth (arvore adversarial profunda — sideload no SD com LFN
// longo — estourava a pilha do chamador; aqui cada nivel carrega strings).
constexpr int kWalkMaxDepth = 24;

static int countFilesInDirDepth(const char* dirPath, int depth) {
    if (depth > kWalkMaxDepth) return 0;
    DIR* dir = opendir(dirPath);
    if (dir == nullptr) return 0;

    int count = 0;
    struct dirent* ent;
    while ((ent = readdir(dir)) != nullptr) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;

        bool isDir;
        if (ent->d_type == DT_DIR) isDir = true;
        else if (ent->d_type == DT_UNKNOWN) {
            std::string full = std::string(dirPath) + "/" + ent->d_name;
            struct stat st;
            isDir = (stat(full.c_str(), &st) == 0 && S_ISDIR(st.st_mode));
        } else isDir = false;

        if (!isDir) {
            count++;
        } else {
            std::string subPath = dirPath;
            if (!kstr::endsWith(subPath, "/")) subPath += "/";
            subPath += ent->d_name;
            count += countFilesInDirDepth(subPath.c_str(), depth + 1);
        }
    }
    closedir(dir);
    return count;
}

int FileSystem::countFilesInDir(const char* dirPath) {
    // Mesmo jail dos outros caminhadores (removeTree/copyTree checam na
    // entrada; este tambem precisa: o caminhamento sai do jail do prefixo).
    if (!pathOk(dirPath)) return 0;
    return countFilesInDirDepth(dirPath, 0);
}

namespace {
struct CopyProgress {
    int copied = 0;
    int total = 1;
    void (*cb)(int, int) = nullptr;
};

bool copyTree(const std::string& srcDir, const std::string& dstDir, CopyProgress& pr, int depth) {
    // mesmo teto dos outros caminhadores (kWalkMaxDepth acima): arvore
    // adversarial profunda nao pode estourar a pilha do chamador
    if (depth > kWalkMaxDepth) return false;
    // mkdirs: o destino pode ser uma arvore nova inteira (backup/restaurar
    // para pasta que ainda nao existe) — o mkdir de um nivel so cobria o
    // ultimo componente
    if (!FileSystem::mkdirs(dstDir.c_str())) return false;
    DIR* dir = opendir(srcDir.c_str());
    if (dir == nullptr) return false;

    bool ok = true;
    while (ok) {
        errno = 0;
        struct dirent* ent = readdir(dir);
        if (!ent) {
            ok = errno == 0;  // cartao removido nao e fim da pasta
            break;
        }
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        std::string src = srcDir + (kstr::endsWith(srcDir, "/") ? "" : "/") + ent->d_name;
        std::string dst = dstDir + (kstr::endsWith(dstDir, "/") ? "" : "/") + ent->d_name;

        bool isDir;
        if (ent->d_type == DT_DIR) isDir = true;
        else if (ent->d_type == DT_UNKNOWN) {
            struct stat st;
            isDir = (stat(src.c_str(), &st) == 0 && S_ISDIR(st.st_mode));
        } else isDir = false;

        if (isDir) {
            ok = copyTree(src, dst, pr, depth + 1);
        } else {
            ok = FileSystem::copyFile(src.c_str(), dst.c_str());
            if (!ok) ESP_LOGW(FS_TAG, "copia falhou: %s -> %s", src.c_str(), dst.c_str());
            if (ok && pr.cb) pr.cb(++pr.copied, pr.total);
            taskYIELD();
        }
    }
    return closedir(dir) == 0 && ok;
}
}  // namespace

bool FileSystem::copyDirectory(const char* srcDir, const char* destDir, void (*progressCb)(int current, int total)) {
    if (!srcDir || !destDir || !pathOk(srcDir) || !pathOk(destDir)) return false;
    CopyProgress pr;
    // Sem barra de progresso (cp -r), evita percorrer a arvore duas vezes.
    if (progressCb) {
        pr.total = countFilesInDir(srcDir);
        if (pr.total <= 0) pr.total = 1;
        pr.cb = progressCb;
    }
    return copyTree(srcDir, destDir, pr, 0);
}

std::string FileSystem::parseJsonValue(const std::string& json, const char* key) {
    if (key == nullptr) return "";
    // app.json e update.json usam campos de topo. Uma chave em metadados
    // ou um valor igual ao nome do campo nao identifica o valor procurado.
    size_t pos = 0;
    if (!celer::app_manifest_detail::keyValuePos(json, key, pos)) return "";
    while (pos < json.size() && celer::app_manifest_detail::isSpace(json[pos])) ++pos;
    const int valStart = (int)pos;
    if (valStart >= (int)json.length()) return "";

    if (json[valStart] == '"') {
        // Fecha a string respeitando escapes (\" e \\): antes a primeira
        // aspa escapada encerrava o valor (update.json com URL/version
        // contendo \" quebrava o OTA silenciosamente)
        int valEnd = -1;
        for (int i = valStart + 1; i < (int)json.length(); ++i) {
            char c = json[i];
            if (c == '\\') { ++i; continue; }
            if (c == '"') { valEnd = i; break; }
        }
        if (valEnd == -1) return "";
        // Destranspila o JSON (manifest: version/firmware_url/changelog).
        // \uXXXX vira UTF-8: o json.dumps do ota_server publica acentos
        // escapados e eles apareciam como "u00e9" na tela.
        std::string out;
        out.reserve(valEnd - valStart);
        for (int i = valStart + 1; i < valEnd; ++i) {
            if (json[i] != '\\' || i + 1 >= valEnd) { out += json[i]; continue; }
            char e = json[++i];
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case '/': out += '/';  break;
                case 'u': {
                    unsigned cp = 0;
                    bool hexOk = i + 4 < valEnd;
                    for (int k = 1; k <= 4 && hexOk; k++) {
                        const char h = json[i + k];
                        int d;
                        if (h >= '0' && h <= '9') d = h - '0';
                        else if (h >= 'a' && h <= 'f') d = h - 'a' + 10;
                        else if (h >= 'A' && h <= 'F') d = h - 'A' + 10;
                        else { hexOk = false; break; }
                        cp = (cp << 4) | (unsigned)d;
                    }
                    if (!hexOk) { out += 'u'; break; }  // \u ilegivel: literal
                    i += 4;
                    if (cp < 0x80) {
                        out += (char)cp;
                    } else if (cp < 0x800) {
                        out += (char)(0xC0 | (cp >> 6));
                        out += (char)(0x80 | (cp & 0x3F));
                    } else {
                        out += (char)(0xE0 | (cp >> 12));
                        out += (char)(0x80 | ((cp >> 6) & 0x3F));
                        out += (char)(0x80 | (cp & 0x3F));
                    }
                    break;
                }
                default: out += e;     break;  // \\ e \" (e \x literal)
            }
        }
        return out;
    } else {
        int valEnd = valStart;
        while (valEnd < (int)json.length() && json[valEnd] != ',' && json[valEnd] != '}' && json[valEnd] != '\n') valEnd++;
        std::string val = kstr::trim(json.substr(valStart, valEnd - valStart));
        if (val == "null") return "";  // campo explicitamente vazio
        return val;
    }
}

int FileSystem::parseJsonStringMap(const std::string& json, JsonStringPair* out, int maxPairs) {
    return celer::parseJsonStringMap(json, out, maxPairs);  // Utils/JsonMap.h
}

bool FileSystem::mkdir(const char* path) {
    if (!pathOk(path)) return false;
    return ::mkdir(path, 0775) == 0 || errno == EEXIST;
}

bool FileSystem::mkdirs(const char* path) {
    if (!pathOk(path)) return false;
    // Caminha componente a componente ("/local/data/pkg/sub"): o que existe
    // tem que ser pasta DE VERDADE (o que falta nasce com 0775). O teto
    // conta so os CRIADOS: pais pre-existentes nao consomem o orcamento.
    // stat e nao lstat: o VFS do ESP-IDF nao implementa lstat, e os pontos
    // de montagem (LittleFS/FATFS/SD) nao tem symlink — no device o stat
    // e o lstat sao o mesmo teste.
    const size_t len = strlen(path);
    if (len == 0 || len >= 128) return false;
    char cur[128];
    memcpy(cur, path, len + 1);
    int created = 0;
    for (size_t i = 1; i <= len; i++) {
        if (cur[i] != '/' && cur[i] != '\0') continue;
        const char saved = cur[i];
        cur[i] = '\0';
        struct stat st;
        if (stat(cur, &st) == 0) {
            if (!S_ISDIR(st.st_mode)) return false;
        } else {
            if (++created > 10) return false;
            if (::mkdir(cur, 0775) != 0 && errno != EEXIST) return false;
        }
        cur[i] = saved;
    }
    return true;
}

bool FileSystem::rmdir(const char* path) {
    if (!pathOk(path)) return false;
    return ::rmdir(path) == 0;
}

namespace {
// Teto de profundidade do removeTree: cada nivel e um frame com vetor+strings
// na pilha do chamador (shell 6 KB); uma arvore adversarial profunda
// (sideload no SD com LFN longo) estourava a pilha antes de terminar
constexpr int kRemoveTreeMaxDepth = 24;

bool removeTreeDepth(const char* path, int depth) {
    if (!pathOk(path)) return false;
    if (depth > kRemoveTreeMaxDepth) return false;
    DIR* dir = opendir(path);
    if (dir == nullptr) return false;
    bool ok = true;
    struct dirent* ent;
    // coleta antes de apagar: remover durante o readdir pula entradas no FAT
    std::vector<std::pair<std::string, bool>> items;
    while ((ent = readdir(dir)) != nullptr) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        std::string full = std::string(path) + (kstr::endsWith(path, "/") ? "" : "/") + ent->d_name;
        bool isDir = ent->d_type == DT_DIR;
        if (ent->d_type == DT_UNKNOWN) {
            struct stat st;
            isDir = stat(full.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
        }
        items.emplace_back(full, isDir);
    }
    closedir(dir);
    for (const auto& it : items) {
        ok = it.second ? removeTreeDepth(it.first.c_str(), depth + 1) : (unlink(it.first.c_str()) == 0);
        if (!ok) return false;
    }
    return ::rmdir(path) == 0;
}
}  // namespace

bool FileSystem::removeTree(const char* path) {
    return removeTreeDepth(path, 0);
}

bool FileSystem::isDirectory(const char* path) {
    if (!pathOk(path)) return false;
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

bool FileSystem::isFile(const char* path) {
    if (!pathOk(path)) return false;
    struct stat st;
    return stat(path, &st) == 0 && !S_ISDIR(st.st_mode);
}

bool FileSystem::renameFile(const char* pathFrom, const char* pathTo) {
    if (!pathOk(pathFrom) || !pathOk(pathTo)) return false;
    return replaceFile(pathFrom, pathTo);
}

size_t FileSystem::getFileSize(const char* path) {
    if (!pathOk(path)) return 0;
    struct stat st;
    if (stat(path, &st) != 0 || S_ISDIR(st.st_mode)) return 0;
    return (size_t)st.st_size;
}

time_t FileSystem::getLastModified(const char* path) {
    if (!pathOk(path)) return 0;
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return st.st_mtime;
}

bool FileSystem::sdMounted() {
#if CONFIG_CELEROS_SD_CARD
    return s_sd_card != nullptr;
#else
    return false;
#endif
}

bool FileSystem::sdScanBusy() {
#if CONFIG_CELEROS_SD_CARD
    return s_sdFreeBusy;
#else
    return false;
#endif
}

// ---------------------------------------------------------------------------
// Espaco do LittleFS com cache curto.
//
// esp_littlefs_info() conta os bytes usados com lfs_fs_traverse: uma varredura
// do filesystem INTEIRO (~1 s num /local de 3,5 MB cheio) dentro da task da
// UI. Um app que pede o espaco livre por quadro (card da lista de apps do
// Settings) segurava a CPU nessa varredura sem ceder, o IDLE0 nao rodava e o
// Task Watchdog REINICIAVA a placa (coredump 2026-10-28:
// getFreeSpace -> esp_littlefs_info -> lfs_fs_traverse -> memcpy).
// Total/usado sao os mesmos para todo chamador dentro do intervalo: cache de
// 5 s + TWDT renovado antes da varredura, e o custo vira 1 varredura a cada
// 5 s no lugar de uma por quadro.
// ---------------------------------------------------------------------------
static uint32_t s_lfsInfoAtMs = 0;      // 0 = nunca medido
static size_t s_lfsTotal = 0, s_lfsUsed = 0;
static constexpr uint32_t kLfsInfoTtlMs = 5000;

static bool lfsSpaceInfo(size_t* total, size_t* used) {
    uint32_t nowMs = (uint32_t)(esp_timer_get_time() / 1000);
    if (s_lfsInfoAtMs == 0 || (uint32_t)(nowMs - s_lfsInfoAtMs) > kLfsInfoTtlMs) {
        size_t t = 0, u = 0;
        // So a task INSCRITA no TWDT e alimentada por este reset; nas outras
        // (usb_link/svchost/shell) ele so imprime "task not found" no console.
        if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_reset();
        if (esp_littlefs_info("littlefs", &t, &u) == ESP_OK) {
            s_lfsTotal = t;
            s_lfsUsed = u;
            s_lfsInfoAtMs = nowMs ? nowMs : 1;
        } else if (s_lfsInfoAtMs == 0) {
            return false;  // nunca medido: nao ha numero para dar
        }
        // falhou mas existe medida anterior: serve a ultima (abaixo). O
        // return antecipado de antes devolvia true com *total/*used INTOCADOS
        // e o chamador lia 0 livre (disco cheio) numa falha transitoria.
    }
    *total = s_lfsTotal;
    *used = s_lfsUsed;
    return true;
}

uint64_t FileSystem::getTotalSpace(const char* drive) {
    if (drive == nullptr) return 0;
#if CONFIG_CELEROS_SD_CARD
    if (strncmp(drive, "/sd", 3) == 0) {
        if (s_sd_card == nullptr) return 0;
        if (!s_sdFreeReady) {
            // contagem ainda nao pronta: o f_getfree varreria (ou esperaria o
            // lock da varredura). Capacidade crua do cartao (CSD) — difere do
            // volume FAT so pelas tabelas/area reservada.
            return (uint64_t)s_sd_card->csd.capacity * (uint64_t)s_sd_card->csd.sector_size;
        }
        FATFS* fs = nullptr;
        DWORD freeClusters = 0;
        if (f_getfree("0:", &freeClusters, &fs) != FR_OK || fs == nullptr) return 0;
        return (uint64_t)(fs->n_fatent - 2) * fs->csize * 512ULL;
    }
#endif
    if (strncmp(drive, "/local", 6) == 0) {
        size_t total = 0, used = 0;
        if (!lfsSpaceInfo(&total, &used)) return 0;
        return total;
    }
    return 0;
}

uint64_t FileSystem::getUsedSpace(const char* drive) {
    if (drive == nullptr) return 0;
#if CONFIG_CELEROS_SD_CARD
    if (strncmp(drive, "/sd", 3) == 0) {
        if (s_sd_card == nullptr || !s_sdFreeReady) return 0;  // desconhecido (ver getFreeSpace)
        uint64_t total = getTotalSpace(drive);
        uint64_t freeB = getFreeSpace(drive);
        return total > freeB ? (total - freeB) : 0;
    }
#endif
    if (strncmp(drive, "/local", 6) == 0) {
        size_t total = 0, used = 0;
        if (!lfsSpaceInfo(&total, &used)) return 0;
        return used;
    }
    return 0;
}

uint64_t FileSystem::getFreeSpace(const char* drive) {
    if (drive == nullptr) return 0;
#if CONFIG_CELEROS_SD_CARD
    if (strncmp(drive, "/sd", 3) == 0) {
        // 0 = desconhecido enquanto a varredura nao termina (a App Store ja
        // trata 0 assim; quem bloqueasse aqui travava a task main)
        if (s_sd_card == nullptr || !s_sdFreeReady) return 0;
        FATFS* fs = nullptr;
        DWORD freeClusters = 0;
        if (f_getfree("0:", &freeClusters, &fs) != FR_OK || fs == nullptr) return 0;
        return (uint64_t)freeClusters * fs->csize * 512ULL;
    }
#endif
    if (strncmp(drive, "/local", 6) == 0) {
        size_t total = 0, used = 0;
        if (!lfsSpaceInfo(&total, &used)) return 0;
        return total > used ? (total - used) : 0;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// MD5 — implementacao da ROM da Espressif (mbedtls 3.x esconde o MD5 como
// API privada; a ROM expoe direto e o hash precisa continuar MD5 porque e
// formato publicado: System.getFileMD5 do JS e PIN do Settings)
// ---------------------------------------------------------------------------

#include "esp_rom_md5.h"

std::string FileSystem::getFileMD5(const char* path) {
    if (!pathOk(path)) return "";
    FILE* f = fopen(path, "rb");
    if (f == nullptr) return "";
    // pasta aberta: o fread falha e o MD5 sairia o de um arquivo VAZIO
    // (d41d8...) como se a "copia" tivesse integridade
    struct stat st;
    if (fstat(fileno(f), &st) != 0 || S_ISDIR(st.st_mode)) {
        fclose(f);
        return "";
    }

    md5_context_t ctx;
    esp_rom_md5_init(&ctx);

    uint8_t buffer[512];
    size_t len;
    while ((len = fread(buffer, 1, sizeof(buffer), f)) > 0) {
        esp_rom_md5_update(&ctx, buffer, (uint32_t)len);
    }
    fclose(f);

    uint8_t hash[16];
    esp_rom_md5_final(hash, &ctx);

    std::string hexHash;
    for (int i = 0; i < 16; i++) {
        char buf[3];
        sprintf(buf, "%02x", hash[i]);
        hexHash += buf;
    }
    return hexHash;
}
