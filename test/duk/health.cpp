// Dois heaps reais com os ganchos do firmware, tempo e falhas controlados.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include "duktape.h"
#include "../../main/Kernel/Core/JsHealth.h"

static uint32_t now, logs, live;
static bool background, debug, reject;
static uint32_t millis() { return now; }
static void esp_task_wdt_reset() {}
static void celer_log_println(const char*) { ++logs; }
static constexpr unsigned MALLOC_CAP_8BIT = 1;
static constexpr unsigned MALLOC_CAP_IRAM_8BIT = 4;
// Reserva do TLS: devolve o bloco uma vez e a RAM volta
static int reserve, yields;
namespace TlsReserve {
bool yield() { ++yields; if (!reserve) return false; --reserve; reject = false; return true; }
}
static size_t dram = 65536;
static size_t heap_caps_get_free_size(unsigned) { return dram; }
static size_t heap_caps_get_allocated_size(void* p) { return malloc_usable_size(p); }
static bool iramFull;  // regiao preferida cheia: so resta o transbordo na DRAM
static uint32_t dukFirst = 1, dukSecond = 2;
static void* heap_caps_malloc(size_t n, unsigned caps) {
    return reject || (iramFull && caps != MALLOC_CAP_8BIT) ? nullptr : malloc(n);
}
static void* heap_caps_realloc(void* p, size_t n, unsigned caps) {
    return reject || (iramFull && caps != MALLOC_CAP_8BIT) ? nullptr : realloc(p, n);
}
static void duk_caps(void*, size_t, uint32_t* first, uint32_t* second) {
    *first = dukFirst;
    *second = dukSecond;
}
namespace DeviceStats {
void noteJsAlloc() { ++live; }
void noteJsFree() { assert(live); --live; }
}
namespace JSBindings { bool inService() { return background; } }
namespace JsDebugger { bool attached(duk_context*) { return debug; } }
namespace CelerKernel {
static duk_context* ctx;
static char tag;
static void* const kBackgroundHeap = &tag;
void noteAppYield();
}
#include "health_body.inc"

int main() {
    using namespace CelerKernel;
    ctx = duk_create_heap(my_alloc, my_realloc, my_free, nullptr, nullptr);
    assert(ctx && s_appMemory.live && s_appMemory.live == live);
    const auto app = s_appMemory;
    auto* svc = duk_create_heap(my_alloc, my_realloc, my_free, kBackgroundHeap, nullptr);
    assert(svc && live > app.live);
    assert(s_appMemory.live == app.live && s_appMemory.peak == app.peak);

    // Limite de 250 ms mesmo com o debugger do app conectado. O erro
    // nao vaza para o app e o proximo callback ganha uma janela nova.
    const char* work = "for(var i=0;i<500000;++i){}";
    noteAppYield();
    background = true;
    noteAppYield();
    now = 251;
    debug = true;
    assert(duk_peval_string(svc, work) != DUK_EXEC_SUCCESS);
    assert(strstr(duk_safe_to_string(svc, -1), "execution timeout"));
    duk_pop(svc);
    debug = background = false;
    assert(duk_peval_string(ctx, work) == DUK_EXEC_SUCCESS);
    duk_pop(ctx);
    now = 1001;
    assert(duk_peval_string(ctx, work) != DUK_EXEC_SUCCESS);
    duk_pop(ctx);
    background = true;
    noteAppYield();
    assert(duk_peval_string(svc, work) == DUK_EXEC_SUCCESS);
    duk_pop(svc);
    background = false;
    noteAppYield();

    // Falha de realloc preserva o bloco. Os dois destinos de memoria
    // recusados contam como uma unica falha para o app.
    uint32_t before = s_appMemory.live;
    void* block = my_realloc(nullptr, nullptr, 8);
    assert(block && s_appMemory.live == before + 1);
    reject = true;
    assert(!my_alloc(kBackgroundHeap, 16) && s_appMemory.failures == 0);
    assert(!my_alloc(kBackgroundHeap, 32) && s_svcAllocFailures == 2 && logs == 1);
    assert(!my_realloc(nullptr, block, 128));
    assert(!my_alloc(nullptr, 32));
    assert(s_appMemory.live == before + 1 && s_appMemory.failures == 2 && logs == 2);
    assert(s_svcAllocFailures == 2);
    // Reserva do TLS: a 1a recusa so pede GC, a 2a seguida cede o bloco e o
    // pedido passa sem contar falha nova.
    reject = false;
    void* fresh = my_alloc(nullptr, 8);
    assert(fresh);
    reject = true;
    reserve = 1;
    yields = 0;
    assert(!my_alloc(nullptr, 32) && yields == 0);
    const uint32_t failed = s_appMemory.failures;
    void* saved = my_alloc(nullptr, 32);
    assert(saved && yields == 1 && reserve == 0 && s_appMemory.failures == failed);
    my_free(nullptr, saved);
    my_free(nullptr, fresh);
    reject = false;

    // Piso da DRAM: com a IRAM cheia o app recebe ate sobrarem 6 KB. Crescer
    // abaixo disso falha, encolher sempre passa.
    dukFirst = 4;
    dukSecond = MALLOC_CAP_8BIT;
    iramFull = true;
    dram = 6 * 1024 + 256;
    void* last = my_alloc(nullptr, 256);
    assert(last && !my_alloc(nullptr, 257));
    dram = 6 * 1024;
    assert(!my_realloc(nullptr, last, 2048));
    last = my_realloc(nullptr, last, 16);
    assert(last);
    my_free(nullptr, last);
    dukFirst = 1;
    dukSecond = 2;
    iramFull = false;
    dram = 65536;
    assert(!my_realloc(nullptr, block, 0) && s_appMemory.live == before);
    duk_destroy_heap(ctx);
    assert(!s_appMemory.live && live > 0);
    duk_destroy_heap(svc);
    assert(!live);
}
