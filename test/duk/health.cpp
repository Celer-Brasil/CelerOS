// Dois heaps reais com os ganchos do firmware, tempo e falhas controlados.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "duktape.h"
#include "../../main/Kernel/Core/JsHealth.h"

static uint32_t now, logs, live;
static bool background, debug, reject;
static uint32_t millis() { return now; }
static void esp_task_wdt_reset() {}
static void celer_log_println(const char*) { ++logs; }
static constexpr unsigned MALLOC_CAP_8BIT = 1;
static size_t heap_caps_get_free_size(unsigned) { return 65536; }
static void* heap_caps_malloc(size_t n, unsigned) { return reject ? nullptr : malloc(n); }
static void* heap_caps_realloc(void* p, size_t n, unsigned) {
    return reject ? nullptr : realloc(p, n);
}
static void duk_caps(void*, size_t, uint32_t* first, uint32_t* second) {
    *first = 1;
    *second = 2;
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
    reject = false;
    assert(!my_realloc(nullptr, block, 0) && s_appMemory.live == before);
    duk_destroy_heap(ctx);
    assert(!s_appMemory.live && live > 0);
    duk_destroy_heap(svc);
    assert(!live);
}
