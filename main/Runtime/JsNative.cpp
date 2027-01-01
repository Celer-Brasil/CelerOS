// Codigo nativo carregavel — SPIKE (API 57, CONFIG_CELEROS_JS_NATIVE).
//
// O pacote inclui blobs CLRN por arquitetura (tools/native/build_core.py).
// O loader confere chip e SHA256, reloca a imagem e aloca a scratch em
// outro bloco. Xtensa usa aliases para instrucao/dados. RV32 usa a mesma
// janela de PSRAM e precisa manter codigo e globais a distancia fixa.
//
// v1: cabecalho de 96 B e imagem. v2: 128 B, imagem e tabela de relocacoes.
// Entradas: uint32_t fn(void* scratch, int32_t a0, int32_t a1).
//
// Seguranca: codigo nativo e ring-0 — o sandbox Duktape acaba aqui. O
// loader verifica o sha256 do cabecalho contra o conteudo ANTES de
// mapear/executar (integridade: truncamento/corrupcao/latereco nao roda;
// nao e autenticidade — quem reescreve o blob reescreve o digest junto).
// O spike nao adiciona permissao; a infra completa desenha consentimento +
// assinatura ECDSA (mesma chave de OTA) no estudo.
//
// Estado por app: os blobs saem no JSBindings::init do proximo app
// (jsNativeReset, malloc incluso) — molde jsPhysicsReset.

#include "JsInternal.h"
#include "NativeVideo.h"
#include "NativeAppArena.h"
#include "../Kernel/MemoryManager.h"
#include "../../tools/native/common/celer_app.h"
#if CONFIG_CELEROS_LP_GAME
#include "../Hardware/LpGame.h"
#endif
#if CONFIG_CELEROS_NATIVE_APPS
#include "../UI/Kui.h"
#include "NativeTouch.h"
#include "NativeInput.h"
#include "../Utils/AppPerms.h"
#include "../../tools/native/common/celer_asset_reader.h"
#include "../../tools/native/common/celer_audio_bank.h"
#include "esp_rom_crc.h"
#include "../Display/ScreenPower.h"
#include "../Kernel/DeviceStats.h"
#endif
#include "../../tools/native/common/celer_io.h"
#include "../Kernel/CrashRecord.h"
#include "JsFsJail.h"
#include "../USBDevice/LogSink.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#if CONFIG_CELEROS_NATIVE_JOBS
#include "freertos/idf_additions.h"
#endif
#include "esp_heap_caps.h"
#include "esp_cache.h"
#include "esp_memory_utils.h"
#include "esp_mmu_map.h"
#include "esp_timer.h"
#include "esp_async_memcpy.h"
#include "psa/crypto.h"  // sha256 do blob (mbedTLS 4/TF-PSA: sem mbedtls/sha256.h)

#if CONFIG_CELEROS_AUDIO
#include "../Hardware/AudioPlayer.h"
#endif

namespace {

constexpr uint32_t kMagic = 0x4E524C43u;  // "CLRN" (le do builder)
constexpr uint32_t kHeaderSize = 96;      // v1 (computacao pura)
constexpr uint32_t kHeaderSizeV2 = 128;   // v2: data/bss/relocacao
// Teto da IMAGEM+BSS mapeada (v2): bssOff/bssSize vem do cabecalho como u32
// soltos — sem teto, bssOff+bssSize enrola em 32 bits e vira alocacao
// pequena com memset/fread de GB (corrupcao de heap) ou um pedido absurdo.
#if CONFIG_IDF_TARGET_ESP32S31
constexpr uint32_t kMaxImgSpan = 12 * 1024 * 1024;
#else
constexpr uint32_t kMaxImgSpan = 4 * 1024 * 1024;
#endif
constexpr uint32_t kMaxRelocs = 16384;     // teto de sanidade da tabela (64 KB)
constexpr uint32_t kRelocChunk = 64;       // sites por leitura de pilha (256 B)
constexpr uint32_t kMaxEntries = 8;
// Regiao fast (header +76, API 60): estado quente do core na RAM INTERNA. O
// teto e a folga protegem o heap interno do sistema (WiFi/BLE/TLS): sem
// sobra, a regiao fica no .bss (PSRAM) e o core so roda mais devagar.
constexpr uint32_t kMaxFast = 64 * 1024;
constexpr size_t kFastReserve = 40 * 1024;    // folga no TOTAL interno livre
constexpr size_t kFastBlockSlack = 8 * 1024;  // e no maior bloco apos a regiao
constexpr int kMaxModules = 2;
#if CONFIG_IDF_TARGET_ESP32S31
constexpr uint32_t kChip = 2;  // CLRN RV32, PSRAM com endereco unico
#elif CONFIG_IDF_TARGET_ESP32S3
constexpr uint32_t kChip = 1;  // esp32s3
#else
constexpr uint32_t kChip = 0;  // esp32 (nao deve existir: sem PSRAM nao ha rota)
#endif

// Limite por imagem executavel, sem cabecalho ou tabela. A S31 carrega
// da PSRAM sob demanda. A alocacao tambem depende do maior bloco livre.
// Preservar a janela de instrucoes menor no mapeamento Xtensa.
constexpr uint32_t kMaxBlob = kChip == 2 ? kMaxImgSpan : 512u * 1024u;

// Assinatura unica de entrada do formato (builder e blob de teste casam):
//   uint32_t fn(void* scratch, int32_t a0, int32_t a1);
typedef uint32_t (*NativeEntry)(void*, int32_t, int32_t);

struct VideoTarget {
    uint16_t* fb;
    unsigned stride, rows, x, y, w, h;
};

struct NativeModule {
    uint8_t* code;       // alias EXECUTAVEL da imagem (mmap I-window ou RAM interna)
    uint8_t* scratch;    // dados do core em PSRAM (bloco separado)
    uint8_t* data;       // alias de DADOS da imagem (bloco PSRAM do mmap)
    void* mmap_vaddr;    // base mapeada (para esp_mmu_unmap)
    uint8_t* fast;       // Xtensa fast section or second RV32 APP1 arena
    void* videoWork;
    size_t videoBytes;
    size_t blobSize;
    size_t dataSpan;     // imagem e BSS contigua, sem as arenas RAM1/RAM2
    size_t scratchSize;
    FILE* stream;
    uint32_t streamSize;
    TaskHandle_t painter;
    SemaphoreHandle_t painted;
    TaskHandle_t frameOwner;
    bool directVideo;
    bool swapVideo;
#if CONFIG_CELEROS_NATIVE_JOBS
    bool jobs;
#endif
    const VideoTarget* target;
    void (*paint)(void*);
    void* paintArg;
    uint32_t entries[kMaxEntries];
    int entryCount;
#if CONFIG_CELEROS_AUDIO
    AudioPlayer::PcmFeed* feed;  // dreno de PCM do modulo (nativeAudio)
#endif
#if CONFIG_CELEROS_LP_GAME
    LpGame* lp;                  // enxame no LP para modulos CIO1
#endif
};

NativeModule* s_swapOwner = nullptr;
NativeModule s_modules[kMaxModules];  // estatico: nasce zero

NativeModule* moduleAt(int id) {
    if (id < 1 || id > kMaxModules) return nullptr;
    NativeModule* m = &s_modules[id - 1];
    return m->code != nullptr ? m : nullptr;
}

// Um trabalho por vez, limitado a duracao da chamada nativa. O semaforo
// protege o tempo de vida do painel, da pilha do chamador e da imagem.
void frameWorker(void* arg) {
    auto* m = static_cast<NativeModule*>(arg);
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        auto fn = m->paint;
        if (fn) fn(m->paintArg);
        xSemaphoreGive(m->painted);
        if (!fn) break;
    }
#if CONFIG_CELEROS_NATIVE_JOBS
    // The owner deletes the suspended task and frees its capability stack.
    // Self-deletion with vTaskDeleteWithCaps would require a temporary task.
    for (;;) vTaskSuspend(nullptr);
#else
    vTaskDelete(nullptr);
#endif
}

