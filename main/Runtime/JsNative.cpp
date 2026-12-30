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
constexpr uint32_t kMaxImgSpan = 4 * 1024 * 1024;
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
// da PSRAM sob demanda. Preservar o limite do mapeamento Xtensa e o
// teto de 4 MiB por bloco (imagem + BSS) em todos os alvos.
constexpr uint32_t kMaxBlob = (kChip == 2 ? 1024u : 512u) * 1024u;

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
    uint8_t* fast;       // regiao fast do .bss na RAM interna (nullptr = ficou no .bss)
    void* videoWork;
    size_t videoBytes;
    size_t blobSize;
    size_t scratchSize;
    FILE* stream;
    uint32_t streamSize;
    TaskHandle_t painter;
    SemaphoreHandle_t painted;
    TaskHandle_t frameOwner;
    bool directVideo;
    bool swapVideo;
    const VideoTarget* target;
    void (*paint)(void*);
    void* paintArg;
    uint32_t entries[kMaxEntries];
    int entryCount;
#if CONFIG_CELEROS_AUDIO
    AudioPlayer::PcmFeed* feed;  // dreno de PCM do modulo (nativeAudio)
#endif
};

NativeModule* s_swapOwner = nullptr;
NativeModule s_modules[kMaxModules];  // estatico: nasce zero

NativeModule* moduleAt(int id) {
    if (id < 1 || id > kMaxModules) return nullptr;
    NativeModule* m = &s_modules[id - 1];
    return m->code != nullptr ? m : nullptr;
}

// Um trabalho por vez, limitado a duracao de nativeScreen. O semaforo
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
    vTaskDelete(nullptr);
}

