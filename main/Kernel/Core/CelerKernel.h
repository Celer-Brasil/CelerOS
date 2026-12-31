#ifndef CELER_KERNEL_H
#define CELER_KERNEL_H

#include <Arduino.h>
#include <string>
#include "../../Boards/Board.h"
#include <duktape.h>

class CelerKernel {
public:
    static void init(CelerDisplay *tft);
    /// Fonte enxuto para o compilador JS. O chamador libera com free().
    static char* loadSource(const char* path, size_t& len, bool& oom, size_t expected = 0);
    // appApi/appVersion vem do app.json (celer::AppManifest): o runtime
    // recusa o app ANTES de criar o heap se appApi > CELEROS_API_LEVEL e
    // expoe os dois em App.info(). Defaults mantem os chamadores legados.
    static void runFile(const char* filePath, const char* appTitle = "", bool topbarFixed = true,
                        const char* appPkg = "", uint32_t perms = 0xFFFFFFFFu,
                        int appApi = 0, const char* appVersion = "");
    // Tela de aviso do SISTEMA (nao e erro de app): usada pelo launcher para
    // recusar um app incompativel com mensagem legivel. Espera toque/botao,
    // como a tela de erro do runtime; sem vidro vai para o kern.log.
    static void showNotice(const char* title, const char* detail);
    static void loop();
    static void executeJS(const char* jsCode);
    static duk_context *ctx;
    static CelerDisplay *tftInstance;
    // Heap livre para o app corrente no inicio (DRAM + IRAM de transbordo,
    // apos liberar os caches do launcher, antes do fonte/heap JS):
    // System.getInfo().appRAM
    static size_t appLaunchFreeHeap;
    // Mensagem do fatal do Duktape que reiniciou o aparelho (uma vez; nullptr
    // se o ultimo reset nao foi um fatal JS)
    static const char* takeLastFatal();
    // App corrente (titulo/pacote) para o registro de crash do firmware
    // (CrashRecord le no momento do panic — RAM .bss, sem flash, sem malloc)
    static const char* crashTitle();
    static const char* crashPkg();
    // Persiste o ultimo erro de app em /local/lastcrash.txt (header versao/
    // data/app + detail). Best-effort SEM alocacao C++: roda tambem no caminho
    // de OOM, onde um std::string/new que nao cresce aborta o aparelho
    static void recordCrash(const char* kind, const char* detail);
    // O app cedeu (passou por JSBindings::present()): reinicia a janela de
    // cortesia do interrupt do executor (loop JS puro sem ceder -> erro em
    // vez de TWDT/reboot)
    static void noteAppYield();

    // Alocador do heap Duktape (reservas por placa: PSRAM-first / DRAM com
    // reserve 24KB + transbordo IRAM na CYD). Publicos para o svchost criar
    // o SEGUNDO heap com as mesmas regras (AppServices).
    // udata do duk_create_heap para heap de fundo (svchost): blocos na PSRAM
    static void* const kBackgroundHeap;
    static uint32_t serviceAllocFailures();  // recusas no heap de servicos desde o boot
    static void* heapAlloc(void* udata, duk_size_t size);
    static void* heapRealloc(void* udata, void* ptr, duk_size_t size);
    static void heapFree(void* udata, void* ptr);
    // Informa ao Duktape a pilha da task corrente (a que vai executar o JS):
    // recursao funda vira RangeError em vez de estouro com reinicio.
    static void guardStack();

private:
    static void finishApp(const char* appPkg, const char* appVersion, duk_int_t rc);
    static void checkJSError(duk_context *ctx, duk_int_t result);
};

#endif // CELER_KERNEL_H