int forkFrame(void* ctx, void (*fn)(void*), void* arg) {
    auto* m = static_cast<NativeModule*>(ctx);
    if (portNUM_PROCESSORS < 2 || !fn || m->paint ||
        m->frameOwner != xTaskGetCurrentTaskHandle() ||
        uintptr_t(fn) - uintptr_t(m->code) >= m->blobSize) return 0;
    if (!m->painter) {
        m->painted = xSemaphoreCreateBinary();
        if (!m->painted) return 0;
        // Only an explicitly opted-in job module needs the larger stack.
        unsigned bytes = 4096;
#if CONFIG_CELEROS_NATIVE_JOBS
        if (m->jobs) bytes = 12 * 1024;
        // INTERNAL alone can select LP RAM on S31. Keep the stack on HP
        // SRAM even for the scalar half. If unavailable, let CLRN run inline.
        constexpr unsigned caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT | MALLOC_CAP_DMA;
        if (xTaskCreatePinnedToCoreWithCaps(frameWorker, "clrn-video", bytes, m, 2,
                &m->painter, 1 - xPortGetCoreID(), caps) != pdPASS) {
#else
        if (xTaskCreatePinnedToCore(frameWorker, "clrn-video", bytes, m, 2,
                                    &m->painter, 1 - xPortGetCoreID()) != pdPASS) {
#endif
            vSemaphoreDelete(m->painted);
            m->painted = nullptr;
            m->painter = nullptr;
            return 0;
        }
    }
    m->paintArg = arg;
    m->paint = fn;
    xTaskNotifyGive(m->painter);
    return 1;
}

void joinFrame(void* ctx) {
    auto* m = static_cast<NativeModule*>(ctx);
    if (!m->paint || m->painter == xTaskGetCurrentTaskHandle()) return;
    xSemaphoreTake(m->painted, portMAX_DELAY);
    m->paint = nullptr;
    m->paintArg = nullptr;
}

void releaseVideoWork(NativeModule* m) {
    if (m->videoWork) heap_caps_free(m->videoWork);
    m->videoWork = nullptr;
    m->videoBytes = 0;
}

void releaseWorker(NativeModule* m) {
    if (!m->painter) return;
    joinFrame(m);
    xTaskNotifyGive(m->painter);  // paint nulo encerra a tarefa
    xSemaphoreTake(m->painted, portMAX_DELAY);
#if CONFIG_CELEROS_NATIVE_JOBS
    while (eTaskGetState(m->painter) != eSuspended) vTaskDelay(1);
    vTaskDeleteWithCaps(m->painter);
#endif
    vSemaphoreDelete(m->painted);
    m->painter = nullptr;
    m->painted = nullptr;
}

// CLRN v2 opt-in. Le por posicao sem copiar o arquivo todo para a PSRAM.
int32_t streamOpen(void* ctx, const char* path) {
    auto* m = static_cast<NativeModule*>(ctx);
    if (m->stream) fclose(m->stream);
    m->stream = nullptr;
    m->streamSize = 0;
    if (!path) return 0;
    if (strlen(path) > kJsPathMax || !fsPathAllowed(path)) return -1;
    FILE* f = fopen(path, "rb");
    if (!f) return -1;
    long end = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    if (end < 0) { fclose(f); return -1; }
    m->stream = f;
    m->streamSize = (uint32_t)end;
    return end;
}

void streamYield() {
    CelerKernel::noteAppYield();
    esp_task_wdt_reset();
    vTaskDelay(1);
}

int32_t streamRead(void* ctx, uint32_t offset, void* out, uint32_t len) {
    auto* m = static_cast<NativeModule*>(ctx);
    if (!m->stream || !out || offset > m->streamSize || len > m->streamSize - offset)
        return -1;
    if (fseek(m->stream, (long)offset, SEEK_SET)) return -1;
    uint32_t got = 0;
    while (got < len) {
        uint32_t chunk = len - got > 65536 ? 65536 : len - got;
        if (fread((uint8_t*)out + got, 1, chunk, m->stream) != chunk) return -1;
        got += chunk;
        if (got < len) streamYield();
    }
    return (int32_t)got;
}

void streamLog(const char* message) {
    celer_log_printf("[CLRN] %.192s\n", message);
}

#if CONFIG_CELEROS_LP_GAME
uint32_t ioSwarmSubmit(void* ctx, const void* src, unsigned count, unsigned batch) {
    auto* m = static_cast<NativeModule*>(ctx);
    if (!m || !src) return 0;
    if (!m->lp) m->lp = new (std::nothrow) LpGame();
    return m->lp ? m->lp->submitBatch(static_cast<const CelerAgent*>(src), count, batch) : 0;
}

int ioSwarmTake(void* ctx, uint32_t ticket, void* dst, unsigned batch) {
    auto* m = static_cast<NativeModule*>(ctx);
    return (m && m->lp) ? m->lp->takeBatch(ticket, static_cast<CelerAgent*>(dst), batch) : 0;
}

void ioSwarmStop(void* ctx) {
    auto* m = static_cast<NativeModule*>(ctx);
    if (m && m->lp) m->lp->stopSession();
}

void releaseLp(NativeModule* m) {
    if (m && m->lp) {
        delete m->lp;
        m->lp = nullptr;
    }
}
#else
void releaseLp(NativeModule*) {}
#endif

uint32_t rd32(const uint8_t* p) {
    uint32_t v;
    memcpy(&v, p, 4);  // esp32 e little-endian: leitura direta
    return v;
}

}  // namespace

namespace {
void dmaFree();
}  // namespace

void jsNativeReset() {
#ifdef CELER_PANEL_PIPELINE
    if (s_swapOwner) CelerDisplay::finishBackFb();
#endif
    s_swapOwner = nullptr;
    // JSBindings::init do proximo app: blobs do anterior saem (malloc
    // incluso) e o PCM do modulo e encerrado. Roda tambem no boot.
    dmaFree();  // canal GDMA + blocos internos do nativeScreen
    for (int i = 0; i < kMaxModules; i++) {
#if CONFIG_CELEROS_AUDIO
        if (s_modules[i].feed != nullptr) {
            s_modules[i].feed->end();
            delete s_modules[i].feed;
            s_modules[i].feed = nullptr;
        }
#endif
        releaseWorker(&s_modules[i]);
        releaseVideoWork(&s_modules[i]);
        releaseLp(&s_modules[i]);
        streamOpen(&s_modules[i], nullptr);
        if (s_modules[i].code != nullptr) {
            if (s_modules[i].mmap_vaddr != nullptr)
                esp_mmu_unmap(s_modules[i].mmap_vaddr);
            heap_caps_free(s_modules[i].data);  // dono do bloco (mmap ou interno)
            s_modules[i].code = nullptr;
            s_modules[i].data = nullptr;
            s_modules[i].mmap_vaddr = nullptr;
        }
        if (s_modules[i].scratch != nullptr) {
            heap_caps_free(s_modules[i].scratch);
            s_modules[i].scratch = nullptr;
        }
        if (s_modules[i].fast != nullptr) {
            heap_caps_free(s_modules[i].fast);
            s_modules[i].fast = nullptr;
        }
    }
    // sem blob nenhum: o panic nao pode atribuir um crash a uma base morta
    // (addr2line com offset contra memoria ja liberada/remapeada)
    CrashRecord::setNativeExec(0);
}

static int loadClrn(const char* path, int32_t scratchKB, bool app);

duk_ret_t JSBindings::js_nativeLoad(duk_context* ctx) {
    const char* path = duk_require_string(ctx, 0);
    if (!fsPathAllowed(path)) {
        duk_error(ctx, DUK_ERR_RANGE_ERROR, "Native.load: caminho fora da jail");
    }
    // scratch padrao 128 KB, teto 6144 KB (API 62; era 2560). Estado de core
    // real: o NES usa ROM 1MB + framebuffer 120KB + quadro escalado 450KB +
    // carimbos; o SNES ~0,7 MB fixos + a ROM inteira (o Mario All-Stars tem
    // 2,5 MB). Acima do que a PSRAM tem, o alloc falha e o load devolve
    // erro ("PSRAM cheia") — o teto so barra pedido absurdo.
    int32_t scratchKB = duk_is_number(ctx, 1) ? duk_get_int(ctx, 1) : 128;
    if (scratchKB < 4) scratchKB = 4;
    if (scratchKB > 6144) scratchKB = 6144;

    if (!inService()) present();  // leitura de arquivo: quadro antes
    else esp_task_wdt_reset();    // svchost: present() reentraria o pump
    duk_push_int(ctx, loadClrn(path, scratchKB, false));
    return 1;
}

