#include "CelerKernel.h"
#include "CodeCache.h"
#include "TlsReserve.h"
#include "JsHealth.h"
#include "../../Boards/Board.h"  // perfil (buttonPin dispensa erro de runtime no headless)
#include "../../USBDevice/JsDebugger.h"
#include "../../USBDevice/LogSink.h"
#include "../../USBDevice/LogPersist.h"
#include "../../Display/Layout.h"
#include "../../Runtime/JSBindings.h"
#include "../../FileSystem/FileSystem.h"
#include "../../Utils/StrUtils.h"
#include "../../Utils/AppPackage.h"
#include "../../Utils/AppManifest.h"
#include "../../Display/Theme.h"
#include "../../UI/Kui.h"
#include "../../Display/Icon.h"
#include "../../Display/Backlight.h"
#include "../../Hardware/BoardIO.h"
#include "../../Compat/Arduino.h"  // celerAnalogWriteReset (fim de app)
#include "../../Utils/JsSource.h"
#include "../../Utils/I18n.h"
#include "../../Utils/Mem.h"
#include "../DeviceStats.h"
#include "../MemoryManager.h"
#include <vector>
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include <cstring>
#include <ctime>
#include <cstdio>
#include "esp_task_wdt.h"
#include "esp_debug_helpers.h"

#if !defined(CELEROS_VERSION)
#define CELEROS_VERSION "?"
#endif

duk_context *CelerKernel::ctx = nullptr;
CelerDisplay *CelerKernel::tftInstance = nullptr;
size_t CelerKernel::appLaunchFreeHeap = 0;

// ---------------------------------------------------------------------------
// Timeout de execucao do Duktape (DUK_USE_EXEC_TIMEOUT_CHECK, disparado pelo
// interrupt counter a cada ~256K instrucoes): trecho de JS puro sem NENHUMA
// chamada a bindings nunca passa por present(), e ate 2026-10 o TWDT derrubava
// o aparelho inteiro. Aqui o WDT e alimentado durante uma janela de cortesia
// (1s); um trecho que nao cede faz o executor levantar RangeError ("execution
// timeout") — erro legivel do app em vez de reboot. "Ceder" = qualquer
// chamada que passe por JSBindings::present() (delay, getTouch, net, fs...):
// ela reinicia a janela via noteAppYield(). O timeout e travado (retorna 1
// ate sair do duk_pcall) para o app nao engolir o erro num catch e continuar.
// Chamado do duktape.c (C): extern "C". Tudo na task do app: sem lock.
// ---------------------------------------------------------------------------
static celer::ExecWindow s_appWindow, s_svcWindow;
static celer::AppMemory s_appMemory;

// Telemetria da sessao corrente do app (uma linha no apps.log no fim do
// runFile): motivo de saida preenchido pelo checkJSError e pelos
// retornos antecipados de carga. O fatal do Duktape reinicia
// o aparelho e NUNCA passa aqui — esse caminho fica no RTC s_fatalMsg.
static const char* s_exitReason = "ok";
static uint32_t s_sessionStart = 0;

// Alocador do Duktape (definicao junto das reservas, abaixo)
static void* my_alloc(void* udata, duk_size_t size);
static void* my_realloc(void* udata, void* ptr, duk_size_t size);
static void my_free(void* udata, void* ptr);

void CelerKernel::noteAppYield() {
    (JSBindings::inService() ? s_svcWindow : s_appWindow).renew(millis());
}

// Wrappers publicos do alocador (o svchost cria o segundo heap com as
// mesmas reservas por placa — ver AppServices)
static char s_backgroundHeap;
void* const CelerKernel::kBackgroundHeap = &s_backgroundHeap;
void* CelerKernel::heapAlloc(void* udata, duk_size_t size) { return my_alloc(udata, size); }
void* CelerKernel::heapRealloc(void* udata, void* ptr, duk_size_t size) {
    return my_realloc(udata, ptr, size);
}
void CelerKernel::heapFree(void* udata, void* ptr) { my_free(udata, ptr); }

extern "C" uintptr_t celer_stack_base;  // duktape.c (celeros_patch.py)
void CelerKernel::guardStack() { celer_stack_base = (uintptr_t)pxTaskGetStackStart(nullptr); }

extern "C" duk_bool_t celer_exec_timeout_check(void* udata) {
    esp_task_wdt_reset();
    const uint32_t now = millis();
    // O debugger do app nao desliga o limite dos servicos. A falha de
    // um callback tambem nao arma o erro de timeout no heap do app.
    if (udata == CelerKernel::kBackgroundHeap) return s_svcWindow.timeout(now, 250);
    if (JsDebugger::attached(CelerKernel::ctx)) {
        s_appWindow.renew(now);
        return 0;
    }
    return s_appWindow.timeout(now, 1000);  // checkJSError registra a saida
}