int forkFrame(void* ctx, void (*fn)(void*), void* arg) {
    auto* m = static_cast<NativeModule*>(ctx);
    if (portNUM_PROCESSORS < 2 || !fn || m->paint ||
        m->frameOwner != xTaskGetCurrentTaskHandle() ||
        uintptr_t(fn) - uintptr_t(m->code) >= m->blobSize) return 0;
    if (!m->painter) {
        m->painted = xSemaphoreCreateBinary();
        if (!m->painted) return 0;
        if (xTaskCreatePinnedToCore(frameWorker, "clrn-video", 4096, m, 2,
                                    &m->painter, 1 - xPortGetCoreID()) != pdPASS) {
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
    FILE* f = fopen(path, "rb");
    if (f == nullptr) {
        celer_log_printf("[Native] load: fopen falhou (%s)", path);
        duk_push_int(ctx, -1);
        return 1;
    }
    // Cabecalho v1 (96 B) ou v2 (128 B, relocavel): le 128 e aceita os dois
    // (hsize menor = campos v2 ausentes/zero).
    uint8_t hdr[kHeaderSizeV2];
    if (fread(hdr, 1, kHeaderSize, f) != kHeaderSize) {
        fclose(f);
        celer_log_printf("[Native] load: cabecalho curto");
        duk_push_int(ctx, -1);
        return 1;
    }
    uint32_t hsize = rd32(hdr + 4);
    if (rd32(hdr) != kMagic || (hsize != kHeaderSize && hsize != kHeaderSizeV2)) {
        fclose(f);
        celer_log_printf("[Native] load: magic/versao invalidos (magic=%08x hsize=%u)",
                         (unsigned)rd32(hdr), (unsigned)hsize);
        duk_push_int(ctx, -1);
        return 1;
    }
    if (hsize == kHeaderSizeV2 && fread(hdr + kHeaderSize, 1,
                                        kHeaderSizeV2 - kHeaderSize, f) !=
                                     kHeaderSizeV2 - kHeaderSize) {
        fclose(f);
        celer_log_printf("[Native] load: cabecalho v2 curto");
        duk_push_int(ctx, -1);
        return 1;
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
    if (chip != kChip || (kChip == 2 && hsize != kHeaderSizeV2) ||
        api > (uint32_t)CELEROS_API_LEVEL ||
        entryCount < 1 || entryCount > kMaxEntries ||
        blobSize < 4 || blobSize > kMaxBlob) {
        fclose(f);
        celer_log_printf("[Native] load: cabecalho invalido (chip=%u api=%u blob=%u)",
                         (unsigned)chip, (unsigned)api, (unsigned)blobSize);
        duk_push_int(ctx, -1);
        return 1;
    }
    // No RV32 os acessos a globais sao relativos ao PC. Mover parte do
    // .bss quebraria o acesso ao mesmo objeto por ponteiro e por simbolo.
    if (fastSize > bssSize || fastSize > kMaxFast || (kChip == 2 && fastSize)) {
        fclose(f);
        celer_log_printf("[Native] load: regiao fast invalida (%u de bss %u)",
                         (unsigned)fastSize, (unsigned)bssSize);
        duk_push_int(ctx, -1);
        return 1;
    }
    if (relocCount > kMaxRelocs) {
        fclose(f);
        celer_log_printf("[Native] load: %u relocs (max %u)",
                         (unsigned)relocCount, (unsigned)kMaxRelocs);
        duk_push_int(ctx, -1);
        return 1;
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
        duk_push_int(ctx, -1);
        return 1;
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
            duk_push_int(ctx, -1);
            return 1;
        }
    }

    // slot livre
    int slot = -1;
    for (int i = 0; i < kMaxModules; i++) {
        if (s_modules[i].code == nullptr) { slot = i; break; }
    }
    if (slot < 0) { fclose(f); duk_push_int(ctx, -1); return 1; }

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
            duk_push_int(ctx, -1);
            return 1;
        }
        // wrap de u32 ou pedido absurdo (ex.: 0x80000000+0x80000000 = 0 ->
        // alocacao pequena com fread/memset de GB): teto antes da soma
        if (bssSize > kMaxImgSpan || bssOff > kMaxImgSpan - bssSize) {
            fclose(f);
            celer_log_printf("[Native] load: imagem+bss absurda (%u+%u, max %u)",
                             (unsigned)bssOff, (unsigned)bssSize,
                             (unsigned)kMaxImgSpan);
            duk_push_int(ctx, -1);
            return 1;
        }
        imgSpan = (size_t)bssOff + bssSize;
    }
    imgSpan = (imgSpan + 63u) & ~size_t(63u);
    uint8_t* baseData = (uint8_t*)heap_caps_aligned_alloc(
        64, imgSpan, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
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
        celer_log_printf("[Native] load: sem memoria para imagem+bss (%u B)", (unsigned)imgSpan);
        duk_push_int(ctx, -1);
        return 1;
    }
    uint8_t* scratch = (uint8_t*)heap_caps_aligned_alloc(
        64, scratchSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (scratch == nullptr) {
        fclose(f);
        if (mapped) esp_mmu_unmap(mmapRoot);
        heap_caps_free(baseData);
        celer_log_printf("[Native] load: PSRAM cheia (%u KB)", (unsigned)scratchKB);
        duk_push_int(ctx, -1);
        return 1;
    }
    if (fread(baseData, 1, blobSize, f) != blobSize) {
        fclose(f);
        if (mapped) esp_mmu_unmap(mmapRoot);
        heap_caps_free(baseData);
        heap_caps_free(scratch);
        celer_log_printf("[Native] load: blob curto");
        duk_push_int(ctx, -1);
        return 1;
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
                     psa_hash_setup(&shaCtx, PSA_ALG_SHA_256) == PSA_SUCCESS &&
                     psa_hash_update(&shaCtx, baseData, blobSize) == PSA_SUCCESS;
    if (!shaActive) psa_hash_abort(&shaCtx);

    // v2/v3: zera o .bss e aplica as relocacoes absolutas. v3 (header r4=1):
    // bit31 do offset = KIND — 1 aponta para dados/rodata (alias de dados),
    // 0 para funcao (alias executavel). v2 antigo: tudo com a mesma base.
    if (bssSize) memset(baseData + bssOff, 0, bssSize);
    // Regiao fast = os ULTIMOS fastSize bytes do .bss: vai para a RAM
    // interna se sobrar folga; as relocacoes de DADOS que caem nela sao
    // redirecionadas abaixo (codigo nunca aponta para la).
    uint32_t fastOff = bssOff + bssSize - fastSize;
    uint8_t* fast = nullptr;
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
                if (fast != nullptr && isData && v >= fastOff && v - fastOff < fastSize)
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
        duk_push_int(ctx, -1);
        return 1;
    }

#if CONFIG_IDF_TARGET_ARCH_RISCV
    // Sincroniza a janela unica de PSRAM antes do primeiro salto.
    size_t syncLen = (blobSize + 63u) & ~size_t(63u);
    if (esp_cache_msync(base, syncLen, ESP_CACHE_MSYNC_FLAG_DIR_C2M) != ESP_OK ||
        esp_cache_msync(base, syncLen, ESP_CACHE_MSYNC_FLAG_DIR_M2C |
                                      ESP_CACHE_MSYNC_FLAG_TYPE_INST) != ESP_OK) {
        heap_caps_free(baseData);
        heap_caps_free(scratch);
        celer_log_printf("[Native] load: falha ao sincronizar PSRAM");
        duk_push_int(ctx, -1);
        return 1;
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
    m.scratchSize = scratchSize;
    m.entryCount = (int)entryCount;
    m.directVideo = hsize == kHeaderSizeV2 && rd32(hdr + 116) == CELER_VIDEO_V1;
    m.swapVideo = m.directVideo && rd32(hdr + 120) == CELER_SWAP_V1;
    if (hsize == kHeaderSizeV2 && rd32(hdr + 112) == CELER_IO_V1) {
        const CelerIO io = {CELER_IO_V1, sizeof(CelerIO), &m, streamOpen, streamRead,
                            vsnprintf, streamLog, streamYield, forkFrame, joinFrame};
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
    duk_push_int(ctx, slot + 1);
    return 1;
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
    uint32_t r = fn(m->scratch, a0, a1);  // scratch: bloco PSRAM separado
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
    releaseWorker(m);
    releaseVideoWork(m);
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
        constexpr unsigned caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
        if (heap_caps_get_largest_free_block(caps) >= bytes + kFastBlockSlack &&
            heap_caps_get_free_size(caps) >= bytes + kFastReserve) {
            m->videoWork = heap_caps_aligned_alloc(64, bytes, caps);
            if (m->videoWork) memset(m->videoWork, 0, bytes);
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