static int loadClrn(const char* path, int32_t scratchKB, bool app) {
    FILE* f = fopen(path, "rb");
    if (f == nullptr) {
        celer_log_printf("[Native] load: fopen falhou (%s)", path);
        return -1;
    }
    // Cabecalho v1 (96 B) ou v2 (128 B, relocavel): le 128 e aceita os dois
    // (hsize menor = campos v2 ausentes/zero).
    uint8_t hdr[kHeaderSizeV2];
    if (fread(hdr, 1, kHeaderSize, f) != kHeaderSize) {
        fclose(f);
        celer_log_printf("[Native] load: cabecalho curto");
        return -1;
    }
    uint32_t hsize = rd32(hdr + 4);
    if (rd32(hdr) != kMagic || (hsize != kHeaderSize && hsize != kHeaderSizeV2)) {
        fclose(f);
        celer_log_printf("[Native] load: magic/versao invalidos (magic=%08x hsize=%u)",
                         (unsigned)rd32(hdr), (unsigned)hsize);
        return -1;
    }
    if (hsize == kHeaderSizeV2 && fread(hdr + kHeaderSize, 1,
                                        kHeaderSizeV2 - kHeaderSize, f) !=
                                     kHeaderSizeV2 - kHeaderSize) {
        fclose(f);
        celer_log_printf("[Native] load: cabecalho v2 curto");
        return -1;
    }
    uint32_t blobSize = rd32(hdr + 8);
    uint32_t chip = rd32(hdr + 12);
    uint32_t api = rd32(hdr + 16);
    uint32_t entryCount = rd32(hdr + 20);
    // campos v2 (v1: zero — sem data/bss/reloc)
    uint32_t bssOff = hsize == kHeaderSizeV2 ? rd32(hdr + 56) : 0;
    uint32_t bssSize = hsize == kHeaderSizeV2 ? rd32(hdr + 60) : 0;
    uint32_t relocOff = hsize == kHeaderSizeV2 ? rd32(hdr + 64) : 0;
    uint32_t relocCount = hsize == kHeaderSizeV2 ? rd32(hdr + 68) : 0;
    uint32_t fastSize = hsize == kHeaderSizeV2 ? rd32(hdr + 76) : 0;
    // valida TUDO antes de alocar; recusa e silenciosa (-1) — o app ve o
    // resultado e decide (o motivo real fica no log)
    const bool isApp = hsize == kHeaderSizeV2 && rd32(hdr + 112) == CELER_APP_V1;
    if (isApp != app || (isApp && entryCount != 1) || chip != kChip || (kChip == 2 && hsize != kHeaderSizeV2) ||
        api > (uint32_t)CELEROS_API_LEVEL ||
        entryCount < 1 || entryCount > kMaxEntries ||
        blobSize < 4 || blobSize > kMaxBlob) {
        fclose(f);
        celer_log_printf("[Native] load: cabecalho invalido (chip=%u api=%u blob=%u)",
                         (unsigned)chip, (unsigned)api, (unsigned)blobSize);
        return -1;
    }
    // No RV32 os acessos a globais sao relativos ao PC. Mover parte do
    // .bss quebraria o acesso ao mesmo objeto por ponteiro e por simbolo.
    if (fastSize > bssSize || fastSize > kMaxFast || (kChip == 2 && fastSize)) {
        fclose(f);
        celer_log_printf("[Native] load: regiao fast invalida (%u de bss %u)",
                         (unsigned)fastSize, (unsigned)bssSize);
        return -1;
    }
    if (relocCount > kMaxRelocs) {
        fclose(f);
        celer_log_printf("[Native] load: %u relocs (max %u)",
                         (unsigned)relocCount, (unsigned)kMaxRelocs);
        return -1;
    }
    // A tabela vem LOGO APOS a imagem no formato v2 (build_core.py escreve
    // header + imagem + tabela). Em qualquer outro offset ela alias o
    // proprio cabecalho/imagem ou aponta fora do arquivo — recusa, o sha256
    // deixa passar bytes errados que por acaso cassem.
    if (relocCount > 0 && relocOff != hsize + blobSize) {
        fclose(f);
        celer_log_printf("[Native] load: tabela de relocs fora de lugar "
                         "(off %u, esperado %u)",
                         (unsigned)relocOff, (unsigned)(hsize + blobSize));
        return -1;
    }
    for (uint32_t i = 0; i < entryCount; i++) {
        // entrada tem que cair dentro do blob ALINHADA (offset relativo ao
        // inicio): o callx salta para code+offset cru — pc desalinhado e
        // InstrAlignError/reboot (as entradas do builder sao funcoes nm,
        // sempre multiplos de 4)
        uint32_t eo = rd32(hdr + 24 + 4 * i);
        if ((eo & 3u) || eo >= blobSize) {
            fclose(f);
            celer_log_printf("[Native] load: entrada %u invalida (%u de %u)",
                             (unsigned)i, (unsigned)eo, (unsigned)blobSize);
            return -1;
        }
    }

    // slot livre
    int slot = -1;
    for (int i = 0; i < kMaxModules; i++) {
        if (s_modules[i].code == nullptr) { slot = i; break; }
    }
    if (slot < 0) { fclose(f); return -1; }

    // EXECUCAO (bancada 2026-11-05): o S3 nao busca instrucao pela janela
    // de DADOS da PSRAM (InstructionFetchError). Dois caminhos, nesta ordem:
    //  1) bloco PSRAM mapeado na JANELA DE INSTRUCAO (esp_mmu_map EXEC) —
    //     mesmo caminho do XIP, sem gastar RAM interna; `base` = alias exec
    //     (fetch) e `baseData` = alias de dados (R/W). Relocacao de FUNCAO
    //     leva o alias exec (callx cai na janela); de dados/rodata, o alias
    //     de dados (store no alias exec faultaria).
    //  2) imagem+bss inteiros em RAM INTERNA (blob pequeno) se o mmap falhar.
    // O scratch do app e sempre um bloco PSRAM SEPARADO.
    size_t scratchSize = (size_t)scratchKB * 1024u;
    size_t imgSpan = blobSize;
    if (bssSize) {
        if ((size_t)bssOff < blobSize) {
            fclose(f);
            celer_log_printf("[Native] load: bss sobrepoe a imagem (%u+%u)",
                             (unsigned)bssOff, (unsigned)bssSize);
            return -1;
        }
        // wrap de u32 ou pedido absurdo (ex.: 0x80000000+0x80000000 = 0 ->
        // alocacao pequena com fread/memset de GB): teto antes da soma
        if (bssSize > kMaxImgSpan || bssOff > kMaxImgSpan - bssSize) {
            fclose(f);
            celer_log_printf("[Native] load: imagem+bss absurda (%u+%u, max %u)",
                             (unsigned)bssOff, (unsigned)bssSize,
                             (unsigned)kMaxImgSpan);
            return -1;
        }
        imgSpan = (size_t)bssOff + bssSize;
    }
    imgSpan = (imgSpan + 63u) & ~size_t(63u);
    const char* stage = "arena";
    bool retried = false;
    const auto psram = [&](size_t bytes) {
        auto allocate = [bytes] {
            return (uint8_t*)heap_caps_aligned_alloc(64, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        };
        // Medir antes de devolver os blocos anteriores. No maximo uma
        // recuperacao por load, mesmo com fallback RAM2 -> imagem unica.
        if (retried) return allocate();
        return MemoryManager::retry(stage, bytes, 64, [&] {
            auto* p = allocate();
            if (!p) retried = true;
            return p;
        });
    };
    // RV32 has no internal fast section. Use its ownership slot for the
    // second APP1 arena, with the same cleanup on failure and unload.
    uint8_t *baseData = nullptr, *scratch = nullptr, *fast = nullptr;
    NativeAppArena arena, extra;
    const size_t frameBytes = scratchSize;
    if (kChip == 2 && isApp && rd32(hdr + 72) == 1 && relocCount &&
        arena.layout(extra, rd32(hdr + 116), rd32(hdr + 120), bssOff, bssSize) &&
        arena.reserve(extra, frameBytes, baseData, scratch, fast, psram, heap_caps_free)) {
        scratchSize += arena.bytes;
    } else {
        arena = extra = {};
        stage = "imagem";
        baseData = psram(imgSpan);
    }
    uint8_t* base = baseData;
    void* mmapRoot = nullptr;
    bool mapped = false;
#if CONFIG_IDF_TARGET_ARCH_XTENSA
    if (baseData != nullptr) {
        const size_t page = 0x10000;  // CONFIG_MMU_PAGE_SIZE (S3)
        uintptr_t pa = (uintptr_t)baseData & ~(uintptr_t)(page - 1);
        size_t span = (((uintptr_t)baseData - pa) + imgSpan + page - 1) &
                      ~(page - 1);
        void* vaddr = nullptr;
        // EXEC|32BIT como o flash_mmap do IDF faz para CODIGO: o l32r do
        // literal pool e uma carga de 32 bits atraves da janela; sem 32BIT o
        // acesso falha (bancada: fault com addr = pc+3 = literal).
        esp_err_t merr = esp_mmu_map((esp_paddr_t)pa, span, MMU_TARGET_PSRAM0,
                                     (mmu_mem_caps_t)(MMU_MEM_CAP_EXEC | MMU_MEM_CAP_32BIT), 0,
                                     &vaddr);
        if (merr == ESP_OK) {
            base = (uint8_t*)vaddr + ((uintptr_t)baseData - pa);
            mapped = true;
            mmapRoot = vaddr;
        } else {
            celer_log_printf("[Native] load: mmap exec falhou (%d) — "
                             "caindo na RAM interna", (int)merr);
            heap_caps_free(baseData);
            baseData = nullptr;
            base = nullptr;
        }
    }
    if (base == nullptr) {
        base = (uint8_t*)heap_caps_aligned_alloc(
            64, imgSpan, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        baseData = base;
    }
#endif
    if (base == nullptr) {
        fclose(f);
        celer_log_printf("[Native] load: sem memoria para imagem+bss (%u B, maior bloco PSRAM %u B)",
                         (unsigned)imgSpan,
                         (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        return -1;
    }
    stage = "scratch";
    if (!scratch) scratch = psram(scratchSize);
    if (scratch == nullptr) {
        fclose(f);
        if (mapped) esp_mmu_unmap(mmapRoot);
        heap_caps_free(baseData);
        celer_log_printf("[Native] load: PSRAM cheia (%u KB)", (unsigned)scratchKB);
        return -1;
    }
    // Integridade ANTES de qualquer execucao: o digest do cabecalho cobre a
    // imagem + a tabela CRUA (v2, como o build_core.py computa; digest em
    // hdr+80) ou so a imagem (v1, digest no proprio cabecalho de 96 B,
    // hdr+56). Hash streaming: a tabela entra no contexto dentro do loop de
    // relocs, sobre os bytes como estao no arquivo (antes da aplicacao
    // in-place). Blob sem sha conferido nao chega a ser executado.
    const uint8_t* shaWant = hdr + (hsize == kHeaderSizeV2 ? 80 : 56);
    psa_hash_operation_t shaCtx = PSA_HASH_OPERATION_INIT;
    bool shaActive = psa_crypto_init() == PSA_SUCCESS &&
                     psa_hash_setup(&shaCtx, PSA_ALG_SHA_256) == PSA_SUCCESS;
    // Uma leitura de 12 MiB no SD pode ultrapassar o prazo do watchdog.
    // Verificar em partes, sem duplicar a imagem nem fazer uma segunda passada.
    for (size_t off = 0; off < blobSize;) {
        constexpr size_t chunk = 64 * 1024;
        const size_t n = blobSize - off < chunk ? blobSize - off : chunk;
        if (fread(baseData + off, 1, n, f) != n) {
            psa_hash_abort(&shaCtx);
            fclose(f);
            if (mapped) esp_mmu_unmap(mmapRoot);
            heap_caps_free(baseData);
            heap_caps_free(scratch);
            if (fast) heap_caps_free(fast);
            celer_log_printf("[Native] load: blob curto");
            return -1;
        }
        if (shaActive && psa_hash_update(&shaCtx, baseData + off, n) != PSA_SUCCESS)
            shaActive = false;
        off += n;
        esp_task_wdt_reset();
    }
    if (!shaActive) psa_hash_abort(&shaCtx);

    // v2/v3: zera o .bss e aplica as relocacoes absolutas. v3 (header r4=1):
    // bit31 do offset = KIND — 1 aponta para dados/rodata (alias de dados),
    // 0 para funcao (alias executavel). v2 antigo: tudo com a mesma base.
    if (bssSize) memset(baseData + bssOff, 0, bssSize - arena.bytes - extra.bytes);
    if (arena.bytes) memset(scratch + frameBytes, 0, arena.bytes);
    // Regiao fast = os ULTIMOS fastSize bytes do .bss: vai para a RAM
    // interna se sobrar folga; as relocacoes de DADOS que caem nela sao
    // redirecionadas abaixo (codigo nunca aponta para la).
    uint32_t fastOff = bssOff + bssSize - fastSize;
    if (extra.bytes) memset(fast, 0, extra.bytes);
    if (fastSize) {
        size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        size_t freeInt = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (largest >= (size_t)fastSize + kFastBlockSlack && freeInt >= (size_t)fastSize + kFastReserve) {
            fast = (uint8_t*)heap_caps_aligned_alloc(16, fastSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
            if (fast != nullptr) memset(fast, 0, fastSize);
        }
        celer_log_printf("[Native] fast %u B: %s (interna livre %u B, maior bloco %u B)\n",
                         (unsigned)fastSize, fast != nullptr ? "RAM interna" : "PSRAM",
                         (unsigned)freeInt, (unsigned)largest);
    }
    uint32_t relocKindFlag = rd32(hdr + 72);  // 1 = tabela com kind
    bool relocOk = true;
    if (relocCount) {
        if (fseek(f, (long)relocOff, SEEK_SET) != 0) relocOk = false;
        uint32_t chunk[kRelocChunk];
        uint32_t left = relocCount;
        while (relocOk && left) {
            uint32_t n = left < kRelocChunk ? left : kRelocChunk;
            if (fread(chunk, sizeof(uint32_t), n, f) != n) { relocOk = false; break; }
            // tabela CRUA entra no hash (o digest do builder cobre imagem +
            // tabela como estao no arquivo)
            if (shaActive && psa_hash_update(&shaCtx, (const uint8_t*)chunk,
                                             (size_t)n * sizeof(uint32_t)) !=
                                 PSA_SUCCESS) {
                psa_hash_abort(&shaCtx);
                shaActive = false;
            }
            for (uint32_t i = 0; i < n; i++) {
                uint32_t raw = chunk[i];
                bool isData = relocKindFlag != 0 && (raw & 0x80000000u) != 0;
                uint32_t o = relocKindFlag ? (raw & 0x7FFFFFFFu) : raw;
                if ((o & 3u) || (size_t)o + 4 > blobSize) { relocOk = false; break; }
                uint32_t v = rd32(baseData + o);
                if (extra.contains(v)) {
                    if (!extra.bind(baseData, o, isData, v)) { relocOk = false; break; }
                    v = (uint32_t)(uintptr_t)fast;
                } else if (arena.contains(v)) {
                    if (!arena.bind(baseData, o, isData, v)) { relocOk = false; break; }
                    v = (uint32_t)(uintptr_t)(scratch + frameBytes);
                } else if (fast != nullptr && isData && v >= fastOff && v - fastOff < fastSize)
                    v = (uint32_t)(uintptr_t)fast + (v - fastOff);
                else
                    v += (uint32_t)(uintptr_t)(isData ? baseData : base);
                memcpy(baseData + o, &v, 4);
            }
            left -= n;
        }
    }
    fclose(f);
    CelerKernel::noteAppYield();  // tempo NATIVO da leitura (mold js_readFile)
    // fecha o hash e compara com o digest do cabecalho (recusa ANTES de
    // registrar o modulo: nada executado, tudo devolvido)
    bool shaOk = false;
    if (shaActive) {
        uint8_t shaGot[32];
        size_t shaLen = 0;
        shaOk = psa_hash_finish(&shaCtx, shaGot, sizeof(shaGot), &shaLen) ==
                    PSA_SUCCESS &&
                shaLen == sizeof(shaGot) &&
                memcmp(shaGot, shaWant, sizeof(shaGot)) == 0;
    }
    if ((arena.bytes && !arena.bound) || (extra.bytes && !extra.bound)) relocOk = false;
    const char* failWhy = !relocOk     ? "relocacao invalida"
                          : !shaActive ? "sha256 indisponivel (psa)"
                          : !shaOk     ? "sha256 nao confere (blob corrompido ou "
                                         "adulterado)"
                                       : nullptr;
    if (failWhy != nullptr) {
        psa_hash_abort(&shaCtx);
        if (fast != nullptr) heap_caps_free(fast);
        if (mapped) esp_mmu_unmap(mmapRoot);
        heap_caps_free(baseData);
        heap_caps_free(scratch);
        celer_log_printf("[Native] load: %s", failWhy);
        return -1;
    }

#if CONFIG_IDF_TARGET_ARCH_RISCV
    // Sincroniza a janela unica de PSRAM antes do primeiro salto.
    size_t syncLen = (blobSize + 63u) & ~size_t(63u);
    if (esp_cache_msync(base, syncLen, ESP_CACHE_MSYNC_FLAG_DIR_C2M) != ESP_OK ||
        esp_cache_msync(base, syncLen, ESP_CACHE_MSYNC_FLAG_DIR_M2C |
                                      ESP_CACHE_MSYNC_FLAG_TYPE_INST) != ESP_OK) {
        heap_caps_free(baseData);
        heap_caps_free(scratch);
        if (fast != nullptr) heap_caps_free(fast);
        celer_log_printf("[Native] load: falha ao sincronizar PSRAM");
        return -1;
    }
    asm volatile("fence.i" ::: "memory");
#else
    // Xtensa: writeback pelo alias de dados, invalida pelo executavel.
    if (mapped) {
        size_t syncLen = (blobSize + 31u) & ~((size_t)31u);
        if (esp_cache_msync(baseData, syncLen,
                            ESP_CACHE_MSYNC_FLAG_DIR_C2M) != ESP_OK) {
            celer_log_printf("[Native] load: writeback da imagem falhou");
        }
        if (esp_cache_msync(base, syncLen,
                            ESP_CACHE_MSYNC_FLAG_DIR_M2C |
                            ESP_CACHE_MSYNC_FLAG_TYPE_INST) != ESP_OK) {
            celer_log_printf("[Native] load: icache invalidate no alias falhou "
                             "(primeira carga segue ok)");
        }
    }
#endif

    // Crash record: guarda a base exec do blob para o panic relatar
    // (offset = pc - base -> addr2line no ELF do blob).
    CrashRecord::setNativeExec((uint32_t)(uintptr_t)base);
    NativeModule& m = s_modules[slot];
    if (s_swapOwner == &m) s_swapOwner = nullptr;
    m.code = base;        // alias executavel (entradas e callx)
    m.data = baseData;    // alias de dados (liberar/unmap)
    m.mmap_vaddr = mmapRoot;
    m.scratch = scratch;
    m.fast = fast;
    m.blobSize = blobSize;
    m.dataSpan = arena.bytes ? arena.start : imgSpan;
    m.scratchSize = frameBytes;
    if (arena.bytes) {
        celer_log_printf("[Native] RAM%u: imagem+bss=%u B, scratch=%u B, extra=%u B\n",
                         extra.bytes ? 2u : 1u, (unsigned)arena.start, (unsigned)scratchSize,
                         (unsigned)extra.bytes);
    }
    m.entryCount = (int)entryCount;
    m.directVideo = hsize == kHeaderSizeV2 && rd32(hdr + 116) == CELER_VIDEO_V1;
    m.swapVideo = m.directVideo && rd32(hdr + 120) == CELER_SWAP_V1;
#if CONFIG_CELEROS_NATIVE_JOBS
    // JOB1 para calculo em CIO1 ou desenho na superficie privada do APP1.
    // Nenhuma tarefa recebe o painel ou sobrevive a chamada do modulo.
    m.jobs = hsize == kHeaderSizeV2 && !m.directVideo &&
             (rd32(hdr + 112) == CELER_IO_V1 || isApp) && rd32(hdr + 124) == CELER_APP_JOBS_V1;
#endif
    if (hsize == kHeaderSizeV2 && rd32(hdr + 112) == CELER_IO_V1) {
        const CelerIO io = {CELER_IO_V1, sizeof(CelerIO), &m, streamOpen, streamRead,
                            vsnprintf, streamLog, streamYield, forkFrame, joinFrame,
#if CONFIG_CELEROS_LP_GAME
                            ioSwarmSubmit, ioSwarmTake, ioSwarmStop
#else
                            nullptr, nullptr, nullptr
#endif
        };
        memcpy(scratch, &io, sizeof(io));
    }
    for (uint32_t i = 0; i < entryCount; i++) {
        m.entries[i] = rd32(hdr + 24 + 4 * i);
    }
    // Diagnostico: exec/data (pc - exec = offset para addr2line), tamanhos
    // e o scratch. mmap=1 => imagem PSRAM na janela de instrucao.
    celer_log_printf("[Native] load ok: exec=%p data=%p img=%u bss=%u "
                     "scratch=%p/%u mmap=%d\n",
                     (void*)base, (void*)baseData, (unsigned)blobSize,
                     (unsigned)bssSize, (void*)scratch, (unsigned)scratchSize,
                     (int)mapped);
    return slot + 1;
}


duk_ret_t JSBindings::js_nativeCall(duk_context* ctx) {
    NativeModule* m = moduleAt(duk_require_int(ctx, 0));
    int fnIdx = duk_require_int(ctx, 1);
    if (m == nullptr || fnIdx < 0 || fnIdx >= m->entryCount) {
        duk_push_number(ctx, (duk_double_t)(uint32_t)0xFFFFFFFFu);
        return 1;
    }
    // opcionais: lightfunc tem nargs na pilha, faltante e undefined (mold
    // numOr do JsPhysics — duk_get_number viraria NaN no int32)
    int32_t a0 = duk_is_number(ctx, 2) ? duk_get_int(ctx, 2) : 0;
    int32_t a1 = duk_is_number(ctx, 3) ? duk_get_int(ctx, 3) : 0;
    // O exec-timeout nao ve chamada nativa (hook so roda entre opcodes):
    // renova a janela ANTES de cada call. Contrato da API: tick curto —
    // nunca "Native.call(runEverything)" (TWDT reboota em ~5 s).
    CelerKernel::noteAppYield();
    // SEM o marcador |1: a bancada mostrou o salto caindo 1 byte dentro da
    // primeira instrucao (pc = entry+1 -> StoreProhibited). O callx8 que o
    // compilador emite ja define a janela; o endereco vai cru.
    NativeEntry fn = (NativeEntry)(m->code + m->entries[fnIdx]);
#if CONFIG_CELEROS_NATIVE_JOBS
    if (m->jobs) m->frameOwner = xTaskGetCurrentTaskHandle();
#endif
    uint32_t r = fn(m->scratch, a0, a1);  // scratch: bloco PSRAM separado
#if CONFIG_CELEROS_NATIVE_JOBS
    if (m->jobs) {
        joinFrame(m);
        m->frameOwner = nullptr;
    }
#endif
    duk_push_number(ctx, (duk_double_t)r);  // uint32 exato em double
    return 1;
}

duk_ret_t JSBindings::js_nativeRead(duk_context* ctx) {
    // bytes do scratch de volta ao JS: a prova de que o codigo nativo
    // escreveu memoria que o app enxerga. String JS (0..255 por char, mold
    // FS.readFile); teto 256 por chamada para nao inflar o heap Duktape.
    NativeModule* m = moduleAt(duk_require_int(ctx, 0));
    if (m == nullptr) { duk_push_null(ctx); return 1; }
    int32_t off = duk_is_number(ctx, 1) ? duk_get_int(ctx, 1) : 0;
    int32_t maxLen = duk_is_number(ctx, 2) ? duk_get_int(ctx, 2) : 64;
    if (off < 0 || maxLen <= 0 || (size_t)off >= m->scratchSize) {
        duk_push_null(ctx);
        return 1;
    }
    size_t n = (size_t)maxLen;
    if (n > 256) n = 256;
    if (n > m->scratchSize - (size_t)off) n = m->scratchSize - (size_t)off;
    char* buf = (char*)malloc(n > 0 ? n : 1);
    if (buf == nullptr) { duk_push_null(ctx); return 1; }
    memcpy(buf, m->scratch + off, n);
    CelerKernel::noteAppYield();
    return jsPushOwnedString(ctx, buf, n);
}

duk_ret_t JSBindings::js_nativeFree(duk_context* ctx) {
    NativeModule* m = moduleAt(duk_require_int(ctx, 0));
    if (m == nullptr) { duk_push_boolean(ctx, 0); return 1; }
#if CONFIG_CELEROS_AUDIO
    if (m->feed != nullptr) {
        m->feed->end();
        delete m->feed;
        m->feed = nullptr;
    }
#endif
#ifdef CELER_PANEL_PIPELINE
    if (m == s_swapOwner) CelerDisplay::finishBackFb();
#endif
    releaseWorker(m);
    releaseVideoWork(m);
    releaseLp(m);
    streamOpen(m, nullptr);
    if (m->mmap_vaddr != nullptr) esp_mmu_unmap(m->mmap_vaddr);
    heap_caps_free(m->data);
    m->code = nullptr;
    m->data = nullptr;
    m->mmap_vaddr = nullptr;
    if (m->scratch != nullptr) heap_caps_free(m->scratch);
    m->scratch = nullptr;
    if (m->fast != nullptr) heap_caps_free(m->fast);
    m->fast = nullptr;
    m->blobSize = 0;
    m->scratchSize = 0;
    m->entryCount = 0;
    // a base exec so sai do registro de crash quando NENHUM modulo segue vivo
    bool anyLeft = false;
    for (int i = 0; i < kMaxModules; i++) anyLeft = anyLeft || s_modules[i].code != nullptr;
    if (!anyLeft) CrashRecord::setNativeExec(0);
    duk_push_boolean(ctx, 1);
    return 1;
}

// ---------------------------------------------------------------------------
// Ponte de dados: JS <-> scratch (v2). O app alimenta o core (ROM, estado) e
// recupera o resultado (savestate) sem passar bytes pelo heap Duktape.
// ---------------------------------------------------------------------------

duk_ret_t JSBindings::js_nativeWrite(duk_context* ctx) {
    // bytes do JS (string binaria 0..255) para o scratch, no offset dado;
    // devolve quantos couberam (corta no fim do scratch, como o read)
    NativeModule* m = moduleAt(duk_require_int(ctx, 0));
    if (m == nullptr) { duk_push_int(ctx, -1); return 1; }
    int32_t off = duk_is_number(ctx, 1) ? duk_get_int(ctx, 1) : 0;
    size_t len = 0;
    const char* data = duk_require_lstring(ctx, 2, &len);
    if (off < 0 || (size_t)off >= m->scratchSize) { duk_push_int(ctx, -1); return 1; }
    if (len > m->scratchSize - (size_t)off) len = m->scratchSize - (size_t)off;
    memcpy(m->scratch + off, data, len);
    CelerKernel::noteAppYield();
    duk_push_int(ctx, (duk_int_t)len);
    return 1;
}

duk_ret_t JSBindings::js_nativeLoadFile(duk_context* ctx) {
    // arquivo -> scratch[off] (ROM, savestate): le no maximo o que cabe no
    // scratch a partir do offset; devolve bytes lidos ou -1
    NativeModule* m = moduleAt(duk_require_int(ctx, 0));
    const char* path = duk_require_string(ctx, 2);
    if (!fsPathAllowed(path)) {
        duk_error(ctx, DUK_ERR_RANGE_ERROR, "Native.loadFile: caminho fora da jail");
    }
    int32_t off = duk_is_number(ctx, 1) ? duk_get_int(ctx, 1) : 0;
    if (m == nullptr || off < 0 || (size_t)off >= m->scratchSize) {
        duk_push_int(ctx, -1);
        return 1;
    }
    if (!inService()) present();
    else esp_task_wdt_reset();
    FILE* f = fopen(path, "rb");
    if (f == nullptr) { duk_push_int(ctx, -1); return 1; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0) { fclose(f); duk_push_int(ctx, -1); return 1; }
    size_t cap = m->scratchSize - (size_t)off;
    size_t want = (size_t)sz > cap ? cap : (size_t)sz;
    // em blocos: uma ROM de SNES (2,5 MB) leva ~6 s no SD SPI do 4848; um
    // fread unico prendia a task sem ceder (IDLE parado, watchdog no limite)
    size_t got = 0;
    while (got < want) {
        size_t chunk = want - got > 65536 ? 65536 : want - got;
        size_t n = fread(m->scratch + off + got, 1, chunk, f);
        got += n;
        if (n < chunk) break;
        esp_task_wdt_reset();
        vTaskDelay(1);
    }
    fclose(f);
    CelerKernel::noteAppYield();
    duk_push_int(ctx, (duk_int_t)got);
    return 1;
}

duk_ret_t JSBindings::js_nativeSaveFile(duk_context* ctx) {
    // scratch[off..off+len) -> arquivo, atomico (.tmp + rename em /local;
    // no SD grava direto). Mesma jail de escrita do FS.writeFile.
    NativeModule* m = moduleAt(duk_require_int(ctx, 0));
    if (m == nullptr) { duk_push_boolean(ctx, 0); return 1; }
    int32_t off = duk_is_number(ctx, 1) ? duk_get_int(ctx, 1) : 0;
    int32_t len = duk_is_number(ctx, 2) ? duk_get_int(ctx, 2) : 0;
    const char* path = duk_require_string(ctx, 3);
    if (!fsWriteAllowed(path)) {
        duk_error(ctx, DUK_ERR_RANGE_ERROR, "Native.saveFile: caminho fora da jail");
    }
    if (off < 0 || len < 0 || (size_t)off + (size_t)len > m->scratchSize) {
        duk_push_boolean(ctx, 0);
        return 1;
    }
    if (strlen(path) > kJsPathMax) {
        duk_error(ctx, DUK_ERR_RANGE_ERROR, "Native.saveFile: caminho longo demais");
    }
    char tmp[kJsPathMax + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (!inService()) present();
    else esp_task_wdt_reset();
    FILE* f = fopen(tmp, "wb");
    if (f == nullptr) { duk_push_boolean(ctx, 0); return 1; }
    bool ok = fwrite(m->scratch + off, 1, (size_t)len, f) == (size_t)len;
    ok = fclose(f) == 0 && ok;
    if (ok) {
        remove(path);  // rename nao sobrescreve no littlefs: remove primeiro
        ok = rename(tmp, path) == 0;
    }
    if (!ok) remove(tmp);
    CelerKernel::noteAppYield();
    duk_push_boolean(ctx, ok);
    return 1;
}

duk_ret_t JSBindings::js_nativeDraw(duk_context* ctx) {
    // RGB565 do scratch -> alvo corrente (display/quadro/sprite), UM push
    // por chamada. Molde provado do NES: ponteiro tipado swap565_t (o
    // pixelcopy vira memcpy por linha; uint16_t* cru converte pixel a
    // pixel) e clearClipRect (o clip do Kui no present deixava o push
    // no-op com a tela congelada).
    NativeModule* m = moduleAt(duk_require_int(ctx, 0));
    if (m == nullptr) { duk_push_boolean(ctx, 0); return 1; }
    int32_t off = duk_is_number(ctx, 1) ? duk_get_int(ctx, 1) : 0;
    int32_t x = duk_is_number(ctx, 2) ? duk_get_int(ctx, 2) : 0;
    int32_t y = duk_is_number(ctx, 3) ? duk_get_int(ctx, 3) : 0;
    int32_t w = duk_is_number(ctx, 4) ? duk_get_int(ctx, 4) : 0;
    int32_t h = duk_is_number(ctx, 5) ? duk_get_int(ctx, 5) : 0;
    // w*h*2 em aritmetica de 64 bits: em size_t de 32 bits, w*h*2 enrola
    // (ex.: 65536x32768 -> 0) e o check passa com pushImage lendo fora do
    // scratch
    if (off < 0 || w <= 0 || h <= 0 ||
        (uint64_t)(uint32_t)off + (uint64_t)(uint32_t)w * (uint64_t)(uint32_t)h * 2u >
            (uint64_t)m->scratchSize) {
        duk_push_boolean(ctx, 0);
        return 1;
    }
#if CONFIG_CELEROS_UI
    lgfx::LGFXBase* tgt = gfx();
    if (tgt == nullptr) { duk_push_boolean(ctx, 0); return 1; }
    // Sem writeback do scratch: o pushImage le pela CPU (mesma cache que o
    // core escreveu), nao por DMA — o msync de ~430 KB por quadro era custo
    // puro.
    tgt->clearClipRect();
    tgt->pushImage(jsx(x), jsy(y), w, h,
                   reinterpret_cast<const lgfx::swap565_t*>(m->scratch + off));
    CelerKernel::noteAppYield();
    duk_push_boolean(ctx, 1);
#else
    (void)x; (void)y;
    duk_push_boolean(ctx, 0);
#endif
    return 1;
}

// API 60: o core escreve o quadro DIRETO no vidro. A entrada recebe
// fn(scratch, a0, &NativeScreen): ponteiro para o pixel (x,y) do alvo,
// stride em pixels, w/h do retangulo e o a1 do app. Alvo, nesta ordem:
//  1) framebuffer do PAINEL (placa que o expoe, vidro livre: sem faixa,
//     sem AOD) — uma passada de PSRAM e nada no present;
//  2) quadro automatico do app (FrameSprite) + caixa suja — o present leva.
// Pixels RGB565 com bytes TROCADOS nos dois (convencao do quadro). Sem
// alvo (sprite do app ativo, placa sem quadro) a entrada NAO roda e o
// retorno e 0xFFFFFFFF: o app cai no caminho nativeCall + nativeDraw.
using NativeScreen = CelerScreen;
static_assert(sizeof(NativeScreen) == 32, "ABI nativeScreen");

// ---- GDMA do nativeScreen ---------------------------------------------------
// Blocos de linhas na RAM interna (DMA): a linha entra no bloco
// corrente; bloco cheio (ou linha fora de sequencia) vai por esp_async_memcpy
// e o proximo bloco livre assume. A GDMA corre em paralelo com o core (que
// segue emulando as scanlines seguintes). Sem canal/RAM interna: CPU.
namespace {
constexpr int kDmaSlots = 3;
// Mesmo orcamento de RAM interna: 8 linhas a 480 px ou 3 a 1024 px.
constexpr size_t kDmaBlockBytes = 8 * 480 * sizeof(uint16_t);
constexpr int rowsPerBlock(size_t rowBytes) {
    return rowBytes ? int(kDmaBlockBytes / rowBytes) : 0;
}
static_assert(rowsPerBlock(960) == 8 && rowsPerBlock(2048) == 3 &&
              rowsPerBlock(kDmaBlockBytes + 1) == 0);
async_memcpy_handle_t s_mcp = nullptr;
uint8_t* s_dmaBuf[kDmaSlots];
volatile bool s_dmaBusy[kDmaSlots];
bool s_dmaTried = false;

struct DmaPut {
    uint8_t* base;      // pixel (x, 0) do retangulo no framebuffer
    size_t strideB;     // bytes por linha do framebuffer
    size_t rowB;        // bytes por linha do retangulo (== strideB: contiguo)
    int maxRows;
    int slot;           // bloco corrente (-1 = nenhum)
    int y0, rows;       // linhas acumuladas no bloco
    uint32_t cpuRows;   // linhas que cairam na CPU (diagnostico)
};

bool dmaDone(async_memcpy_handle_t, async_memcpy_event_t*, void* arg) {
    *(volatile bool*)arg = false;
    return false;
}

void freeDmaBuffers() {
    for (int i = 0; i < kDmaSlots; i++) {
        heap_caps_free(s_dmaBuf[i]);
        s_dmaBuf[i] = nullptr;
    }
}

bool dmaInit(size_t rowBytes) {
    if (s_mcp != nullptr) return true;
    if (s_dmaTried) return false;
    s_dmaTried = true;
    for (int i = 0; i < kDmaSlots; i++) {
        s_dmaBuf[i] = (uint8_t*)heap_caps_aligned_alloc(32, kDmaBlockBytes,
                                                        MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (s_dmaBuf[i] == nullptr) {
            freeDmaBuffers();
            celer_log_printf("[Native] dma: sem RAM interna para os blocos\n");
            return false;
        }
    }
    async_memcpy_config_t cfg = ASYNC_MEMCPY_DEFAULT_CONFIG();
    cfg.backlog = kDmaSlots;
    cfg.dma_burst_size = rowBytes > 960 ? 16 : 32;
    esp_err_t err = esp_async_memcpy_install_gdma_ahb(&cfg, &s_mcp);
    if (err != ESP_OK) {
        celer_log_printf("[Native] dma: canal GDMA indisponivel (%d)\n", (int)err);
        freeDmaBuffers();
        s_mcp = nullptr;
        return false;
    }
    return true;
}

void dmaFree() {
    if (s_mcp != nullptr) {
        for (int i = 0; i < kDmaSlots; i++)
            while (s_dmaBusy[i]) {}
        esp_async_memcpy_uninstall(s_mcp);
        s_mcp = nullptr;
    }
    freeDmaBuffers();
    s_dmaTried = false;
}

void dmaSubmit(DmaPut* d) {
    if (d->slot < 0 || d->rows == 0) return;
    uint8_t* dst = d->base + (size_t)d->y0 * d->strideB;
    const size_t n = (size_t)d->rows * d->rowB;
    volatile bool* busy = &s_dmaBusy[d->slot];
    *busy = true;
    if (esp_async_memcpy(s_mcp, dst, s_dmaBuf[d->slot], n, dmaDone, (void*)busy) != ESP_OK) {
        // fila cheia/alinhamento: CPU + writeback (o DMA do painel le a PSRAM)
        *busy = false;
        memcpy(dst, s_dmaBuf[d->slot], n);
        esp_cache_msync(dst, n, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
        d->cpuRows += d->rows;
    }
    d->slot = -1;
    d->rows = 0;
}

void dmaPut(void* ctx, int32_t y, const uint16_t* src) {
    DmaPut* d = (DmaPut*)ctx;
    if (d->slot >= 0 && (d->rows == d->maxRows || y != d->y0 + d->rows)) dmaSubmit(d);
    if (d->slot < 0) {
        int k = 0;
        for (;;) {  // proximo bloco livre (a GDMA de 8 linhas leva ~0,1 ms)
            if (!s_dmaBusy[k]) break;
            if (++k == kDmaSlots) k = 0;
        }
        d->slot = k;
        d->y0 = y;
        d->rows = 0;
    }
    memcpy(s_dmaBuf[d->slot] + (size_t)d->rows * d->rowB, src, d->rowB);
    d->rows++;
}

void dmaFinish(DmaPut* d) {
    dmaSubmit(d);
    for (int i = 0; i < kDmaSlots; i++)
        while (s_dmaBusy[i]) {}
}
}  // namespace
#if CONFIG_CELEROS_UI
static void* videoWork(void* ctx, uint32_t bytes) {
    auto* m = static_cast<NativeModule*>(ctx);
    if (!m || m->frameOwner != xTaskGetCurrentTaskHandle() || m->paint ||
        !bytes || bytes > kMaxFast) return nullptr;
    // Uma tentativa por modulo evita fragmentar o heap a cada quadro.
    if (!m->videoBytes) {
        m->videoBytes = bytes;
        // Preferir HP SRAM (DMA): evita LP RAM na S31 onde XespV nao acessa.
        constexpr unsigned capsList[2] = {
            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT | MALLOC_CAP_DMA,
            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT,
        };
        for (unsigned caps : capsList) {
            if (heap_caps_get_largest_free_block(caps) >= bytes + kFastBlockSlack &&
                heap_caps_get_free_size(caps) >= bytes + kFastReserve) {
                m->videoWork = heap_caps_aligned_alloc(64, bytes, caps);
                if (m->videoWork) {
                    memset(m->videoWork, 0, bytes);
                    break;
                }
            }
        }
    }
    return bytes <= m->videoBytes ? m->videoWork : nullptr;
}

static int submitVideo(void* ctx, const CelerVideoOp* request) {
    auto* m = static_cast<NativeModule*>(ctx);
    if (!request || !m || m->frameOwner != xTaskGetCurrentTaskHandle() || m->paint ||
        !m->target || !m->target->fb) return 0;
    // Usar a geometria do loader, nao os campos gravaveis expostos ao core.
    const VideoTarget& t = *m->target;
    const CelerVideoOp op = *request;
    if (!NativeVideo::valid(op, t.w, t.h, m->scratchSize)) return 0;
    const auto* src = op.op == CELER_VIDEO_FILL ? nullptr :
                      reinterpret_cast<const uint16_t*>(m->scratch + op.srcOffset);
    return CelerDisplay::videoTransfer(t.fb, t.stride, t.rows, t.x + op.x, t.y + op.y, op, src);
}
#endif

typedef uint32_t (*NativeScreenEntry)(void*, int32_t, NativeScreen*);

duk_ret_t JSBindings::js_nativeScreen(duk_context* ctx) {
    NativeModule* m = moduleAt(duk_require_int(ctx, 0));
    int fnIdx = duk_require_int(ctx, 1);
    const duk_double_t kNoTarget = (duk_double_t)(uint32_t)0xFFFFFFFFu;
    if (m == nullptr || fnIdx < 0 || fnIdx >= m->entryCount) {
        duk_push_number(ctx, kNoTarget);
        return 1;
    }
    int32_t a0 = duk_is_number(ctx, 2) ? duk_get_int(ctx, 2) : 0;
    int32_t a1 = duk_is_number(ctx, 3) ? duk_get_int(ctx, 3) : 0;
#if CONFIG_CELEROS_UI
    int32_t x = jsx(duk_is_number(ctx, 4) ? duk_get_int(ctx, 4) : 0);
    int32_t y = jsy(duk_is_number(ctx, 5) ? duk_get_int(ctx, 5) : 0);
    int32_t w = duk_is_number(ctx, 6) ? duk_get_int(ctx, 6) : 0;
    int32_t h = duk_is_number(ctx, 7) ? duk_get_int(ctx, 7) : 0;
    // soma em u32: x+w como int32 enrola (x=2^30, w=2^30 -> negativo) e o
    // check passa, gerando px fora do framebuffer que o blob escreve
    if (tftInstance == nullptr || s_frame == nullptr || gfx() != s_frame ||
        w <= 0 || h <= 0 || x < 0 || y < 0 ||
        (uint32_t)x + (uint32_t)w > (uint32_t)s_frame->width() ||
        (uint32_t)y + (uint32_t)h > (uint32_t)s_frame->height()) {
        duk_push_number(ctx, kNoTarget);
        return 1;
    }
    NativeScreen scr;
    static NativeVideo::Overlay<FrameSprite::kMaxDirty> overlay;
    const bool touched = takePanelTouched();
    bool swap = false, retained = false;
    int32_t stride = 0;
    uint16_t* fb = screenDirectOk() ? tftInstance->directFb(&stride) : nullptr;
    if (fb != nullptr && (uint32_t)x + (uint32_t)w <= (uint32_t)tftInstance->width() &&
        (uint32_t)y + (uint32_t)h <= (uint32_t)tftInstance->height()) {
        if (m->swapVideo) {
            if (auto* back = tftInstance->backFb()) {
                // O app deve desenhar o HUD antes de nativeScreen, sem
                // present entre eles. Reaplicar a mudanca no outro buffer
                // na proxima chamada evita alternar dois HUDs diferentes.
                if (s_frameDirty || touched || m != s_swapOwner) overlay.reset();
                s_swapOwner = m;
                celer::ClippedRect dirty[FrameSprite::kMaxDirty];
                int n = s_frame->takeDirty(dirty);
                retained = overlay.compose(back, stride,
                    static_cast<const uint16_t*>(s_frame->getBuffer()), s_frame->stride(),
                    s_frame->width(), s_frame->height(), {x, y, x+w-1, y+h-1}, dirty, n);
                s_frameDirty = false;
                fb = back;
                swap = true;
            }
        }
        scr.px = fb + (size_t)y * stride + x;
        scr.stride = stride;
        scr.flags = swap ? (1 | CELER_SCREEN_SWAP | (retained ? CELER_SCREEN_RETAINED : 2)) : 1;
    } else {
        fb = nullptr;
        scr.px = (uint16_t*)s_frame->getBuffer() + (size_t)y * s_frame->stride() + x;
        scr.stride = s_frame->stride();
        scr.flags = 0;
    }
    if (!swap) overlay.reset();
    if (touched) scr.flags |= 2;  // present pintou o vidro: redesenho total
    scr.w = w;
    scr.h = h;
    scr.arg = a1;
    scr.put = nullptr;
    scr.putCtx = nullptr;
    // GDMA so no painel e com linhas contiguas (retangulo da largura toda,
    // alinhado ao que a GDMA de PSRAM exige)
    DmaPut dp = {};   // sentinelas antes do if: o build do cao (-Werror) provou
    dp.slot = -1;     // caminho lendo slot/rows nao inicializados
    dp.rowB = (size_t)w * sizeof(uint16_t);
    dp.maxRows = rowsPerBlock(dp.rowB);
    VideoTarget target{fb, unsigned(stride), unsigned(tftInstance->height()),
                       unsigned(x), unsigned(y), unsigned(w), unsigned(h)};
    CelerVideoExt ext{{sizeof(CelerVideoExt), 0, m, submitVideo, 0, unsigned(h)},
                      uint32_t(m->scratchSize), videoWork};
    auto& video = ext.base;
    if (m->directVideo) {
        // Dispensa os tres blocos da GDMA. Fora do painel ainda aceita
        // a faixa suja, mas as transferencias precisam cair na CPU.
        if (fb) video.caps = CelerDisplay::videoCaps();
        scr.flags |= CELER_SCREEN_VIDEO;
        scr.putCtx = &video;
        m->target = &target;
    } else if (fb != nullptr && w == stride && ((uintptr_t)scr.px & 31u) == 0 &&
        (dp.rowB & 31u) == 0 && dp.maxRows > 0 && dmaInit(dp.rowB)) {
        dp.base = (uint8_t*)scr.px;
        dp.strideB = (size_t)stride * 2;
        scr.put = &dmaPut;
        scr.putCtx = &dp;
    }
    CelerKernel::noteAppYield();
    NativeScreenEntry fn = (NativeScreenEntry)(m->code + m->entries[fnIdx]);
    m->frameOwner = xTaskGetCurrentTaskHandle();
    uint32_t r = fn(m->scratch, a0, &scr);
    joinFrame(m);
    m->frameOwner = nullptr;
    m->target = nullptr;
    if (m->directVideo && NativeVideo::rowsValid(video.firstRow, video.rowCount, h)) {
        y += int32_t(video.firstRow);
        h = int32_t(video.rowCount);
    }
    // Mesmo com put disponivel o blob pode ter escrito em px. So ha
    // um bloco pendente se o core realmente entregou linhas a dmaPut.
    if (swap) {
        // Inclusive rowCount=0: DMA2D completou a imagem no buffer inativo.
#ifdef CELER_PANEL_PIPELINE
        if (r && (scr.flags & CELER_SCREEN_PIPELINE)) tftInstance->submitBackFb();
        else
#endif
        tftInstance->presentBackFb();
    } else if (dp.slot >= 0) {
        dmaFinish(&dp);  // espera a GDMA: o proximo quadro reusa os blocos
    } else if (h == 0) {
        // Sem escritas da CPU. O driver ja sincronizou as do acelerador.
    } else if (fb != nullptr) {
        tftInstance->directFbFlush(y, h);  // o DMA do painel le a PSRAM
    } else {
        s_frame->markDirty(x, y, x + w - 1, y + h - 1);
    }
    duk_push_number(ctx, (duk_double_t)r);
#else
    (void)m; (void)a0; (void)a1;
    duk_push_number(ctx, kNoTarget);
#endif
    return 1;
}

duk_ret_t JSBindings::js_nativeGrab(duk_context* ctx) {
    // pixels do alvo corrente (quadro/sprite/display) -> scratch[off], RGB565
    // com bytes TROCADOS (o formato que nativeDraw/nativeScreen usam). O app
    // desenha algo com a API normal e o core captura (carimbos do overlay).
    NativeModule* m = moduleAt(duk_require_int(ctx, 0));
    if (m == nullptr) { duk_push_boolean(ctx, 0); return 1; }
    int32_t off = duk_is_number(ctx, 1) ? duk_get_int(ctx, 1) : 0;
    int32_t x = duk_is_number(ctx, 2) ? duk_get_int(ctx, 2) : 0;
    int32_t y = duk_is_number(ctx, 3) ? duk_get_int(ctx, 3) : 0;
    int32_t w = duk_is_number(ctx, 4) ? duk_get_int(ctx, 4) : 0;
    int32_t h = duk_is_number(ctx, 5) ? duk_get_int(ctx, 5) : 0;
    // mesmo wrap de w*h*2 do nativeDraw (readRect escreveria fora do scratch)
    if (off < 0 || w <= 0 || h <= 0 || (off & 1) ||
        (uint64_t)(uint32_t)off + (uint64_t)(uint32_t)w * (uint64_t)(uint32_t)h * 2u >
            (uint64_t)m->scratchSize) {
        duk_push_boolean(ctx, 0);
        return 1;
    }
#if CONFIG_CELEROS_UI
    lgfx::LGFXBase* tgt = gfx();
    if (tgt == nullptr) { duk_push_boolean(ctx, 0); return 1; }
    tgt->readRect(jsx(x), jsy(y), w, h, reinterpret_cast<lgfx::swap565_t*>(m->scratch + off));
    CelerKernel::noteAppYield();
    duk_push_boolean(ctx, 1);
#else
    (void)x; (void)y;
    duk_push_boolean(ctx, 0);
#endif
    return 1;
}

duk_ret_t JSBindings::js_nativeAudio(duk_context* ctx) {
    // PCM16 mono LE do scratch -> PcmFeed (44,1 kHz, interativo). A fila
    // nasce no primeiro write (begin SEM acquireOutput: o begin ja toma a
    // guarda — o double-acquire do antigo Nes.audioStart impedia o audio).
    // O player drena em task propria; bloqueia so com a fila cheia.
    NativeModule* m = moduleAt(duk_require_int(ctx, 0));
#if CONFIG_CELEROS_AUDIO
    int32_t off = duk_is_number(ctx, 1) ? duk_get_int(ctx, 1) : 0;
    int32_t len = duk_is_number(ctx, 2) ? duk_get_int(ctx, 2) : 0;
    if (m == nullptr || off < 0 || len <= 0 ||
        (size_t)off + (size_t)len > m->scratchSize) {
        duk_push_boolean(ctx, 0);
        return 1;
    }
    if (m->feed == nullptr) {
        m->feed = new (std::nothrow) AudioPlayer::PcmFeed();
        if (m->feed == nullptr || !m->feed->begin(44100, 32 * 1024, true)) {
            delete m->feed;
            m->feed = nullptr;
            duk_push_boolean(ctx, 0);
            return 1;
        }
        m->feed->start();
    }
    CelerKernel::noteAppYield();
    bool okw = m->feed->write(m->scratch + off, (size_t)len);
    duk_push_boolean(ctx, okw);
    return 1;
#else
    (void)m;
    duk_push_boolean(ctx, 0);
    return 1;
#endif
}

duk_ret_t JSBindings::js_nativeAudioStop(duk_context* ctx) {
    NativeModule* m = moduleAt(duk_require_int(ctx, 0));
#if CONFIG_CELEROS_AUDIO
    if (m != nullptr && m->feed != nullptr) {
        m->feed->end();
        delete m->feed;
        m->feed = nullptr;
    }
#endif
    (void)m;
    return 0;
}

#if CONFIG_CELEROS_NATIVE_APPS
namespace {
#if CONFIG_CELEROS_AUDIO
struct AppSound {
    const char *path;
    TaskHandle_t owner;
    uint8_t *data = nullptr;
    uint32_t size = 0, checksum = 0, samples = 0;
    AudioPlayer::PcmFeed *feed = nullptr;

    void stop() {
        if (!feed) return;
        celer_log_printf("[APP1] PCM samples=%u starves=%u\n", unsigned(samples), unsigned(feed->starves()));
        delete feed;
        feed = nullptr;
        samples = 0;
    }
    ~AppSound() {
        stop();
        if (data) heap_caps_free(data);
    }
    static const uint8_t *bank(void *ctx, uint32_t bytes, uint32_t crc) {
        auto &a = *static_cast<AppSound *>(ctx);
        if (a.owner != xTaskGetCurrentTaskHandle() || bytes < 5 || bytes > celer_audio::limit) return nullptr;
        if (a.data) return bytes == a.size && crc == a.checksum ? a.data : nullptr;
        auto *buf = static_cast<uint8_t *>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!buf) return nullptr;
        if (!celer_audio::read(a.path, bytes, buf, fsPathAllowed) || esp_rom_crc32_le(0, buf, bytes) != crc) {
            heap_caps_free(buf);
            return nullptr;
        }
        a.size = bytes;
        a.checksum = crc;
        celer_log_printf("[APP1] AUD1 bank=%u crc=%08x\n", unsigned(bytes), unsigned(crc));
        return a.data = buf;
    }
    static int pcm(void *ctx, const int16_t *p, int count) {
        auto &a = *static_cast<AppSound *>(ctx);
        if (a.owner != xTaskGetCurrentTaskHandle()) return -1;
        if (!p && count == -1) { a.stop(); return 0; }
        if (!count) return a.feed ? int(a.feed->bufferedMs()) : 0;
        if (!p || count < 0 || count > 4096) return -1;
        if (!a.feed) {
            auto *feed = new (std::nothrow) AudioPlayer::PcmFeed;
            if (!feed || !feed->begin(11025, 22050, true)) { delete feed; return -1; }
            a.feed = feed;
        }
        if (a.feed->bufferedMs() > 500 || !a.feed->write(p, size_t(count)*2)) return -1;
        a.feed->start();
        a.samples += count;
        return int(a.feed->bufferedMs());
    }
};
#endif
struct AppAssets {
    const char *path;
    TaskHandle_t owner;
    uint8_t *block = nullptr;

    void release() {
        if (block) heap_caps_free(block);
        block = nullptr;
    }

    static const uint8_t *load(void *ctx, uint32_t offset, uint32_t length, uint32_t crc) {
        auto &a = *static_cast<AppAssets *>(ctx);
        if (a.owner != xTaskGetCurrentTaskHandle()) return nullptr;
        a.release();
        if (!celer_asset::valid(offset, length)) return nullptr;
        a.block = static_cast<uint8_t *>(heap_caps_malloc(length, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!a.block || !celer_asset::read(a.path, offset, length, a.block, fsPathAllowed) ||
            esp_rom_crc32_le(0, a.block, length) != crc) {
            celer_log_printf("[APP1] asset failed at %u (%u B)\n", unsigned(offset), unsigned(length));
            a.release();
        }
        return a.block;
    }
};
#if CONFIG_CELEROS_UI
struct AppVideo {
    NativeModule *m;
    TaskHandle_t owner;
    bool acquired = false;
    bool waited = false;
    int validCount = 0;
    VideoTarget target{};

    static int transfer(void *ctx, const CelerVideoOp *request, const void *base, uint32_t bytes) {
        auto &v = *static_cast<AppVideo *>(ctx);
        if (v.owner != xTaskGetCurrentTaskHandle() || !request || !v.acquired || v.m->paint) return 0;
        const auto op = *request;
        const auto &t = v.target;
        if (!NativeVideo::valid(op, t.w, t.h, bytes)) return 0;
        const uint16_t *src = nullptr;
        if (op.op != CELER_VIDEO_FILL) {
            const uintptr_t offset = uintptr_t(base) - uintptr_t(v.m->data);
            if (offset > v.m->dataSpan || bytes > v.m->dataSpan - offset) return 0;
            src = reinterpret_cast<const uint16_t *>(v.m->data + offset + op.srcOffset);
        }
        return CelerDisplay::videoTransfer(t.fb, t.stride, t.rows, op.x, op.y, op, src);
    }

    static uint16_t *acquire(void *ctx, int32_t *stride, uint32_t *flags) {
        auto &v = *static_cast<AppVideo *>(ctx);
        if (v.owner != xTaskGetCurrentTaskHandle() || v.m->paint) return nullptr;
        if (!s_jsTft || !s_frame || !JSBindings::screenDirectOk()) {
            v.validCount = 0;
            return nullptr;
        }
        int32_t st = 0;
        if (!s_jsTft->directFb(&st) ||
            s_jsTft->width() != s_frame->width() ||
            s_jsTft->height() != s_frame->height()) {
            v.validCount = 0;
            return nullptr;
        }
        const int64_t t0 = esp_timer_get_time();
        uint16_t *back = s_jsTft->backFb();
        const int64_t waitUs = esp_timer_get_time() - t0;
        if (!back) {
            v.validCount = 0;
            return nullptr;
        }
        if (waitUs >= 100) v.waited = true;
        const bool touched = JSBindings::takePanelTouched();
        if (s_frameDirty || touched || s_swapOwner != v.m) {
            v.validCount = 0;
        }
        s_swapOwner = v.m;
        celer::ClippedRect tmp[FrameSprite::kMaxDirty];
        s_frame->takeDirty(tmp);
        s_frameDirty = false;
        const bool retained = v.validCount >= 2;
        if (v.validCount < 2) ++v.validCount;
        v.target = {back, unsigned(st), unsigned(s_frame->height()), 0, 0,
                    unsigned(s_frame->width()), unsigned(s_frame->height())};
        v.acquired = true;
        if (stride) *stride = st;
        if (flags) *flags = CELER_APP_VIDEO_DIRECT | (retained ? CELER_APP_VIDEO_RETAINED : 0);
        return back;
    }

    static void *work(void *ctx, uint32_t bytes) {
        auto &v = *static_cast<AppVideo *>(ctx);
        if (v.owner != xTaskGetCurrentTaskHandle()) return nullptr;
        return videoWork(v.m, bytes);
    }
};
#endif
}

bool JSBindings::runNativeApp(const char* path) {
    if (!s_frame || !fsPathAllowed(path) || s_topbarFixed || s_appPkg.empty()) return false;
    auto *m = moduleAt(loadClrn(path, 4, true));
    if (!m) return false;
    auto tick = reinterpret_cast<CelerAppTick>(m->code + m->entries[0]);
    static_assert(sizeof(CelerAppFrameInput) <= 4096);
    auto *input = new (m->scratch) CelerAppFrameInput{};
    auto *transfers = &input->transfers;
    auto *swarm = &transfers->swarm;
#if CONFIG_CELEROS_LP_GAME
    LpGame session(*swarm);
#endif
    auto *video = &swarm->video;
    auto *sound = &video->audio;
    auto *contacts = &sound->touch;
#if CONFIG_CELEROS_UI
    AppVideo appVideo{m, xTaskGetCurrentTaskHandle()};
    video->videoAbi = CELER_APP_VIDEO_V1;
    video->videoCtx = &appVideo;
    video->acquireFb = AppVideo::acquire;
    video->videoWork = AppVideo::work;
    transfers->transferAbi = CELER_APP_TRANSFERS_V1;
    transfers->caps = CelerDisplay::videoCaps();
    transfers->transfer = AppVideo::transfer;
#endif
#if CONFIG_CELEROS_AUDIO
    AppSound audio{path, xTaskGetCurrentTaskHandle()};
    sound->audioAbi = CELER_APP_AUDIO_V1;
    sound->audioCtx = &audio;
    sound->soundBank = AppSound::bank;
    sound->pcm = AppSound::pcm;
#endif
    static_assert(kui::kTouchMax <= sizeof(contacts->touches) / sizeof(contacts->touches[0]));
    contacts->touchAbi = CELER_APP_TOUCH_V1;
    auto *api = &contacts->assets;
    AppAssets assets{path, xTaskGetCurrentTaskHandle()};
    api->assetAbi = CELER_APP_ASSETS_V1;
    api->assetCtx = &assets;
    api->loadAsset = AppAssets::load;
    auto *ext = &api->jobs;
    auto *f = &ext->base;
    f->abi = CELER_APP_V1;
    f->bytes = sizeof(*input);
#if CONFIG_CELEROS_NATIVE_JOBS
    if (m->jobs) {
        ext->ctx = m;
        ext->forkFrame = forkFrame;
        ext->joinFrame = joinFrame;
    }
#endif
    f->pixels = static_cast<uint16_t*>(s_frame->getBuffer());
    f->width = s_frame->width();
    f->height = s_frame->height();
    f->stride = s_frame->stride();
    f->log = streamLog;
    f->micros = esp_timer_get_time;
    auto saved = storageGetFor(s_appPkg, "app1");
    if (saved.size() < sizeof(f->storage)) memcpy(f->storage, saved.c_str(), saved.size()+1);
    ScreenPower::keepAwake(true);
    s_nativeCanvas = true;
    s_appTouchRead = true;
    celer_log_printf("[APP1] %s, app heap Duktape=0, %dx%d\n", path, int(f->width), int(f->height));
    uint32_t last = millis();
    uint32_t lastYieldMs = last;
    for (;;) {
        if (LauncherUI::consumeAppExitRequest()) break;
        kui::TouchPoint pts[kui::kTouchMax];
        auto n = kui::readTouches(pts, kui::kTouchMax);
        bool down = n != 0;
        uint16_t x = down ? pts[0].x : 0, y = down ? pts[0].y : 0;
        if (pollAppChrome(down, x, y) || nativeTouchExit(*contacts, pts, n, down)) break;
        nativeInput(*input, perm(celer::PERM_INPUT));
        f->nowMs = millis();
        f->deltaMs = f->nowMs - last;
        last = f->nowMs;
        f->left = f->top = f->right = f->bottom = 0;
        video->videoFlags = 0;
#if CONFIG_CELEROS_UI
        appVideo.acquired = false;
        appVideo.waited = false;
#endif
        m->frameOwner = xTaskGetCurrentTaskHandle();
        uint32_t rc = tick(f);
#if CONFIG_CELEROS_NATIVE_JOBS
        if (m->jobs) joinFrame(m);
#endif
        m->frameOwner = nullptr;
        assets.release();
        if (f->save) {
            f->storage[sizeof(f->storage)-1] = 0;
            if (!storageSetFor(s_appPkg, "app1", f->storage))
                celer_log_printf("[APP1] storage failed\n");
            f->save = 0;
        }
        if (rc) {
            celer_log_printf("[APP1] exit %u\n", unsigned(rc));
            return rc == 1;
        }
#if CONFIG_CELEROS_UI
        if (appVideo.acquired && (video->videoFlags & CELER_APP_VIDEO_SWAP)) {
            const int64_t presT0 = esp_timer_get_time();
#ifdef CELER_PANEL_PIPELINE
            if (video->videoFlags & CELER_APP_VIDEO_PIPELINE) s_jsTft->submitBackFb();
            else
#endif
            s_jsTft->presentBackFb();
            DeviceStats::notePresent((uint32_t)(esp_timer_get_time() - presT0), true);
            present();
            const bool yielded = appVideo.waited || !(video->videoFlags & CELER_APP_VIDEO_PIPELINE);
            if (yielded) {
                lastYieldMs = f->nowMs;
            } else if (f->nowMs - lastYieldMs >= 30) {
                vTaskDelay(1);
                lastYieldMs = f->nowMs;
            }
            continue;
        }
#endif
        if (f->right > f->left && f->bottom > f->top) {
            if (f->left < 0 || f->top < 0 || f->right > s_frame->width() ||
                f->bottom > s_frame->height()) return false;
            s_frame->markDirty(f->left, f->top, f->right-1, f->bottom-1);
        }
        present();
        vTaskDelay(1);
        lastYieldMs = f->nowMs;
    }
    return true;
}
#endif