// ---------------------------------------------------------------------------
// Tela de erro do runtime (tema do OS): titulo, texto quebrado em linhas e
// "toque para voltar" — qualquer toque (fisico ou injetado) fecha. Antes era
// um fundo vermelho cru com um "X" que so respondia no canto superior.
// ---------------------------------------------------------------------------
#if CONFIG_CELEROS_UI
static void wrapInto(CelerDisplay* tft, const std::string& text, const lgfx::IFont* f, int maxW,
                     std::vector<std::string>& out, size_t maxLines) {
    size_t start = 0;
    while (start <= text.size() && out.size() < maxLines) {
        size_t nl = text.find('\n', start);
        std::string para = text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        // quebra por largura (palavra a palavra; palavra gigante e cortada)
        std::string line;
        size_t i = 0;
        while (i <= para.size() && out.size() < maxLines) {
            size_t sp = para.find(' ', i);
            std::string word = para.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
            std::string cand = line.empty() ? word : line + " " + word;
            if (!line.empty() && tft->textWidth(cand.c_str(), f) > maxW) {
                out.push_back(line);
                line = word;
            } else {
                line = cand;
            }
            while (tft->textWidth(line.c_str(), f) > maxW && line.size() > 1 && out.size() < maxLines) {
                size_t cut = line.size();
                while (cut > 1 && tft->textWidth(line.substr(0, cut).c_str(), f) > maxW) cut--;
                out.push_back(line.substr(0, cut));
                line = line.substr(cut);
            }
            if (sp == std::string::npos) break;
            i = sp + 1;
        }
        if (!line.empty() && out.size() < maxLines) out.push_back(line);
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
}

static void showRuntimeError(const char* title, const std::string& detail) {
    CelerDisplay* tft = CelerKernel::tftInstance;
    if (!tft) return;
    tft->clearClipRect();  // recorte do app (faixa/System.setClip) nao vale aqui
    const lgfx::IFont* body = kui::type::body();
    const lgfx::IFont* cap = kui::type::caption();

    tft->startWrite();
    tft->fillScreen(THEME_BG);
    int hdr = UI::sy(52);
    tft->fillRect(0, 0, UI::W, hdr, THEME_CARD);
    tft->fillRect(0, hdr - UI::sy(3), UI::W, UI::sy(3), THEME_ERR);
    tft->setTextDatum(ML_DATUM);
    tft->setTextColor(THEME_TEXT);
    tft->drawString(title, UI::sx(14), hdr / 2, kui::type::title());

    std::vector<std::string> lines;
    int lineH = tft->fontHeight(cap) + UI::sy(3);
    size_t maxLines = (size_t)((UI::H - hdr - UI::sy(70)) / lineH);
    wrapInto(tft, detail, cap, UI::W - UI::sx(28), lines, maxLines);
    tft->setTextDatum(TL_DATUM);
    tft->setTextColor(THEME_TEXT_DIM);
    int y = hdr + UI::sy(12);
    for (const auto& l : lines) {
        tft->drawString(l.c_str(), UI::sx(14), y, cap);
        y += lineH;
    }

    int bh = UI::sy(34);
    int by = UI::H - bh - UI::sy(12);
    tft->fillRoundRect(UI::sx(40), by, UI::W - UI::sx(80), bh, UI::sx(8), THEME_RAISED);
    tft->setTextDatum(MC_DATUM);
    tft->setTextColor(THEME_TEXT);
    tft->drawString(i18n::TR("Toque para voltar", "Touch to go back"), UI::cx(), by + bh / 2, body);
    tft->endWrite();

    // espera soltar (o toque que causou o erro), depois um tap completo —
    // usuario pode demorar: alimenta o watchdog da main task enquanto espera.
    // Placas headless (devkit) nao tem touch: o botao fisico (buttonPin)
    // tambem dispensa — sem isso o erro ficava preso para sempre no devkit.
    auto dismissHeld = []() {
        uint16_t tx, ty;
        if (kui::readTouch(&tx, &ty)) return true;
        const int pin = Board::profile().buttonPin;
        return pin >= 0 && digitalRead(pin) == LOW;  // ativo-baixo (pull-up do Buttons::init)
    };
    while (dismissHeld()) { esp_task_wdt_reset(); delay(20); }
    // Prazo de leitura: o erro ja esta no log e em lastcrash.txt. Sem toque,
    // volta ao launcher em 12 s — antes esperava para sempre e um app que
    // quebrava no boot (casa/watchface) prendia o aparelho nessa tela.
    // O primeiro laco (soltar o dedo) fica sem prazo: ali ha um toque ativo.
    const uint32_t deadline = millis() + 12000;
    bool tapped = false;
    while (!tapped && (int32_t)(millis() - deadline) < 0) {
        esp_task_wdt_reset();
        delay(20);
        tapped = dismissHeld();
    }
    // Toque de verdade: espera soltar, senao o release cairia na tela que
    // volta (o launcher tem quarentena de 300 ms, mas o contrato e este).
    if (tapped) {
        while (dismissHeld()) {
            esp_task_wdt_reset();
            delay(20);
        }
    }
}
#else
// Sem vidro (CELEROS_UI=n): o erro do runtime vai para o logcat (kern.log)
// com uma pausa curta para o log ir a agua abaixo antes do fluxo seguir.
static void showRuntimeError(const char* title, const std::string& detail) {
    celer_log_printf("[kernel] %s: %s\n", title, detail.c_str());
    delay(1200);
}
#endif

// Aviso do sistema (API 56): o launcher recusa um app incompativel antes de
// criar o heap e mostra o motivo. Reusa a tela de erro (mesma espera por
// toque/botao), mas nao grava lastcrash: nao e falha do app.
void CelerKernel::showNotice(const char* title, const char* detail) {
    showRuntimeError(title ? title : "", std::string(detail ? detail : ""));
}

// dica de OOM no idioma configurado (primeiro uso trava o idioma)
static const char* oomHint() {
    return i18n::TR("O app precisa de mais memória do que esta placa tem livre. "
                    "Em placas sem PSRAM, prefira apps menores.",
                    "The app needs more memory than this board has free. "
                    "On boards without PSRAM, prefer smaller apps.");
}
#define kOomHint oomHint()

// ---------------------------------------------------------------------------
// Alocador do Duktape.
//
// O malloc do IDF manda todo bloco < 4 KB (SPIRAM_MALLOC_ALWAYSINTERNAL) para
// a RAM interna — e um script grande (o Settings compila ~1000 linhas) e
// quase so blocos pequenos: esgotava a interna e o WiFi abortava ao acordar
// do power-save (esp_timer_create -> ESP_ERR_NO_MEM em phy_track_pll_init).
// Com PSRAM: interna so enquanto sobrar folga para o sistema (WiFi/lwIP/
// timers); passou disso, PSRAM. Sem PSRAM (CYD): malloc padrao.
// ---------------------------------------------------------------------------
#if CONFIG_CELEROS_A2DP
// O host dual-mode pode subir depois do svchost e do Settings. O pico de
// partida na Guition e de 62 KiB alem da reserva de Wi-Fi e timers.
static constexpr size_t kInternalReserve = (72 + 64) * 1024;
#else
static constexpr size_t kInternalReserve = 72 * 1024;
#endif
// Sem PSRAM (CYD): o heap Duktape compete com WiFi/lwIP pela RAM interna
// (~70KB livres no boot). Sem piso, ele comia o heap ate o ultimo byte
// (heap_min de 48 BYTES medido no device) e o sistema abortava — agora
// nega alocacao abaixo do piso e o Duktape ve OOM (soft-error "Sem
// memoria"), nao um abort no meio da tela de erro.
static constexpr size_t kNoPsramFloor = 20 * 1024;

// Sem PSRAM (CYD): a DRAM 8-bit e do Duktape so enquanto sobrarem ~24KB
// para o sistema — o handshake TLS de um app com rede (verificacao do
// certificado, ~20KB de blocos pequenos) e o WiFi precisam dela. Passou
// disso, o Duktape TRANSBORDA para a IRAM acessivel a byte (unicore +
// CONFIG_ESP32_IRAM_AS_8BIT_ACCESSIBLE_MEMORY): mais lenta (acesso de 8/16
// bits vira excecao), mas o app segue em vez de OOM ou de sufocar o TLS.
static constexpr size_t kDramReserve = 24 * 1024;

// Folga da regiao preferida acima da reserva, descontada a cada bloco: o
// heap_caps_get_free_size por alocacao (o compile do Settings faz ~5800)
// varre todos os heaps registrados. A folga e reconsultada mais cedo no
// transbordo ou a cada kCapsRefresh alocacoes — o que absorve os free()
// do proprio Duktape e o consumo das outras tasks (WiFi/lwIP) entre elas.
static constexpr int kCapsRefresh = 64;
// Sem folga, medir a cada 8 blocos pequenos. Blocos a partir de 512 B
// reconsultam de imediato para nao ocupar a IRAM com um buffer grande
// se a DRAM ja voltou a ter espaco.
static constexpr int kSpillRefresh = 8;
static size_t s_capsHeadroom = 0;
static int s_capsCalls = kCapsRefresh;

static void duk_caps_refresh(bool psram) {
    const size_t freeB = heap_caps_get_free_size(psram ? MALLOC_CAP_INTERNAL : MALLOC_CAP_8BIT);
    const size_t reserve = psram ? kInternalReserve : kDramReserve;
    s_capsHeadroom = freeB > reserve ? freeB - reserve : 0;
    s_capsCalls = 0;
}

#if CONFIG_CELEROS_JS_HEAP_PSRAM
static constexpr bool kJsHeapPsram = true;
#else
static constexpr bool kJsHeapPsram = false;
#endif

// Destino preferido de um bloco e o alternativo (tentado se o primeiro falhar)
static void duk_caps(void* udata, size_t size, uint32_t* first, uint32_t* second) {
    const bool psram = Board::profile().hasPsram;
    // Heap de fundo (servicos): sempre PSRAM. Os servicos sobem antes do
    // BLE e da malha e enchiam a RAM interna ate a reserva; o radio ficava
    // com o que sobrasse (minimo de 180 B livres medido na Guition S31).
    // CONFIG_CELEROS_JS_HEAP_PSRAM estende a regra ao app em foreground.
    if (psram && (kJsHeapPsram || udata == CelerKernel::kBackgroundHeap)) {
        *first = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
        *second = MALLOC_CAP_8BIT;
        return;
    }
    if (++s_capsCalls >= kCapsRefresh ||
        (size >= s_capsHeadroom && (size >= 512 || s_capsCalls >= kSpillRefresh))) {
        duk_caps_refresh(psram);
    }
    // A reserva precisa sobrar DEPOIS do bloco, inclusive com PSRAM.
    // O fallback continua disponivel se a regiao de transbordo falhar.
    const bool preferred = s_capsHeadroom > size;
    if (preferred) s_capsHeadroom -= size;
    if (!psram) {
        *first = preferred ? MALLOC_CAP_8BIT : MALLOC_CAP_IRAM_8BIT;
        *second = preferred ? MALLOC_CAP_IRAM_8BIT : MALLOC_CAP_8BIT;
        return;
    }
    *second = MALLOC_CAP_8BIT;
    *first = preferred ? MALLOC_CAP_8BIT : MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
}

// Orçamento para ABRIR um app (piso só no create, nunca no run): sem PSRAM,
// exigir folga generosa — app que estourar vai de OOM fatal ao my_fatal, e
// o sistema recupera com a tela de erro.
// Heap base do Duktape + API inteira com builtins em ROM e bindings
// lightfunc (medido na CYD: ~7,6KB; eram ~50KB com builtins na RAM)
static constexpr size_t kDukBase = 8 * 1024;

// Heap que ainda falta com o fonte JA carregado: base + temporarios do
// compile (~0.75x o fonte enxuto) + folga do sistema
static size_t dukHeapNeed(size_t srcLen) {
    return kNoPsramFloor + kDukBase + srcLen * 3 / 4;
}

static bool dukHeapBudgetOk(size_t srcLen) {
    if (Board::profile().hasPsram) return true;
    // Recusa ANTES (mensagem limpa) quando claramente nao cabe — OOM no
    // meio do compile/run leva ao my_fatal (reinicio). Conta a IRAM de
    // transbordo (duk_caps) junto da DRAM.
    return heap_caps_get_free_size(MALLOC_CAP_8BIT) + heap_caps_get_free_size(MALLOC_CAP_IRAM_8BIT) >
           dukHeapNeed(srcLen);
}

char* CelerKernel::loadSource(const char* path, size_t& len, bool& oom, size_t expected) {
    len = 0;
    oom = false;
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    const bool psram = Board::profile().hasPsram;
    char* src = celer::readJsSource(f, psram, expected, len, oom, [psram, expected](size_t n, bool raw) {
        // O arquivo bruto nao disputa a RAM interna com o sistema. Sem
        // PSRAM, prefira a IRAM acessivel a byte para o fonte enxuto.
#if CONFIG_SPIRAM
        // So depois de tentar o fonte bruto e medir o enxuto. O svchost
        // fornece expected e nunca reentra no seu proprio coletor.
        if (psram && !raw && !expected)
            return MemoryManager::retry("fonte", n, 4, [n] {
                return (char*)mem::alloc(n, mem::Want::Psram);
            });
#endif
        if (psram) return (char*)mem::alloc(n, mem::Want::Psram,
                                            raw ? mem::Want::Psram : mem::Want::Any);
        char* buf = (char*)heap_caps_malloc(n, MALLOC_CAP_IRAM_8BIT);
        return buf ? buf : (char*)heap_caps_malloc(n, MALLOC_CAP_8BIT);
    });
    fclose(f);
    return src;
}

// Uma linha por sessao de app, mesmo se o GC conseguir recuperar o bloco.
// O heap de servicos tem contador separado e nao e reiniciado a cada app.
static uint32_t s_svcAllocFailures = 0;
uint32_t CelerKernel::serviceAllocFailures() { return s_svcAllocFailures; }

static void noteOom(void* udata, size_t size) {
    const bool svc = udata == CelerKernel::kBackgroundHeap;
    if ((svc ? s_svcAllocFailures : s_appMemory.failures)++ != 0) return;
    char b[80];
    snprintf(b, sizeof(b), "[duk-oom] %s size=%u free=%u", svc ? "svc" : "app",
             (unsigned)size, (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));
    celer_log_println(b);
}

static void trackBlock(void* udata, bool add) {
    if (add) DeviceStats::noteJsAlloc();
    else DeviceStats::noteJsFree();
    if (udata == CelerKernel::kBackgroundHeap) return;
    if (add) s_appMemory.allocated();
    else s_appMemory.released();
}

// Ultimo recurso antes do OOM: o bloco guardado para o TLS. O Duktape roda o
// GC e repete o pedido a cada recusa, entao a 1a recusa seguida so pede GC; se
// a 2a ainda falhar, o bloco vale mais como RAM do app do que como reserva (o
// https seguinte tenta o proprio bloco e, no pior caso, devolve erro).
static uint8_t s_refused = 0;
static bool lastResort(void* p) {
    if (p) {
        s_refused = 0;
        return false;
    }
    if (s_refused == 0) {
        s_refused = 1;
        return false;
    }
    return TlsReserve::yield();
}

// O transbordo para a DRAM para antes do fim: sem este piso o app deixava 200 B
// livres e o primeiro new do Wi-Fi, do lwIP ou de um binding abortava a placa.
// Negado aqui, o app recebe um erro que pode tratar. Com PSRAM o total livre de
// MALLOC_CAP_8BIT fica longe do piso.
static constexpr size_t kSystemFloor = 6 * 1024;
static bool underFloor(size_t grow, uint32_t caps) {
    return caps == MALLOC_CAP_8BIT && heap_caps_get_free_size(caps) < grow + kSystemFloor;
}

static void *my_alloc(void *udata, duk_size_t size) {
    if (size == 0) return nullptr;
    // Um piso aqui ja foi retirado: negar no meio do run derrubava a placa no
    // caminho de erro. Esse caminho agora roda protegido (setupApp, errorText,
    // closeHeap antes da tela) e com guarda de pilha.
    uint32_t first, second;
    duk_caps(udata, size, &first, &second);
    void *p = heap_caps_malloc(size, first);
    if (!p && second != first && !underFloor(size, second)) p = heap_caps_malloc(size, second);
    if (lastResort(p)) p = heap_caps_malloc(size, MALLOC_CAP_IRAM_8BIT);
    if (!p) noteOom(udata, size);
    else trackBlock(udata, true);
    return p;
}

static void *my_realloc(void *udata, void *ptr, duk_size_t size) {
    if (size == 0) {
        free(ptr);
        if (ptr) trackBlock(udata, false);
        return nullptr;
    }
    uint32_t first, second;
    duk_caps(udata, size, &first, &second);
    void *p = heap_caps_realloc(ptr, size, first);
    if (!p && second != first) {
        const size_t had = ptr ? heap_caps_get_allocated_size(ptr) : 0;
        // encolher passa sempre; crescer pode copiar, entao conta o bloco inteiro
        if (size <= had || !underFloor(size, second)) p = heap_caps_realloc(ptr, size, second);
    }
    if (lastResort(p)) p = heap_caps_realloc(ptr, size, MALLOC_CAP_IRAM_8BIT);
    if (!p) noteOom(udata, size);
    else if (!ptr) trackBlock(udata, true);
    // realloc de bloco existente: contagem viva nao muda
    return p;
}

static void my_free(void *udata, void *ptr) {
    if (ptr) trackBlock(udata, false);
    free(ptr);
}

// Motivo do ultimo fatal do Duktape: RAM RTC sobrevive ao ESP.restart (nao
// a um power-on). O fatal reinicia sem coredump e o logcat (RAM) se perde —
// sem isto o reinicio era mudo. Lido uma vez no boot (takeLastFatal).
RTC_NOINIT_ATTR static uint32_t s_fatalMagic;
RTC_NOINIT_ATTR static char s_fatalMsg[80];
static constexpr uint32_t kFatalMagic = 0xCE1EFA7Au;

// Contexto do app corrente para o /local/lastcrash.txt e para o crash.txt
// que o boot SEGUINTE grava (CrashRecord::consumeAndLog le crashTitle/
// crashPkg): .bss morre no reboot do panic — sem RTC o "app:" saia sempre
// vazio ("- (-)"). RTC_NOINIT + magic, mesmo padrao do s_fatalMsg; lixo de
// energizacao nao vira nome de app (magic so fica de pe apos o 1o runFile).
RTC_NOINIT_ATTR static uint32_t s_crashMagic;
RTC_NOINIT_ATTR static char s_crashApp[64];
RTC_NOINIT_ATTR static char s_crashPkg[64];
static constexpr uint32_t kCrashMagic = 0xCE1AC8A9u;

const char* CelerKernel::takeLastFatal() {
    if (s_fatalMagic != kFatalMagic) return nullptr;
    s_fatalMagic = 0;
    s_fatalMsg[sizeof(s_fatalMsg) - 1] = 0;
    return s_fatalMsg;
}

// App corrente para o CrashRecord (chamado no boot seguinte ao panic: leitura
// da RAM RTC, sem alocacao, sem flash). Magic invalido (cold boot/lixo) = "".
const char* CelerKernel::crashTitle() { return s_crashMagic == kCrashMagic ? s_crashApp : ""; }
const char* CelerKernel::crashPkg() { return s_crashMagic == kCrashMagic ? s_crashPkg : ""; }

// ---------------------------------------------------------------------------
// Last crash persistente: a stack de um erro de app antes so existia no
// logcat (ring de RAM) — reboot ou tela de erro fechada e ela sumia. Gravado
// em TODO erro de app (inclusive OOM, que antes nem logava) e, no boot
// seguinte, para o fatal do runtime. Escrita direta com fopen/fwrite e
// buffer de malloc puro (NULL em falha): o caminho de OOM nao pode passar
// por std::string/new, que abortam o aparelho justamente ali.
// ---------------------------------------------------------------------------
static const char* K_LAST_CRASH = "/local/lastcrash.txt";

void CelerKernel::recordCrash(const char* kind, const char* detail) {
    // header em buffer de stack; detail escrito DIRETO do ponteiro do
    // chamador (truncado): nenhum bloco grande aqui, o erro de falta de RAM
    // e o mais valioso
    char when[32] = "sem relogio valido (NTP fora)";
    time_t now = time(nullptr);
    if (now > 1600000000) {  // epoch setado (NTP/manual): hora real
        struct tm tmv;
        localtime_r(&now, &tmv);
        strftime(when, sizeof(when), "%Y-%m-%d %H:%M", &tmv);
    }
    char head[192];
    int hn = snprintf(head, sizeof(head),
                      "CelerOS %s | %s | uptime %lus | app: %s (%s)\n%s\n",
                      CELEROS_VERSION, when, (unsigned long)(millis() / 1000),
                      crashTitle()[0] ? crashTitle() : "-",
                      crashPkg()[0] ? crashPkg() : "-", kind);
    // snprintf truncado devolve o tamanho QUE TERIA: sem o clamp o fwrite
    // abaixo lia alem do buffer (app+pkg longos + kind estouravam os 192)
    if (hn >= (int)sizeof(head)) {
        hn = (int)sizeof(head) - 1;
        head[hn - 1] = '\n';  // truncado: fecha a linha do header do mesmo jeito
    }

    size_t dn = detail != nullptr ? strlen(detail) : 0;
    if (dn > 3000) dn = 3000;  // stack inteira nao cabe nem ajuda: trunca
    size_t total = (hn > 0 ? (size_t)hn : 0) + dn + 1;

    FILE* f = fopen(K_LAST_CRASH, "wb");
    if (f == nullptr) {
        celer_log_println("lastcrash: /local indisponivel neste momento");
        return;
    }
    bool ok = true;
    if (hn > 0) ok = fwrite(head, 1, (size_t)hn, f) == (size_t)hn;
    if (ok && dn > 0) ok = fwrite(detail, 1, dn, f) == dn;
    if (ok && (dn == 0 || detail[dn - 1] != '\n')) ok = fputc('\n', f) != EOF;
    ok = (fclose(f) == 0) && ok;  // disco cheio aparece no fclose
    celer_log_printf("lastcrash: %s (%u B)\n", ok ? "gravado" : "falhou ao gravar", (unsigned)total);
}

// Dummy fatal error handler if duktape aborts
static void my_fatal(void *udata, const char *msg) {
    celer_log_print("Duktape fatal error: ");
    celer_log_println(msg ? msg : "no message");
    // app corrente embutido na mensagem RTC: o fatal e quase sempre OOM do
    // app em execucao, e saber qual importa no boot seguinte
    char rtc[80];
    snprintf(rtc, sizeof(rtc), "[%s] %s", s_crashApp[0] ? s_crashApp : "?",
             msg ? msg : "sem mensagem");
    strncpy(s_fatalMsg, rtc, sizeof(s_fatalMsg) - 1);
    s_fatalMsg[sizeof(s_fatalMsg) - 1] = 0;
    s_fatalMagic = kFatalMagic;

    // Tela estatica SEM alocacao: o fatal tipico e OOM ("alloc failed") e o
    // heap do sistema pode estar esgotado — std::string aqui era abort()
    // dentro do proprio handler (o device rebootava sem mostrar nada).
#if CONFIG_CELEROS_UI
    CelerDisplay* tft = CelerKernel::tftInstance;
    if (tft) {
        tft->clearClipRect();
        tft->startWrite();
        tft->fillScreen(THEME_BG);
        int hdr = UI::sy(52);
        tft->fillRect(0, 0, UI::W, hdr, THEME_CARD);
        tft->fillRect(0, hdr - UI::sy(3), UI::W, UI::sy(3), THEME_ERR);
        tft->setTextDatum(ML_DATUM);
        tft->setTextColor(THEME_TEXT);
        tft->drawString(i18n::TR("Erro fatal do runtime", "Runtime fatal error"),
                        UI::sx(14), hdr / 2, kui::type::title());
        tft->setTextDatum(TL_DATUM);
        tft->setTextColor(THEME_TEXT_DIM);
        bool oom = (msg && strstr(msg, "alloc"));
        tft->drawString(oom ? i18n::TR("O app ficou sem memória.", "The app ran out of memory.")
                            : i18n::TR("O app travou o runtime.", "The app broke the runtime."),
                        UI::sx(14), hdr + UI::sy(16), kui::type::body());
        tft->drawString(i18n::TR("O sistema vai reiniciar...", "The system will restart..."),
                        UI::sx(14), hdr + UI::sy(34), kui::type::body());
        tft->endWrite();
    }
#endif
    delay(2500);
    ESP.restart(); // Reboot when they close it
}

void CelerKernel::init(CelerDisplay *tft) {
    tftInstance = tft;
    TlsReserve::init();
    // Duktape heap is no longer initialized here to save 60-80KB of RAM for the WebServer/WiFi.
    // It will be allocated on-demand in runFile().
    celer_log_println("CelerKernel initialized successfully.");
}

// ---------------------------------------------------------------------------
// Telemetria de fim de sessao (apps.log, uma linha por app): duracao, motivo
// de saida e o heap antes/depois. Buffer de stack + LogPersist::app (zero
// malloc): roda tambem nos caminhos de OOM, onde std::string/new abortariam
// o aparelho.
// ---------------------------------------------------------------------------
static void logAppSession(const char* appPkg, uint32_t startMs, size_t heapStart) {
    const size_t heapEnd = heap_caps_get_free_size(MALLOC_CAP_8BIT) +
                           heap_caps_get_free_size(MALLOC_CAP_IRAM_8BIT);
    char msg[144];
    snprintf(msg, sizeof(msg), "sessao=%.1fs saida=%s heap %u->%u pico_blocos=%u falhas_alloc=%u",
             (millis() - startMs) / 1000.0f, s_exitReason,
             (unsigned)heapStart, (unsigned)heapEnd,
             (unsigned)s_appMemory.peak, (unsigned)s_appMemory.failures);
    LogPersist::app((appPkg != nullptr && appPkg[0] != '\0') ? appPkg : "run", msg);
}

// [err] -> [texto]; *clean = saida pedida pelo app. Roda sob duk_safe_call:
// ler as propriedades e montar a stack alocam (nomes, getter de "stack"), e no
// OOM a recusa fora de chamada protegida ia ao my_fatal, que reinicia a placa.
static duk_ret_t errorText(duk_context* ctx, void* clean) {
    if (duk_is_error(ctx, -1)) {
        // Marcado por throwAppExit do JSBindings
        duk_get_prop_string(ctx, -1, "celerExit");
        *(bool*)clean = duk_is_boolean(ctx, -1) && duk_get_boolean(ctx, -1);
        duk_pop(ctx);
        if (*(bool*)clean) return 1;
        duk_get_prop_string(ctx, -1, "stack");
        // sem stack (o app apagou e.stack): vale a mensagem do erro
        if (!duk_is_string(ctx, -1)) duk_pop(ctx);
    } else if (duk_is_string(ctx, -1) && strcmp(duk_get_string(ctx, -1), "OS_EXIT") == 0) {
        // String exata lancada por apps legados (o Terminal relanca a que
        // recebe). Comparar substring fechava o app em silencio.
        *(bool*)clean = true;
        return 1;
    }
    duk_safe_to_string(ctx, -1);
    return 1;
}

// Fim do heap do app (idempotente)
static void closeHeap() {
    if (!CelerKernel::ctx) return;
    JsDebugger::detach(CelerKernel::ctx);
    JSBindings::heapDetaching();
    duk_destroy_heap(CelerKernel::ctx);
    CelerKernel::ctx = nullptr;
}

// Com erro, destroi o heap do app antes de gravar e desenhar: as duas coisas
// pedem RAM (arquivo, std::string da tela) e no OOM quem a ocupava era o app —
// o new sem excecao abortava e a placa reiniciava no lugar da tela de erro.
void CelerKernel::checkJSError(duk_context *ctx, duk_int_t result) {
    if (result != 0) {
        bool clean = false;
        const bool read = duk_safe_call(ctx, errorText, &clean, 1, 1) == DUK_EXEC_SUCCESS;
        if (read && clean) {
            duk_pop(ctx);
            s_exitReason = "exitApp";
            return;
        }
        const char* text = read ? duk_get_string(ctx, -1) : nullptr;
        // Sem RAM ate para montar o erro, o Duktape lanca um "Error" sem texto
        if (!text || (s_appMemory.failures && strcmp(text, "Error") == 0)) text = "alloc failed";
        char errorMsg[1024];  // na pilha: sobrevive ao heap (tela e log mostram menos)
        strlcpy(errorMsg, text, sizeof(errorMsg));
        closeHeap();

        // Intercept OOM signals
        if (strstr(errorMsg, "alloc") != nullptr || strstr(errorMsg, "out of memory") != nullptr) {
            // antes este caminho era mudo (nem no UART): morte silenciosa do app
            celer_log_printf("JS OOM (sem memoria): %s\n", errorMsg);
            s_exitReason = "oom";
            recordCrash("OOM (sem memoria)", errorMsg);
            showRuntimeError(i18n::TR("Sem memória", "Out of memory"), kOomHint);
            // This is a soft-error (not Duktape fatal), so we can just return safely to Launcher
            return;
        }

        // O executor do app devolve o timeout como RangeError.
        s_exitReason = strstr(errorMsg, "execution timeout") != nullptr ? "timeout" : "erro";

        celer_log_print("JS Execution Error: ");
        celer_log_println(errorMsg);
        recordCrash("Erro no app", errorMsg);

        showRuntimeError(i18n::TR("Erro no app", "App error"), errorMsg);
        return;
    }
    s_exitReason = "ok";
    duk_pop(ctx);
}

void CelerKernel::executeJS(const char* jsCode) {
    if (!ctx) return;
    
    duk_int_t rc = duk_peval_string(ctx, jsCode);
    checkJSError(ctx, rc);
}

// Objetos da API e nome do arquivo (devolvido para o compile). Alocam no heap
// do app: sob duk_safe_call, faltar RAM aqui e a tela "Sem memoria", nao o
// my_fatal com reinicio.
struct AppSetup {
    const char *file, *title, *pkg, *version;
    uint32_t perms;
    int api;
    bool topbar;
};
static duk_ret_t setupApp(duk_context* ctx, void* udata) {
    const AppSetup* a = (const AppSetup*)udata;
    JSBindings::init(ctx, CelerKernel::tftInstance, a->title, a->topbar, a->pkg, a->perms, a->api,
                     a->version);
    duk_push_string(ctx, a->file);
    return 1;
}

void CelerKernel::runFile(const char* filePath, const char* appTitle, bool topbarFixed,
                         const char* appPkg, uint32_t perms, int appApi,
                         const char* appVersion) {
    // Abrir app acorda a tela (AOD/dim escondiam o app recem-launchado em
    // launches remotos/autostart: sem toque, o ScreenPower nunca sabia).
    Backlight::noteActivity();
    // contexto do lastcrash: quem estava rodando quando o erro aconteceu
    strncpy(s_crashApp, appTitle ? appTitle : "", sizeof(s_crashApp) - 1);
    s_crashApp[sizeof(s_crashApp) - 1] = 0;
    strncpy(s_crashPkg, appPkg ? appPkg : "", sizeof(s_crashPkg) - 1);
    s_crashPkg[sizeof(s_crashPkg) - 1] = 0;
    s_crashMagic = kCrashMagic;  // contexto valido para o CrashRecord do boot seguinte
    s_sessionStart = millis();
    s_exitReason = "ok";
    if (ctx) {
        JSBindings::heapDetaching();  // heap morto: present() de servico nao bombeia
        duk_destroy_heap(ctx);
        ctx = nullptr;
    }

    s_appMemory = {};

    // Sem PSRAM: o app e dono do vidro — buffer do Canvas (16KB) e caches
    // de icone (~10KB cada) voltam ao heap para o Duktape; o launcher
    // realoca/recarrega sozinho ao voltar
#if CONFIG_CELEROS_UI
    if (!Board::profile().hasPsram) {
        kui::releaseCanvasBuffer();
        Icon::releaseAll();
    }
#endif
    // heap que o app pode usar: DRAM + IRAM de transbordo (duk_caps)
    appLaunchFreeHeap = heap_caps_get_free_size(MALLOC_CAP_8BIT) + heap_caps_get_free_size(MALLOC_CAP_IRAM_8BIT);

#if CONFIG_CELEROS_NATIVE_APPS
    const char* base = strrchr(filePath, '/');
    if (base && strcmp(base, "/main.clrn") == 0) {
        DeviceStats::noteNativeApp(true);
        extern std::string s_appDir;
        s_appDir.assign(filePath, size_t(base - filePath));
        s_appWindow = {};
        TlsReserve::release();
        JSBindings::init(nullptr, tftInstance, appTitle, topbarFixed, appPkg, perms, appApi, appVersion);
        if (!FileSystem::exists((s_appDir + "/app.json").c_str()) ||
            !JSBindings::runNativeApp(filePath)) {
            s_exitReason = "native";
            celer_log_printf("[APP1] failed: %s\n", filePath);
        }
        finishApp(appPkg, appVersion, 0);
        DeviceStats::noteNativeApp(false);
        return;
    }
#endif
    const uint32_t t0 = millis();
    // Fonte PRIMEIRO: o bloco contiguo sai do heap ainda pouco fragmentado
    // (antes do heap Duktape espalhar alocacoes pequenas)
    size_t srcLen = 0;
    bool srcOom = false;
    char* src = loadSource(filePath, srcLen, srcOom);
    if (src == nullptr) {
        celer_log_printf(srcOom ? "sem bloco para o fonte: %s (maior bloco %u)\n" : "Failed to read JS file: %s\n",
                         filePath, (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
        if (srcOom) showRuntimeError(i18n::TR("Sem memória", "Out of memory"), kOomHint);
        // so e OOM quando o bloco falhou; arquivo ausente/ilegivel tinha que
        // sair como motivo proprio (apps.log acusava fonte_oom a toa)
        s_exitReason = srcOom ? "fonte_oom" : "sem_fonte";
        s_crashMagic = 0;  // o app nao chegou a rodar: sem atribuicao de crash
        logAppSession(appPkg, s_sessionStart, appLaunchFreeHeap);
        return;
    }

    if (!dukHeapBudgetOk(srcLen)) {
        celer_log_printf("heap baixo p/ app JS: livre=%u precisa=%u (fonte %u)\n",
                         (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT), (unsigned)dukHeapNeed(srcLen),
                         (unsigned)srcLen);
        s_exitReason = "budget_oom";
        s_crashMagic = 0;
        logAppSession(appPkg, s_sessionStart, appLaunchFreeHeap);
        free(src);
        showRuntimeError(i18n::TR("Sem memória", "Out of memory"), kOomHint);
        return; // Soft exit back to OS
    }

    celer_log_printf("[duk] fonte lido: %u ms\n", (unsigned)(millis() - t0));
    CodeCache::beginApp(src, srcLen);  // sem heap de app vivo: pode apagar o log de codigo
    // App sem rede fica com a RAM do bloco; os servicos param enquanto ele roda
    if (perms & celer::PERM_NET) TlsReserve::hold();
    else TlsReserve::release();
    const size_t freeBefore = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    s_capsCalls = kCapsRefresh;  // descarta a estimativa do app anterior ou do svchost
    guardStack();
#if CONFIG_SPIRAM
    ctx = MemoryManager::retry("heap-js", kDukBase, 4, [] {
        return duk_create_heap(my_alloc, my_realloc, my_free, nullptr, my_fatal);
    });
#else
    ctx = duk_create_heap(my_alloc, my_realloc, my_free, nullptr, my_fatal);
#endif
    if (!ctx) {
        free(src);
        TlsReserve::hold();
        celer_log_println("Failed to create Duktape heap for app.");
        s_exitReason = "heap_oom";
        s_crashMagic = 0;
        logAppSession(appPkg, s_sessionStart, appLaunchFreeHeap);
        showRuntimeError(i18n::TR("Sem memória", "Out of memory"), kOomHint);
        return; // Soft exit back to OS
    }
    s_appWindow = {};

    // `debug on` (celerctl debug): attacha ANTES de compilar/executar, com
    // o heap ainda vazio — breakpoints e o handshake completos do app
    JsDebugger::noteApp(filePath);
    if (JsDebugger::requested()) JsDebugger::attach(ctx);

    // Pasta do app p/ require() de modulos (API 23): qualquer entrada de
    // pasta que tenha app.json irmao (a API 56 aceita "main" fora do main.js;
    // encravado no nome do arquivo, um app com "main":"boot.js" abria SEM
    // require()/deps e o trial de sistema nem revertia no compile-fail).
    // .js avulso (shell run fora de pasta de app) continua sem modulos.
    {
        extern std::string s_appDir;  // Runtime/JsInternal.h; define JsModules.cpp
        extern void jsLoadAppDeps(const char* appDir);  // idem, JsModules.cpp
        const char* slash = strrchr(filePath, '/');
        if (slash) {
            s_appDir.assign(filePath, (size_t)(slash - filePath));
            if (!FileSystem::exists((s_appDir + "/app.json").c_str())) s_appDir.clear();
        } else {
            s_appDir.clear();
        }
        // Deps compartilhadas (API 30): deps.json da pasta resolve os
        // require() que caem fora dela (cache do hub em /local/modules)
        jsLoadAppDeps(s_appDir.c_str());
    }

    AppSetup setup{filePath, appTitle, appPkg, appVersion, perms, appApi, topbarFixed};
    duk_int_t rc = duk_safe_call(ctx, setupApp, &setup, 0, 1);
    celer_log_printf("[duk] heap base+API: %u B (livre %u, iram %u)\n",
                     (unsigned)(freeBefore - heap_caps_get_free_size(MALLOC_CAP_8BIT)),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_IRAM_8BIT));
    
    {
        // consome o nome do arquivo que o setupApp deixou no topo
        if (rc == DUK_EXEC_SUCCESS) rc = duk_pcompile_lstring_filename(ctx, 0, src, srcLen);
        free(src);  // o bytecode ja esta no heap: o fonte volta antes do app rodar
        // Com o fonte grande nao coube antes; o bloco que ele libera serve
        if (perms & celer::PERM_NET) TlsReserve::hold();
        celer_log_printf("[duk] compilado: livre %u (fonte %u B, %u ms)\n",
                         (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT), (unsigned)srcLen,
                         (unsigned)(millis() - t0));
        if (rc != 0) {
            TlsReserve::release();
            checkJSError(ctx, rc);
            s_exitReason = "compile";  // checkJSError marcou "erro": o app nem rodou
            logAppSession(appPkg, s_sessionStart, appLaunchFreeHeap);
            // Trial de app de sistema: compile quebrou = a versao nova nunca
            // abre, e o return abaixo SALTA o bloco de trial do fim. Reverte
            // aqui (so FS, heap ja destruido); sem isto o .old ficava preso
            // no staging para sempre — boot estavel nao reverte (recover).
            extern std::string s_appDir;  // Runtime/JsInternal.h (vazio em .js avulso)
            if (!s_appDir.empty()) celer::apppkg::revertTrial(s_appDir.c_str());
            closeHeap();
            TlsReserve::hold();
            s_crashMagic = 0;  // o app nem rodou: sem atribuicao de crash
            return;
        }
    }

    rc = duk_pcall(ctx, 0);
    finishApp(appPkg, appVersion, rc);
}

void CelerKernel::finishApp(const char* appPkg, const char* appVersion, duk_int_t rc) {
    TlsReserve::release();  // a tela de erro precisa de RAM
    s_appWindow = {};
    // o recorte do display e do app (faixa/System.setClip): o launcher e as
    // telas de erro desenham na tela inteira
    if (tftInstance) tftInstance->clearClipRect();
    BoardIO::ledOff();  // LED e estado do app: nao fica aceso depois que ele sai
    BoardIO::stripsOff();  // idem fitas WS2812
    BoardIO::servosOff();  // servo sem dono nao segura forca (esquenta/gasta bateria)
    celerAnalogWriteReset();  // canais LEDC 0..2 do analogWrite idem (vazavam entre apps)
    JSBindings::appExitCleanup();  // keepAwake + brilho/volume/tela de app comum
    if (ctx) checkJSError(ctx, rc);
    closeHeap();  // o que vem abaixo (trial, log) usa std::string: RAM de volta antes

    // Update de app de sistema em trial: abrir/sair limpo confirma a versao
    // nova; erro (inclusive OOM/timeout) devolve o .old na hora. Sem isto a
    // confirmacao so viria no proximo boot e um app quebrado ficaria no ar
    // ate la. Para app sem trial, os dois helpers sao um stat e voltam.
    extern std::string s_appDir;  // Runtime/JsInternal.h (vazio em .js avulso)
    if (!s_appDir.empty()) {
        if (strcmp(s_exitReason, "ok") == 0 || strcmp(s_exitReason, "exitApp") == 0) {
            // So confirma se o que rodou E a versao que esta no disco. A Loja
            // se auto-atualiza com ela mesma aberta: o app.json novo aparece
            // antes de a versao nova rodar, e confirmar aqui validaria um
            // codigo que nunca abriu. Nesse caso o trial fica para o proximo
            // lancamento (ou para o boot decidir).
            if (celer::apppkg::trialPending(s_appDir.c_str())) {
                const std::string json =
                    FileSystem::readManifest((s_appDir + "/app.json").c_str());
                // Mesmo teto do installZip (16 KB): app.json gigante (SD
                // mexido a mao) nao pode crescer sem teto dentro do parser
                // no caminho sem PSRAM; acima disso o trial fica pendente e
                // o boot decide (direcao segura).
                if (!json.empty() && json.size() <= 16 * 1024) {
                    const celer::AppManifest mf = celer::parseAppManifest(json);
                    if (mf.version.empty() || appVersion == nullptr ||
                        mf.version == appVersion) {
                        celer::apppkg::commitTrial(s_appDir.c_str());
                    }
                }
            }
        } else {
            celer::apppkg::revertTrial(s_appDir.c_str());
        }
    }

    TlsReserve::hold();  // antes de os servicos voltarem

    logAppSession(appPkg, s_sessionStart, appLaunchFreeHeap);
    // App encerrado: o contexto de crash RTC desliga — um panic do LAUNCHER
    // depois da saida nao pode sair no crash.txt com o nome do ultimo app.
    s_crashMagic = 0;
}

void CelerKernel::loop() {
    
}
