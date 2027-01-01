#include "AppServices.h"

#include "Services.h"
#include "MemoryManager.h"
#include "Core/CodeCache.h"
#if CONFIG_SPIRAM
#include "ServiceArena.h"
#include "../OTA/OtaGuard.h"
#include "../OTA/OtaManager.h"
#endif
#include "../FileSystem/FileSystem.h"
#include "../Launcher/LauncherUI.h"
#include "../Kernel/Notifications.h"
#include "../Kernel/Core/CelerKernel.h"
#include "../Runtime/JSBindings.h"
#include "../Utils/AppGrants.h"
#include "../Utils/AppPerms.h"
#include "../USBDevice/LogSink.h"
#include "../USBDevice/CelerShell.h"
#include "../Utils/InstallMarker.h"
#include "../Utils/CelerSettings.h"
#include "../Boards/Board.h"
#if CONFIG_CELEROS_UI
#include "../Display/Icon.h"
#endif
#include "../USBHost/UsbHost.h"
#include <stdio.h>
#include <stdlib.h>
#include "DeviceStats.h"
#include <duktape.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <vector>
#include <string.h>
#include <string>
#include <utility>

#if CONFIG_CELEROS_APP_SERVICES

// Runtime/JsModules.cpp (declarado em Runtime/JsInternal.h): deps compartil-
// hadas por ocupante. Cada servico carrega a propria tabela (deps.json) na
// carga e o dispatch troca/restaura por ponteiro — sem isso o require() de
// shared dep no servico resolvia contra a tabela do ultimo app em foreground.
extern void jsDepsLoad(const char* appDir, void** table, int* count);
extern void jsDepsFree(void** table);
extern void jsDepsSvcBegin(const void* table, int count);
extern void jsDepsSvcEnd();

// =====================================================
// svchost: um heap Duktape, uma thread por servico (API 42)
// =====================================================
//
// Ciclo: init() lista os apps com "service" no app.json (o consentimento
// herdado e o das permissoes do app — o servico so faz o que o app ja
// pode); o 1o tick cria o heap (PSRAM-first, mesmas reservas do app via
// CelerKernel::heapAlloc) e compila cada service.js como PROGRAMA na thread
// dele; cada giro drena os timers do host de servicos com orcamento de ms
// (round-robin: o que nao couber continua no proximo tick) e aplica as
// paradas pedidas (Service.stop(), shell svc stop, erro de callback).
//
// Erro em callback NAO derruba os outros servicos: o ofensor para (log +
// notificacao de sistema); app "system" ganha 1 reinicio com 60 s de
// backoff (protege as cadencias migradas do firmware — o fallback nativo
// do TimeManager e o cinto de seguranca final).

