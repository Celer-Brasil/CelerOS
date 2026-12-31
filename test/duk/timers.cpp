// Exercita os bindings do firmware com relogio controlado e Duktape real.
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include "duktape.h"
#include "../../main/Runtime/TimerDeadline.h"

static uint32_t clockMs, reads;
static uint32_t millis() { ++reads; return clockMs; }
static void esp_task_wdt_reset() {}
static duk_context* s_jsCtx;
extern "C" duk_bool_t celer_exec_timeout_check(void*) { return 0; }

namespace JSBindings {
void timersTick(duk_context*, uint32_t = 0, uint32_t = 0);
duk_ret_t js_setTimeout(duk_context*);
duk_ret_t js_setInterval(duk_context*);
duk_ret_t js_clearTimeout(duk_context*);
duk_ret_t js_clearInterval(duk_context*);
void timersResetAll();
void timersResetSvc();
int timersSvcDelayMs(int);
void timersUseSvcHost(bool);
void timersSvcHooks(void (*)(duk_context*), void (*)(duk_context*),
                    void (*)(duk_context*, const char*));
void timersClearCtx(duk_context*);
void heapDetaching();
void appWait(duk_context*, int);
}
#include "timers_body.inc"

static void eval(duk_context* ctx, const char* src) {
    if (duk_peval_string(ctx, src) != 0) {
        fprintf(stderr, "%s\n", duk_safe_to_string(ctx, -1));
        abort();
    }
    assert(duk_to_boolean(ctx, -1));
    duk_pop(ctx);
}

// Espera real do app com relogio virtual e dois heaps independentes.
#define CONFIG_CELEROS_APP_SERVICES 1
static bool s_appTouchRead;
static uint32_t pumps, pumpCost, exitAfter, lastYield, maxWait;
static duk_context* serviceHeap;
static void delay(uint32_t ms) {
    assert(ms > 0);
    if (ms > maxWait) maxWait = ms;
    clockMs += ms;
}
namespace Board {
struct Profile { bool hasPsram = true; };
static Profile profile() { return {}; }
}
static struct {
    uint32_t getFreeHeap() { return 1024 * 1024; }
    uint32_t getMaxAllocHeap() { return 512 * 1024; }
} ESP;
constexpr int MALLOC_CAP_INTERNAL = 1, MALLOC_CAP_8BIT = 2;
static uint32_t heap_caps_get_free_size(int) { return 128 * 1024; }
static void checkRemoteAppExit(duk_context* ctx) {
    if (exitAfter && pumps >= exitAfter) duk_error(ctx, DUK_ERR_ERROR, "exit");
}
namespace CelerKernel {
static void noteAppYield() { lastYield = clockMs; }
}
namespace JSBindings {
static void present() { timersTick(s_jsCtx); }
}
namespace CelerServices {
static void tickPresent() {
    ++pumps;
    JSBindings::timersUseSvcHost(true);
    JSBindings::timersTick(serviceHeap, clockMs, 8);
    JSBindings::timersUseSvcHost(false);
    clockMs += pumpCost;
}
}
#include "wait_body.inc"

static void testWait(duk_context* ctx) {
    using namespace JSBindings;
    s_jsCtx = ctx;
    serviceHeap = duk_create_heap_default();
    assert(serviceHeap);
    timersResetAll();
    timersResetSvc();
    timersSvcHooks(nullptr, nullptr, nullptr);
    clockMs = UINT32_MAX - 60;
    duk_push_c_function(serviceHeap, js_setInterval, 2);
    duk_put_global_string(serviceHeap, "interval");
    timersUseSvcHost(true);
    eval(serviceHeap, "var count=0;interval(function(){count++},10)>0");
    timersUseSvcHost(false);
    eval(ctx, "var appCount=0;timeout(function(){appCount++},10)>0");
    uint32_t start = clockMs;
    pumpCost = 3;
    appWait(ctx, 105);
    assert(clockMs - start == 105 && lastYield == clockMs && pumps == 10);
    eval(serviceHeap, "count===10");
    eval(ctx, "appCount===0");  // sem reentrada no meio do delay
    appWait(ctx, 1);
    eval(ctx, "appCount===1");
    assert(clockMs - start == 106 && pumps == 10);
    timersResetSvc();
    pumps = pumpCost = maxWait = 0;
    start = clockMs;
    appWait(ctx, 60000);
    assert(clockMs - start == 30000 && maxWait == 50 && pumps == 599);
    pumps = 0;
    exitAfter = 1;
    duk_push_c_function(ctx, [](duk_context* t) -> duk_ret_t {
        JSBindings::appWait(t, 30000);
        return 0;
    }, 0);
    start = clockMs;
    assert(duk_pcall(ctx, 0) != DUK_EXEC_SUCCESS && clockMs - start == 50);
    duk_pop(ctx);
    duk_destroy_heap(serviceHeap);
}