namespace {

constexpr int kMaxServices = 12;
constexpr uint32_t kTickBudgetMs = 8;    // por giro do pump (ALWAYS roda barato)
constexpr uint32_t kBackoffMs = 60u * 1000u;
// Falhas mais espacadas que isto nao somam: sem a janela, dois erros em dias
// diferentes paravam um servico de sistema ate o reboot.
constexpr uint32_t kCrashWindowMs = 60u * 60u * 1000u;
// Sem PSRAM: so cria o heap se a sobra total deixar o piso do app (kDukBase
// + folga do CelerKernel) ainda caber depois — o app em foreground manda.
constexpr size_t kNoPsramMinFree = 44 * 1024;

struct SvcApp {
    std::string dir;      // /local/apps/<Nome>
    std::string pkg;
    std::string name;     // display
    std::string file;     // service.js (campo "service" do app.json)
    uint32_t perms = 0;
    bool isSystem = false;
    bool running = false;      // thread viva no heap
    bool needsLoad = true;     // a carregar no proximo giro com orcamento
    bool stopped = false;      // shell svc stop / erro (ate start/boot)
    bool manualStop = false;   // svc stop sobrevive a um rescan
    bool clockOwner = false;
#if CONFIG_SPIRAM
    bool protectedService = true, restartable = false;
    MemoryManager::Pause pause;
    uint32_t loadedAt = 0;
    uint32_t idle(uint32_t now) const {
        return now - (activity.callbacks ? activity.lastMs : loadedAt);
    }
#endif
    AppServices::Activity activity;
    uint32_t backoffAt = 0;    // reinicio automatico adiado (system)
    char lastErr[80] = {0};    // motivo da ultima falha (svc list/info)
    uint32_t slowLogAt = 0;  // limita os avisos por servico
    int restarts = 0;
    uint8_t defers = 0;        // cargas seguidas sem RAM (espera crescente)
    uint32_t crashAt = 0;      // ms da ultima falha contada (kCrashWindowMs)
    duk_context* thr = nullptr;
    duk_size_t stashIdx = 0;   // posicao da thread no stash "svcs" (para soltar)
    void* depsTable = nullptr; // deps compartilhadas DELE (jsDepsLoad na carga)
    int depsCount = 0;         // (jsDepsFree solta no release/discover)
};

std::vector<SvcApp> s_apps;
duk_context* s_heap = nullptr;
std::atomic_bool s_suspended{false};
std::atomic<uint32_t> s_lastTickMs{0};
AppServices::ClockWatch s_clock;
AppServices::HeapRetry s_heapRetry;
SemaphoreHandle_t s_mux = nullptr;  // s_apps: pump (principal) x shell (canal)

// Um binding pode chamar present() durante a carga ou um callback. Um
// segundo pump nao pode trocar a lista, soltar a thread ou as deps ainda
// em uso. As requisicoes ficam pendentes ate o proximo giro da task.
std::atomic_flag s_inTick = ATOMIC_FLAG_INIT;
struct TickGuard {
    ~TickGuard() { s_inTick.clear(std::memory_order_release); }
};

// Guard do estado dos servicos (recursivo: o tick chama discover)
struct SvcGuard {
    SvcGuard() { xSemaphoreTakeRecursive(s_mux, portMAX_DELAY); }
    ~SvcGuard() { xSemaphoreGiveRecursive(s_mux); }
};

// install.sh pendente (UMA versao, um script por giro do pump)
struct InstallJob {
    std::string dir;
    std::string pkg;
    std::string name;
    std::string version;
};
std::vector<InstallJob> s_installs;

// chave NVS curta (teto de 15 chars do namespace): "su_" + FNV1a do pkg
std::string setupKey(const std::string& pkg) {
    uint32_t h = 2166136261u;
    for (char c : pkg) {
        h ^= (uint8_t)c;
        h *= 16777619u;
    }
    char buf[16];
    snprintf(buf, sizeof(buf), "su_%08lx", (unsigned long)h);
    return buf;
}

void logPrint(void*, const char* fmt, ...) {
    char buf[192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    celer_log_println(buf);
}

// ---------------- descoberta (boot e rescan) ----------------

void discover() {
    SvcGuard g;  // o rescan RECONSTRói s_apps: leitores (info/stop) fora
    // No rescan, o tick ja soltou as threads e as deps antes de entrar.
    std::string paused[kMaxServices];
    int pausedCount = 0;
#if CONFIG_SPIRAM
    MemoryManager::Pause automatic[kMaxServices]{};
#endif
    for (auto& a : s_apps) {
#if CONFIG_SPIRAM
        if (a.pause.active) {
            automatic[pausedCount] = a.pause;
            paused[pausedCount++].swap(a.pkg);
            continue;
        }
#endif
        if (a.manualStop) paused[pausedCount++].swap(a.pkg);
    }
    s_apps.clear();
    s_installs.clear();
    const int n = LauncherUI::appEntryCount();
    for (int i = 0; i < n; i++) {
        if (!LauncherUI::appEntryIsFolder(i)) continue;  // .js avulso nao tem servico
        const std::string& path = LauncherUI::appEntryPath(i);
        const bool setup = FileSystem::exists((path + "/install.sh").c_str());
        if (!setup && !LauncherUI::appEntryMayHaveService(i)) continue;
        std::string json = FileSystem::readManifest((path + "/app.json").c_str());
        if (json.empty()) continue;
        // install.sh (API 42): roda 1x por versao, restrito a propria pasta
        // e ao proprio /local/data/<pkg> (o shell ja tem if/while/vars,
        // redirecao ">" e comandos de arquivo — nada de JS para isto)
        if (setup && FileSystem::getFileSize((path + "/install.sh").c_str()) <= 16 * 1024) {
            std::string ver = FileSystem::parseJsonValue(json, "version");
            std::string pkg = LauncherUI::appEntryPkg(i);
            // o cd do job e textual (shell sem aspas): pasta com espaco nunca
            // roda — recusa com motivo em vez de falhar em todo boot
            if (path.find(' ') != std::string::npos) {
                celer_log_printf("[setup] %s: pasta com espaco, install.sh ignorado\n",
                                 pkg.c_str());
            } else if (celer::setup::due(ver, CelerSettings::get(setupKey(pkg).c_str(), ""))) {
                InstallJob j;
                j.dir = path;
                j.pkg = pkg;
                j.name = LauncherUI::appEntryName(i);
                j.version = ver;
                s_installs.push_back(j);
            }
        }
        if ((int)s_apps.size() >= kMaxServices) continue;
        std::string svcFile = FileSystem::parseJsonValue(json, "service");
        if (svcFile.empty() || svcFile == "true") continue;
        // nome simples e seguro (mesma regra do "main": sem barra/..)
        if (svcFile.find('/') != std::string::npos ||
            svcFile.find("..") != std::string::npos || svcFile.length() > 40) continue;
        SvcApp a;
        a.dir = path;
        a.pkg = LauncherUI::appEntryPkg(i);
        a.name = LauncherUI::appEntryName(i);
        a.file = svcFile;
        a.isSystem = LauncherUI::appEntryIsSystem(i);
        a.clockOwner = a.isSystem && a.pkg == "celeros.nucleo";
        // O servico herda o consentimento do app: DECLARADAS & CONCEDIDAS
        // (mesmo masking do launch — sem grant o servico nem comeca; o 1o
        // consentimento acontece no 1o launch do app pelo launcher).
        uint32_t granted = 0;
        if (AppGrants::lookup(a.pkg, a.dir, &granted)) {
            a.perms = LauncherUI::appEntryPerms(i) & granted;
        }
#if CONFIG_SPIRAM
        // A rodada da Loja e sincrona e ja espera o app sair. Os demais
        // servicos de sistema e donos de perifericos nao sao descartaveis.
        const bool store = a.isSystem && a.pkg == "celeros.appstore";
        const uint32_t hardware = celer::PERM_INPUT | celer::PERM_USB | celer::PERM_GPIO |
                                  celer::PERM_CAMERA | celer::PERM_MIC;
        const uint32_t declared = LauncherUI::appEntryPerms(i);
        a.protectedService = (!store && (a.isSystem || (declared & celer::PERM_SYSTEM))) ||
                             (declared & hardware) ||
                             a.pkg == "celeros.sentinela";
        size_t pos;
        bool optIn = false;
        if (celer::app_manifest_detail::keyValuePos(json, "serviceRestartable", pos))
            celer::app_manifest_detail::readBool(json, pos, optIn);
        a.restartable = !a.protectedService && (store || optIn);
#endif
        for (int j = 0; j < pausedCount; ++j) {
            if (a.pkg != paused[j]) continue;
#if CONFIG_SPIRAM
            if (automatic[j].active) {
                if (a.restartable) a.pause = automatic[j];
                continue;
            }
#endif
            a.stopped = a.manualStop = true;
        }
        // Slot estavel ate o rescan: svc start reaproveita a posicao que
        // releaseThread limpou. Acrescentar no fim crescia a cada reinicio.
        a.stashIdx = s_apps.size();
        s_apps.push_back(std::move(a));
    }
}

void noteCrash(SvcApp& a, const char* err) {
    celer_log_printf("[svc] %s: erro: %s\n", a.name.c_str(), err ? err : "?");
    snprintf(a.lastErr, sizeof(a.lastErr), "%s", err ? err : "");
    const uint32_t now = millis();
    if (a.restarts > 0 && now - a.crashAt > kCrashWindowMs) a.restarts = 0;
    a.crashAt = now;
    if (a.isSystem && a.restarts == 0) {
        // servico de app system: 1 reinicio com backoff (as cadencias
        // migradas do firmware moram aqui)
        a.restarts++;
        a.backoffAt = millis() + kBackoffMs;
        if (!a.backoffAt) a.backoffAt = 1;  // zero e a sentinela, mesmo no wrap
        a.needsLoad = true;
        a.running = false;
        celer_log_printf("[svc] %s: reinicio agendado (60 s)\n", a.name.c_str());
    } else {
        a.running = false;
        a.stopped = true;
        Notifications::push("Servico parado", (a.name + ": " + (err ? err : "erro")).c_str(), "svc");
    }
}

// Falta de RAM na carga nao e defeito do servico: tenta de novo sem contar
// reinicio nem avisar o usuario. Vale para qualquer app, nao so os de sistema.
void deferLoad(SvcApp& a) {
    celer_log_printf("[svc] %s: sem RAM, carga adiada\n", a.name.c_str());
    strcpy(a.lastErr, "sem RAM");
    a.running = false;
    a.needsLoad = true;
    a.backoffAt = millis() + (kBackoffMs << a.defers);  // 1, 2, 4, 8, 16 min
    if (!a.backoffAt) a.backoffAt = 1;
    if (a.defers < 4) a.defers++;
}

// ---------------- heap + threads ----------------

// Fatal do heap de servicos: sem recuperacao segura dentro do Duktape —
// registra, nomeia e reinicia (a mesma semantica do app; o my_fatal dele
// tem a tela propria e ja cobre o caso do app em foreground).
void svcFatal(void* udata, const char* msg) {
    (void)udata;
    celer_log_printf("[svc] fatal do heap: %s\n", msg ? msg : "sem mensagem");
    // o celer_log so vive no ring em RAM: sem a linha no LOG PERSISTIDO o
    // motivo do fatal morria no restart (bancada 2026-10-17 — o fatal do
    // svchost era invisivel no pos-mortem)
    ESP_LOGE("celer.svc", "fatal do heap do svchost: %s", msg ? msg : "sem mensagem");
    CelerKernel::recordCrash("Fatal do svchost", msg ? msg : "sem mensagem");
    delay(1500);
    ESP.restart();
}

#if CONFIG_SPIRAM
AppServices::ServiceArena s_arena;

void* serviceAlloc(void* tag, duk_size_t n) {
    if (void* p = s_arena.allocate(n)) {
        DeviceStats::noteJsAlloc();
        return p;
    }
    return CelerKernel::heapAlloc(tag, n);
}

void serviceFree(void* tag, void* p) {
    if (!p) return;
    if (s_arena.release(p)) DeviceStats::noteJsFree();
    else CelerKernel::heapFree(tag, p);
}

void* serviceResize(void* tag, void* p, duk_size_t n) {
    if (!p) return serviceAlloc(tag, n);
    if (!n) { serviceFree(tag, p); return nullptr; }
    const size_t old = s_arena.size(p);
    if (!old) return CelerKernel::heapRealloc(tag, p, n);
    if (void* resized = s_arena.resize(p, n)) return resized;
    // Nenhum ponteiro interno de arena passa pelo realloc global do IDF.
    void* next = serviceAlloc(tag, n);
    if (next) {
        memcpy(next, p, old < n ? old : n);
        serviceFree(tag, p);
    }
    return next;
}
#endif

bool ensureHeap(uint32_t now) {
    if (s_heap != nullptr) return true;
    if (!s_heapRetry.ready(now)) return false;
    if (!Board::profile().hasPsram) {
        auto available = [] {
            return heap_caps_get_free_size(MALLOC_CAP_8BIT) +
                   heap_caps_get_free_size(MALLOC_CAP_IRAM_8BIT);
        };
        size_t freeB = available();
#if CONFIG_CELEROS_UI
        // Sem PSRAM o host esta suspenso durante o app. No launcher, tente
        // recuperar os icones descartaveis uma vez antes de adiar a carga.
        if (freeB < kNoPsramMinFree && !s_heapRetry.waiting) {
            Icon::releaseAll();
            freeB = available();
        }
#endif
        if (freeB < kNoPsramMinFree) {
            s_heapRetry.defer(now);
            static uint32_t lastLog = 0;
            if (millis() - lastLog > 60000) {
                lastLog = millis();
                celer_log_printf("[svc] heap adiado (livre %u KB < %u KB)\n",
                                 (unsigned)(freeB / 1024), (unsigned)(kNoPsramMinFree / 1024));
            }
            return false;
        }
    }
    CelerKernel::guardStack();
#if CONFIG_SPIRAM
    s_heap = duk_create_heap(serviceAlloc, serviceResize, serviceFree, CelerKernel::kBackgroundHeap, svcFatal);
#else
    s_heap = duk_create_heap(CelerKernel::heapAlloc, CelerKernel::heapRealloc,
                             CelerKernel::heapFree, CelerKernel::kBackgroundHeap, svcFatal);
#endif
    if (s_heap == nullptr) {
        s_heapRetry.defer(now);
        return false;
    }
    s_heapRetry.waiting = false;
    JSBindings::timersResetSvc();
    CodeCache::beginServices();  // no-PSRAM: bytecode dos servicos na flash
    celer_log_println("[svc] heap criado");
    return true;
}

// Sob SvcGuard e fora de dispatch. Um heap ja sem threads nao precisa
// repetir o releaseOwner (o app em foreground pode ter retomado a USB).
void dropHeap() {
    if (s_heap != nullptr) {
        duk_destroy_heap(s_heap);
        s_heap = nullptr;
        JSBindings::timersResetSvc();
    }
}

void destroyHeap() {  // sob SvcGuard
    dropHeap();
    for (auto& a : s_apps) {
        UsbHost::releaseOwner(a.pkg.c_str());  // heap morre: solta USB do servico
        a.thr = nullptr;
        a.running = false;
        a.needsLoad = !a.stopped;
        jsDepsFree(&a.depsTable);
        a.depsCount = 0;
    }
}

// Solta a thread do servico: timers mortos e a referencia do stash (raiz
// forte — sem isto o rescan acumulava thread/programa e o servico
// desinstalado seguia executando como zumbi)
void releaseThread(SvcApp& a) {
    // Interfaces/listeners USB do servico (API 48): sem isto o device fica
    // preso a um heap que nao existe mais (o app HID perde o teclado para
    // sempre apos um svc stop).
    UsbHost::releaseOwner(a.pkg.c_str());
    jsDepsFree(&a.depsTable);  // fora de dispatch, depois de jsDepsSvcEnd
    a.depsCount = 0;
    if (a.thr != nullptr) {
        JSBindings::timersClearCtx(a.thr);
        duk_push_heap_stash(s_heap);                 // [stash]
        duk_get_prop_string(s_heap, -1, "svcs");     // [stash, arr?]
        if (duk_is_array(s_heap, -1)) {
            duk_push_undefined(s_heap);              // [stash, arr, und]
            duk_put_prop_index(s_heap, -2, (duk_uarridx_t)a.stashIdx);
        }
        duk_pop_2(s_heap);
        a.thr = nullptr;
    }
    a.running = false;
}

// ---- dispatch dos callbacks (hooks do host de timers, API 42) ----
// Os bindings leem pkg/perms/pasta NO MOMENTO da chamada (Storage, jail do
// FS, require): sem a troca por callback, o servico rodava com a identidade
// do ultimo app em foreground — ou PERM_ALL no boot, antes do 1o launch.
uint32_t s_slotStartMs;
SvcApp* s_slotOwner = nullptr;  // estavel ate finishSlot sob SvcGuard
void svcSlotBegin(duk_context* tctx) {
    s_slotStartMs = millis();
    s_slotOwner = nullptr;
    for (auto& a : s_apps) {
        if (a.thr != tctx || !a.running) continue;
        s_slotOwner = &a;
        JSBindings::svcIdentity(tctx, a.pkg.c_str(), a.perms, a.dir.c_str());
        // deps compartilhadas DELE (pinadas na carga): o require() do callback
        // cai na versao do servico, nao na do ultimo app em foreground. So
        // ponteiro — leitura de flash nenhuma aqui dentro.
        jsDepsSvcBegin(a.depsTable, a.depsCount);
        // janela FRESCA por callback: o setInterval de 1 s chega com o
        // inicio do giro anterior — sem isto o primeiro interrupt
        // via 1000 ms > 250 ms e o callback morria de "execution timeout"
        // (bancada 2026-10-17: Regras entrava "no ar" e caia no 1o tick)
        CelerKernel::noteAppYield();
        return;
    }
}

// O retorno ou erro ja saiu da pilha. releaseThread pode destruir tctx.
void finishSlot(duk_context* tctx, const char* err) {
    jsDepsSvcEnd();
    JSBindings::svcIdentityRestore();
    const bool stop = SvcApi::consumeStopRequest();
    const uint32_t now = millis();
    const uint32_t elapsed = now - s_slotStartMs;
    SvcApp* owner = s_slotOwner;
    s_slotOwner = nullptr;
    if (!owner || owner->thr != tctx) return;
    SvcApp& a = *owner;
    a.activity.finish(now, elapsed);
    if (elapsed >= 4 * kTickBudgetMs && (!a.slowLogAt || now - a.slowLogAt >= 30000)) {
        a.slowLogAt = now;
        celer_log_printf("[svc] %s: callback lento (%u ms)\n", a.pkg.c_str(), (unsigned)elapsed);
    }
    if (!stop && err == nullptr) {
        if (a.clockOwner) s_clock.noteSuccess((uint32_t)(esp_timer_get_time() / 1000000));
        return;
    }
    if (stop) {
        a.stopped = true;
        celer_log_printf("[svc] %s: Service.stop()\n", a.name.c_str());
    } else {
        noteCrash(a, err);
    }
    releaseThread(a);
}

void svcSlotEnd(duk_context* tctx) { finishSlot(tctx, nullptr); }

void svcSlotCrash(duk_context* tctx, const char* err) {
    // err aponta para a string do erro NO HEAP Duktape (duk_safe_to_string
    // converteu no proprio slot): o duk_pop abaixo solta a ultima referencia
    // e o Duktape libera o bloco — noteCrash lia memoria ja livre (o log/
    // notificacao saiam com lixo quando o malloc reusava o bloco). Copia
    // ANTES de soltar.
    char errCopy[96] = {0};
    if (err != nullptr) snprintf(errCopy, sizeof(errCopy), "%s", err);
    duk_pop(tctx);
    finishSlot(tctx, errCopy);
}

// Criacao da thread e da superficie alocam no heap do Duktape e lancam quando
// falta RAM. Fora de chamada protegida, o erro ia ao svcFatal (reinicio do
// aparelho). a->thr so e preenchido com a thread ja presa ao stash.
duk_ret_t createThread(duk_context* ctx, void* udata) {
    SvcApp* a = (SvcApp*)udata;
    duk_push_heap_stash(ctx);                 // [stash]
    duk_get_prop_string(ctx, -1, "svcs");     // [stash, arr?]
    if (!duk_is_array(ctx, -1)) {
        duk_pop(ctx);                         // [stash]
        duk_push_array(ctx);                  // [stash, arr]
        duk_dup(ctx, -1);                     // [stash, arr, arr]
        duk_put_prop_string(ctx, -3, "svcs"); // [stash, arr]
    }
    duk_push_thread_new_globalenv(ctx);       // [stash, arr, thr]
    duk_context* thr = duk_require_context(ctx, -1);
    duk_put_prop_index(ctx, -2, a->stashIdx); // [stash, arr] (stash e o dono)
    a->thr = thr;
    return 0;
}

struct SvcSurface { const SvcApp* app; const char* path; };
duk_ret_t installSurface(duk_context* thr, void* udata) {
    const SvcSurface* s = (const SvcSurface*)udata;
    SvcApi::install(thr, s->app->pkg.c_str(), s->app->perms, s->app->dir.c_str());
    duk_push_string(thr, s->path);  // nome para o compile: tambem aloca
    return 1;
}

// Carrega o service.js do servico como PROGRAMA na thread dele. A referencia
// da thread vive no heap stash ("svcs") — thread solta viraria GC.
[[gnu::noinline]] void loadService(SvcApp& a) {
    if (s_heap == nullptr || a.thr != nullptr) return;

    // tamanho com teto antes de ler (std::string de arquivo gigante com
    // -fno-exceptions pode abortar o aparelho)
    const std::string path = a.dir + "/" + a.file;
    size_t sz = FileSystem::getFileSize(path.c_str());
    if (sz == 0 || sz > 64 * 1024) {
        celer_log_printf("[svc] %s: service.js ausente ou acima de 64 KB\n", a.name.c_str());
        a.stopped = true;
        return;
    }

    // Deps compartilhadas do servico: deps.json DELE, lido da flash UMA vez
    // por carga (mesmo contexto dos reads acima, task do pump, fora de
    // callback). Fica pinada em a.depsTable ate a thread sair; o dispatch so
    // troca ponteiro. Sem memoria = tabela vazia (require reporta o erro).
    jsDepsLoad(a.dir.c_str(), &a.depsTable, &a.depsCount);

    const uint32_t refused = CelerKernel::serviceAllocFailures();
    const duk_int_t made = duk_safe_call(s_heap, createThread, &a, 0, 1);
    duk_pop(s_heap);
    if (made != DUK_EXEC_SUCCESS) {
        deferLoad(a);
        releaseThread(a);
        return;
    }
    // Pilha de valores PRE-CRESCIDA (512 entradas): o crescimento on-demand
    // dentro do callback roda com o aparelho ja carregado — o my_alloc recusa
    // para proteger o piso de RAM interna e o duk fatal derruba o heap
    // INTEIRO ("cannot push beyond allocated stack", bancada 2026-10-17:
    // Regras + Detona morria a ~100 s de boot). Na carga a RAM esta saudavel.
    if (!duk_check_stack(a.thr, 512)) {
        deferLoad(a);
        releaseThread(a);
        return;
    }

    // Superficie + IDENTIDADE do servico durante o compile E o top-level:
    // o setInterval do top-level tem que registrar no host DE SERVICOS (no
    // host do app ele morria no 1o init de app) e os bindings chamados aqui
    // (require, Storage, FS) tem que ver pkg/perms/pasta DO SERVICO.
    JSBindings::timersUseSvcHost(true);
    JSBindings::svcIdentity(a.thr, a.pkg.c_str(), a.perms, a.dir.c_str());
    SvcSurface surface{&a, path.c_str()};
    const duk_int_t surf = duk_safe_call(a.thr, installSurface, &surface, 0, 1);
    if (surf != DUK_EXEC_SUCCESS) {
        deferLoad(a);
        JSBindings::svcIdentityRestore();
        JSBindings::timersUseSvcHost(false);
        releaseThread(a);
        return;
    }

    size_t len;
    bool oom;
    char* src = CelerKernel::loadSource(path.c_str(), len, oom, sz);
    if (!src) {
        if (oom) deferLoad(a);
        else noteCrash(a, "service.js vazio ou leitura incompleta");
        JSBindings::svcIdentityRestore();
        JSBindings::timersUseSvcHost(false);
        JSBindings::timersClearCtx(a.thr);
        releaseThread(a);
        return;
    }
    if (len < sz && Board::profile().hasPsram) {
        char* shrunk = (char*)realloc(src, len + 1);
        if (shrunk) src = shrunk;
    }
    // require() do top-level consulta as deps DO SERVICO (antes: as do
    // ultimo app, ou nenhuma no boot). Sem caminho de saida entre begin e
    // end: pcompile/pcall devolvem codigo, nao lancam.
    jsDepsSvcBegin(a.depsTable, a.depsCount);
    // o nome do arquivo ja esta no topo (installSurface)
    duk_int_t rc = duk_pcompile_lstring_filename(a.thr, 0, src, (duk_size_t)len);
    free(src);
    if (rc == DUK_EXEC_SUCCESS) {
        CelerKernel::noteAppYield();  // janela fresca para o top-level
        rc = duk_pcall(a.thr, 0);
    }
    jsDepsSvcEnd();
    JSBindings::svcIdentityRestore();
    JSBindings::timersUseSvcHost(false);
    const bool stop = SvcApi::consumeStopRequest();
    if (rc != DUK_EXEC_SUCCESS && !stop) {
        const char* err = duk_safe_to_string(a.thr, -1);
        // Sem RAM ate para montar o erro, a mensagem chega so como "Error":
        // vale a contagem de recusas, nao o texto.
        if (CelerKernel::serviceAllocFailures() != refused) deferLoad(a);
        else noteCrash(a, err);
        JSBindings::timersClearCtx(a.thr);  // timers do morto nao refirem
        duk_pop(a.thr);                     // o erro
        releaseThread(a);
        return;
    }
    duk_pop(a.thr);  // resultado do top-level
    if (stop) {  // Service.stop() no top-level
        releaseThread(a);
        a.stopped = true;
        celer_log_printf("[svc] %s: Service.stop() no top-level\n", a.name.c_str());
        return;
    }
#if CONFIG_SPIRAM
    a.loadedAt = millis();
    a.activity = {};
#endif
    a.running = true;
    a.needsLoad = false;
    a.defers = 0;
    celer_log_printf("[svc] %s: no ar (%s)\n", a.name.c_str(), a.file.c_str());
}

// Instalacao e carga podem criar strings e chamar o shell ou o Duktape.
// Nao manter esses temporarios na pilha durante os callbacks de todo giro.
[[gnu::noinline, gnu::cold]] void runNextInstall() {
    InstallJob j = std::move(s_installs.front());
    s_installs.erase(s_installs.begin());
    celer_log_printf("[setup] %s: install.sh v%s\n", j.name.c_str(), j.version.c_str());
    const std::string dataDir = "/local/data/" + j.pkg;
    FileSystem::mkdir("/local/data");  // recem-flashado: o pai pode nao existir
    FileSystem::mkdir(dataDir.c_str());
    CelerShell::setRestrictedRoots(j.dir.c_str(), dataDir.c_str());
    CelerShell::execute(("cd " + j.dir).c_str(), logPrint, nullptr);
    int rc = CelerShell::execute("sh -e install.sh", logPrint, nullptr);
    CelerShell::execute("cd /", logPrint, nullptr);
    CelerShell::setRestrictedRoots(nullptr, nullptr);
    if (rc == 0) {
        CelerSettings::set(setupKey(j.pkg).c_str(), j.version.c_str());
        celer_log_printf("[setup] %s: ok\n", j.name.c_str());
    } else {
        celer_log_printf("[setup] %s: FALHOU (rc=%d); tenta no proximo boot\n",
                         j.name.c_str(), rc);
        char suffix[24];
        snprintf(suffix, sizeof(suffix), " (rc=%d)", rc);
        j.name += suffix;
        Notifications::push("install.sh falhou", j.name, "setup");
    }
}

// Drena os timers do host de servicos (JsTimers: slots com ctx por servico)
bool drainTimers(uint32_t startMs) {
    // o timersTick dispara no ctx de CADA slot; o ctx passado so cobre slots
    // antigos sem ctx (nunca ocorre: timerStart sempre grava)
    duk_context* any = nullptr;
    for (auto& a : s_apps) {
        if (a.running && a.thr != nullptr) { any = a.thr; break; }
    }
    if (any == nullptr) return false;
    JSBindings::timersUseSvcHost(true);
    JSBindings::timersTick(any, startMs, kTickBudgetMs);
    JSBindings::timersUseSvcHost(false);
    return true;
}

}  // namespace

namespace AppServices {

void init() {
    // info()/stop/start vem da task do canal (shell); o pump roda na
    // principal — o estado dos servicos (s_apps) e seccao critica dos dois
    // lados (o fatal do svchost de 2026-10-17 veio do stop duk-andando fora
    // da task do pump)
    s_mux = xSemaphoreCreateRecursiveMutex();
    JSBindings::timersSvcHooks(svcSlotBegin, svcSlotEnd, svcSlotCrash);
    SvcGuard g;
    // Consome o scan do boot aqui. Um novo pedido DURANTE a descoberta
    // continua pendente para o tick seguinte.
    LauncherUI::svcDirty = false;
    discover();
    // o heap nasce LAZY no primeiro tick — o boot critico nao paga por ele
    celer_log_printf("[svc] %u servico(s) declarado(s)\n", (unsigned)s_apps.size());
}

void tick(bool inApp) {
    (void)inApp;
    if (s_suspended) return;  // caminho quente do present sem PSRAM
    // O outro pump nao espera um callback potencialmente bloqueante.
    if (s_inTick.test_and_set(std::memory_order_acquire)) return;
    TickGuard tickGuard;
    SvcGuard g;
    if (s_suspended) return;
    if (LauncherUI::svcDirty) {
        LauncherUI::svcDirty = false;  // apps mudaram: redescobre (install/remocao)
        for (auto& a : s_apps) releaseThread(a);  // nada de zumbi do rescan
        discover();
    }

    // install.sh pendente: UM por giro (script roda restrito, fora do heap
    // Duktape — o shell de arquivo basta). Falha nao grava o marcador: o
    // proximo boot tenta de novo.
    if (!s_installs.empty()) {
        runNextInstall();
        return;  // um por giro: script pode ser pesado (rm/arquivo)
    }

    if (s_apps.empty() && s_heap == nullptr) return;
    uint32_t t0 = millis();
    for (auto& a : s_apps) {
        if (a.stopped) {
            if (a.thr != nullptr) releaseThread(a);
            continue;
        }
#if CONFIG_SPIRAM
        if (a.pause.active) {
            if (!a.pause.due(t0, inApp || LauncherUI::appRunning()) ||
                !a.pause.resume(t0, MemoryManager::psram())) continue;
            a.needsLoad = true;
        }
#endif
        if (a.backoffAt != 0) {
            if ((int32_t)(t0 - a.backoffAt) < 0) continue;
            a.backoffAt = 0;
        }
        if (a.needsLoad) {
            if (!ensureHeap(t0)) return;  // so aloca quando ha uma carga pronta
            // startService marcou needsLoad num servico VIVO: (re)carga agora
            // (contrato do header) — solta a thread velha antes de carregar;
            // sem isto o svc start em servico no ar era no-op silencioso
            if (a.thr != nullptr) releaseThread(a);
            loadService(a);
            const uint32_t elapsed = millis() - t0;
            if (elapsed >= kTickBudgetMs) {
                DeviceStats::noteSvcTick(elapsed, kTickBudgetMs);
                return;
            }
            continue;
        }
    }
    if (s_heap == nullptr) return;
    if (!drainTimers(t0)) {
        // Ultimo servico parou, foi removido ou aguarda o reinicio.
        dropHeap();
        return;  // deixa o watchdog do TimeManager assumir
    }
    const uint32_t endMs = millis();
    s_lastTickMs.store(endMs, std::memory_order_relaxed);
    // telemetria do pump (top/svc): media e overrun do orcamento por giro
    DeviceStats::noteSvcTick(endMs - t0, kTickBudgetMs);
}

void suspendForApp() {
    if (Board::profile().hasPsram) return;  // PSRAM: servico segue com app aberto
    SvcGuard g;
    if (s_suspended) return;
    destroyHeap();
    s_suspended = true;
    celer_log_println("[svc] suspenso (app em foreground, sem PSRAM)");
}

void resumeAfterApp() {
    if (!s_suspended) return;
    SvcGuard g;
    s_heapRetry.waiting = false;  // o app devolveu o heap
    s_suspended = false;
    celer_log_println("[svc] volta do suspension");
}

// svc stop do shell: o duk work (releaseThread toca o heap do svchost) NAO
// pode rodar na task do canal — o tick consome no giro seguinte (task do
// pump, a unica que toca o heap fora dos hooks).
bool stopService(const std::string& pkg) {
    SvcGuard g;
    for (auto& a : s_apps) {
        if (a.pkg != pkg) continue;
#if CONFIG_SPIRAM
        a.pause = {};
#endif
        a.manualStop = a.stopped = true;
        a.backoffAt = 0;
        return true;
    }
    return false;
}

// svc setup <pkg>: esquece o marcador e roda o install.sh de novo no
// proximo giro (bench: mudou o script, testa sem reinstalar)
bool rerunSetup(const std::string& pkg) {
    CelerSettings::set(setupKey(pkg).c_str(), "");
    LauncherUI::svcDirty = true;
    return true;
}

bool startService(const std::string& pkg) {
    SvcGuard g;
    for (auto& a : s_apps) {
        if (a.pkg != pkg) continue;
#if CONFIG_SPIRAM
        a.pause = {};
#endif
        a.stopped = false;
        a.manualStop = false;
        a.needsLoad = true;
        a.backoffAt = 0;
        a.restarts = 0;
        return true;
    }
    return false;
}

#if CONFIG_SPIRAM
size_t arenaBytes() {
    SvcGuard g;
    return s_arena.reserved();
}

bool readRow(unsigned index, ServiceRow& out) {
    SvcGuard g;
    if (index >= s_apps.size()) return false;
    const auto& a = s_apps[index];
    snprintf(out.pkg, sizeof(out.pkg), "%s", a.pkg.c_str());
    snprintf(out.name, sizeof(out.name), "%s", a.name.c_str());
    out.running = a.running && !a.stopped;
    out.paused = a.pause.active;
    out.protectedService = a.protectedService || a.pkg.size() >= sizeof(out.pkg);
    out.restartable = a.restartable;
    out.idleMs = out.running ? a.idle(millis()) : 0;
    return true;
}

bool setRunning(const char* pkg, bool enable) {
    SvcGuard g;
    if (OtaGuard::held() || OtaManager::checkBusy()) return false;
    for (auto& a : s_apps) {
        if (a.pkg != pkg) continue;
        if (a.protectedService || (a.running && !a.stopped) == enable) return false;
        return enable ? startService(a.pkg) : stopService(a.pkg);
    }
    return false;
}

bool reclaim(size_t request) {
    if (!s_mux || s_inTick.test_and_set(std::memory_order_acquire)) return false;
    TickGuard tickGuard;
    SvcGuard g;
    if (!s_heap || s_suspended || LauncherUI::svcDirty || !s_installs.empty() ||
        OtaGuard::held() || OtaManager::checkBusy()) return false;
    CelerKernel::guardStack();
    duk_gc(s_heap, 0);
    if (MemoryManager::psram().largest >= request) return false;
    const uint32_t now = millis();
    SvcApp* victim = nullptr;
    for (auto& a : s_apps) {
        if (!MemoryManager::eligible(a.restartable, a.running && a.thr,
                a.stopped || a.needsLoad || a.backoffAt || a.pause.active, a.idle(now))) continue;
        if (!victim || a.idle(now) > victim->idle(now)) victim = &a;
    }
    if (!victim) return false;
    // Exclusao com o pump: nenhum timer/callback nem trabalho de rede em curso.
    releaseThread(*victim);
    victim->pause = {now, true};
    bool live = false;
    for (const auto& a : s_apps) if (a.thr) live = true;
    if (live) duk_gc(s_heap, 0);
    else dropHeap();
    celer_log_printf("[mem] servico em pausa: %s\n", victim->pkg.c_str());
    return true;
}
#endif

Info info(bool detail) {
    SvcGuard g;  // copia o estado sob o lock (o pump reconstrói a lista)
    Info in;
    in.found = (int)s_apps.size();
    if (detail) in.apps.reserve(s_apps.size());
    for (auto& a : s_apps) {
        if (a.running && !a.stopped) in.running++;
        if (!detail) continue;
        SvcState st;
        st.pkg = a.pkg;
        st.name = a.name;
        st.running = a.running && !a.stopped;
        st.activity = a.activity;
        st.stopped = a.stopped;
        st.suspended = s_suspended && !a.stopped;
#if CONFIG_SPIRAM
        st.suspended |= a.pause.active;
#endif
        st.restarts = a.restarts;
        st.backingOff = a.backoffAt != 0;
        const int32_t left = (int32_t)(a.backoffAt - millis());
        st.backoffRemainMs = st.backingOff && left > 0 ? (uint32_t)left : 0;
        snprintf(st.lastErr, sizeof(st.lastErr), "%s", a.lastErr);
        in.apps.push_back(std::move(st));
    }
    in.heapAlive = s_heap != nullptr;
    in.suspended = s_suspended;
    return in;
}

uint32_t lastTickAgoMs() {
    const uint32_t last = s_lastTickMs.load(std::memory_order_relaxed);
    return millis() - last;
}
bool clockServiceStale() {
    return s_clock.stale((uint32_t)(esp_timer_get_time() / 1000000));
}

}  // namespace AppServices

#endif  // CONFIG_CELEROS_APP_SERVICES