int main() {
    using namespace JSBindings;
    duk_context* ctx = duk_create_heap_default();
    assert(ctx);
    duk_push_c_function(ctx, js_setInterval, 2); duk_put_global_string(ctx, "interval");
    duk_push_c_function(ctx, js_setTimeout, 2); duk_put_global_string(ctx, "timeout");
    duk_push_c_function(ctx, js_clearTimeout, 1); duk_put_global_string(ctx, "cancel");
    timersResetAll();
    timersTick(ctx);
    assert(reads == 0);

    clockMs = UINT32_MAX - 4;
    eval(ctx, "var n=0, i=interval(function(){n++},10); i===1");
    clockMs = 4; timersTick(ctx); eval(ctx, "n===0");
    clockMs = 5; timersTick(ctx); eval(ctx, "n===1");
    clockMs += 86400003; timersTick(ctx); eval(ctx, "n===2");  // 24h de atraso
    clockMs += 6; timersTick(ctx); eval(ctx, "n===2");
    ++clockMs; timersTick(ctx); eval(ctx, "n===3");
    s_appHost.nextId = INT32_MAX;  // o handle 1 ainda esta vivo
    eval(ctx, "var j=timeout(function(){cancel(i);n+=7},10); j!==i && j>0");
    clockMs += 10; timersTick(ctx); eval(ctx, "n===11");
    reads = 0; timersTick(ctx); assert(reads == 0);

    // O callback reutiliza o proprio slot e cria outro mais adiante.
    // So o segundo pode disparar no mesmo giro, nunca de forma reentrante.
    duk_push_c_function(ctx, [](duk_context* t) -> duk_ret_t {
        clockMs += 10;
        JSBindings::timersTick(t);
        return 0;
    }, 0);
    duk_put_global_string(ctx, "work");
    eval(ctx, "var calls='';timeout(function(){timeout(function(){calls+='a'},10);"
              "timeout(function(){calls+='b'},10);work();calls+='c'},10)>0");
    timersTick(ctx);
    clockMs += 10; timersTick(ctx); eval(ctx, "calls==='cb'");
    timersTick(ctx); eval(ctx, "calls==='cba'");

    eval(ctx, "var ids=[]; for(var k=0;k<8;k++)ids.push(timeout(function(){},10));"
              "ids.every(function(id){return id>0}) && timeout(function(){},10)===0");
    eval(ctx, "cancel(ids[3]); var fresh=interval(function(){},100); fresh>0 && fresh!==ids[3]");
    timersResetAll(); reads = 0; timersTick(ctx); assert(reads == 0);

    timersResetSvc();
    reads = 0;
    assert(timersSvcDelayMs(50) == 50 && reads == 0);
    timersUseSvcHost(true);
    duk_push_thread(ctx);
    duk_context* svc = duk_get_context(ctx, -1);
    eval(svc, "var svcId=interval(function(){n++},10);svcId>0");
    assert(timersSvcDelayMs(50) == 10);
    eval(ctx, "cancel(svcId);true");  // outro contexto nao cancela o timer
    clockMs += 10; timersTick(ctx); eval(svc, "n===12");
    timersClearCtx(svc); reads = 0; timersTick(ctx); assert(reads == 0);

    // Service.stop() pode soltar a ultima referencia da thread no hook.
    // O retorno ja saiu da pilha. Em erro so o hook de crash faz o pop.
    static int ends, crashes;
    timersSvcHooks(nullptr, [](duk_context* t) {
        assert(duk_get_top(t) == 0);
        ++ends;
    }, [](duk_context* t, const char* err) {
        assert(duk_get_top(t) == 1 && err != nullptr);
        duk_pop(t);
        ++crashes;
    });
    eval(svc, "timeout(function(){return 42},10)>0");
    clockMs += 10; timersTick(ctx);
    assert(ends == 1 && crashes == 0);
    eval(svc, "timeout(function(){throw Error('falha')},10)>0");
    clockMs += 10; timersTick(ctx);
    assert(ends == 1 && crashes == 1);

    // Oito callbacks de 4 ms e intervalos de 10 ms. Os primeiros ja
    // venceram de novo antes de chegar aos ultimos. A fila deve girar.
    timersResetSvc();
    timersSvcHooks(nullptr, [](duk_context*) { clockMs += 4; }, nullptr);
    clockMs = UINT32_MAX - 14;
    eval(svc, "var order='';for(var k=0;k<8;k++)(function(i){"
              "interval(function(){order+=i},10)})(k);true");
    clockMs += 10;
    for (int turn = 0; turn < 4; ++turn) {
        const uint32_t start = clockMs;
        timersTick(ctx, start, 8);
        assert(clockMs - start == 8);
        assert(timersSvcDelayMs(50) == 1);
    }
    eval(svc, "order==='01234567'");
    // A carga do servico tambem consome a fatia. Sem tempo, adia tudo.
    timersTick(ctx, clockMs - 8, 8);
    eval(svc, "order==='01234567'");
    timersTick(ctx, clockMs - 4, 8);
    eval(svc, "order==='012345670'");
    timersClearCtx(svc);

    // Erro lento tambem cede, inclusive depois da volta de millis().
    timersResetSvc();
    timersSvcHooks(nullptr, nullptr, [](duk_context* t, const char*) {
        duk_pop(t);
        clockMs += 12;
    });
    eval(svc, "timeout(function(){throw Error('lento')},10);"
              "timeout(function(){order+='x'},10)>0");
    clockMs += 10;
    timersTick(ctx, clockMs, 8);
    eval(svc, "order==='012345670'");
    timersTick(ctx, clockMs, 8);
    eval(svc, "order==='012345670x'");

    // Sete intervalos de A nao podem ocupar os quatro giros antes de B.
    // Com fatia de um callback, a vez de B sobrevive ate o proximo giro.
    timersResetSvc();
    timersSvcHooks(nullptr, [](duk_context*) { clockMs += 4; }, nullptr);
    clockMs = UINT32_MAX - 12;
    eval(svc, "order='';for(var i=0;i<7;++i)(function(k){"
              "interval(function(){order+=k},10)})(i);true");
    eval(ctx, "interval(function(){order+='B'},10)>0");
    clockMs += 10;
    timersTick(ctx, clockMs, 4);
    timersTick(ctx, clockMs, 4);
    eval(svc, "order==='0B'");
    for (int i = 0; i < 6; ++i) timersTick(ctx, clockMs, 8);
    eval(svc, "order.replace(/B/g,'').slice(0,7)==='0123456'");

    // Doze donos possiveis: o pool dos servicos passa de 8 e para em 16, o do
    // app segue em 8. Todos os 16 disparam.
    timersResetSvc();
    timersSvcHooks(nullptr, nullptr, nullptr);
    eval(svc, "order='';var ids=0;for(var i=0;i<16;++i)"
              "if(timeout(function(){order+='t'},10)>0)++ids;ids===16");
    eval(ctx, "timeout(function(){},10)===0");
    clockMs += 10;
    for (int i = 0; i < 16; ++i) timersTick(ctx, clockMs, 8);
    eval(svc, "order.length===16");
    timersResetSvc();
    timersSvcHooks(nullptr, nullptr, nullptr);

    // Atraso desempata, inclusive com slots reutilizados. Cancelar no
    // callback tira o outro timer da selecao ainda neste giro.
    timersClearCtx(ctx);
    timersClearCtx(svc);
    eval(svc, "order=''; var next=timeout(function(){order+='x'},20);"
              "timeout(function(){cancel(next);order+='a'},10)>0");
    clockMs += 25;
    timersTick(ctx, clockMs, 8);
    eval(svc, "order==='a'");
    assert(timersSvcDelayMs(50) == 50);

    // O prazo em espera muda se o dono cancela, se o slot e reutilizado
    // por outra thread ou se o servico termina antes de disparar.
    timersResetSvc();
    timersSvcHooks(nullptr, nullptr, nullptr);
    clockMs = UINT32_MAX - 15;
    eval(svc, "order='';timeout(function(){order+='L'},70)>0");
    timersTick(ctx, clockMs, 8);
    eval(svc, "var soon=timeout(function(){order+='x'},20);soon>0");
    timersTick(ctx, clockMs, 8);
    assert(timersSvcDelayMs(100) == 20);
    eval(svc, "cancel(soon);true");
    assert(timersSvcDelayMs(100) == 70);
    timersTick(ctx, clockMs, 8);
    eval(ctx, "timeout(function(){order+='y'},30)>0");
    timersTick(ctx, clockMs, 8);
    assert(timersSvcDelayMs(100) == 30);
    timersClearCtx(ctx);
    assert(timersSvcDelayMs(100) == 70);
    timersTick(ctx, clockMs, 8);
    eval(svc, "timeout(function(){order+='A';timeout(function(){order+='B'},10)},20)>0");
    clockMs += 19;
    timersTick(ctx, clockMs, 8);
    eval(svc, "order===''");
    ++clockMs;
    timersTick(ctx, clockMs, 8);
    assert(timersSvcDelayMs(100) == 10);
    clockMs += 10;
    timersTick(ctx, clockMs, 8);
    eval(svc, "order==='AB'");
    clockMs += 40;
    timersTick(ctx, clockMs, 8);
    eval(svc, "order==='ABL'");
    assert(timersSvcDelayMs(100) == 100);
    timersUseSvcHost(false);
    testWait(ctx);
    duk_destroy_heap(ctx);
}
