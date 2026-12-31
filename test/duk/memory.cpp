// Duktape e callbacks reais. O multi_heap de teste e linear, com falhas
// injetadas e sem reuso de buracos, para forcar o transbordo cedo.
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <string>
#include <vector>
#define CONFIG_SPIRAM 1
#include "duktape.h"
#include "../../main/Kernel/MemoryManager.h"
extern "C" duk_bool_t celer_exec_timeout_check(void*) { return 0; }

constexpr size_t chunk = 32 * 1024;
constexpr unsigned MALLOC_CAP_SPIRAM = 1, MALLOC_CAP_8BIT = 2;
static unsigned blocks, live;
static bool failRegister, failAlloc;
static void* heap_caps_malloc(size_t n, unsigned caps) {
    assert(n == chunk && caps == 3 && blocks < 4);
    if (failAlloc) return nullptr;
    ++blocks;
    return malloc(n);
}
static void heap_caps_free(void* p) { assert(blocks); --blocks; free(p); }
using multi_heap_handle_t = size_t*;
static size_t* multi_heap_register(void* p, size_t) {
    if (failRegister) return nullptr;
    auto* heap = (size_t*)p;
    *heap = 1;
    return heap;
}
static void* multi_heap_malloc(size_t* h, size_t n) {
    size_t words = (n + sizeof(size_t) - 1) / sizeof(size_t);
    if (*h + words + 1 > chunk / sizeof(size_t)) return nullptr;
    size_t* p = h + *h;
    *h += words + 1;
    *p = n;
    return p + 1;
}
static size_t multi_heap_get_allocated_size(size_t*, void* p) { return ((size_t*)p)[-1]; }
static void* multi_heap_realloc(size_t* h, void* p, size_t n) {
    return n <= multi_heap_get_allocated_size(h, p) ? p : nullptr;
}
static void multi_heap_free(size_t*, void* p) { ((size_t*)p)[-1] = 0; }
#include "../../main/Kernel/ServiceArena.h"

namespace DeviceStats {
void noteJsAlloc() { ++live; }
void noteJsFree() { assert(live); --live; }
}
namespace CelerKernel {
void guardStack() {}
void* heapAlloc(void*, size_t n) { return failAlloc ? nullptr : malloc(n); }
void* heapRealloc(void*, void* p, size_t n) { return realloc(p, n); }
void heapFree(void*, void* p) { free(p); }
}
#include "service_alloc.inc"

static unsigned attempts, recovered;
namespace MemoryManager {
Region ram{200000, 32768};
Region psram() { return ram; }
void reclaim(const char*, size_t, unsigned) { ++attempts; }
void result(bool ok) { if (ok) ++recovered; }
}

static bool busy, s_suspended;
static bool s_mux = true;
static std::atomic_flag s_inTick = ATOMIC_FLAG_INIT;
struct TickGuard { ~TickGuard() { s_inTick.clear(); } };
struct SvcGuard { SvcGuard() {} ~SvcGuard() {} };
namespace LauncherUI { bool svcDirty; }
namespace OtaGuard { bool held() { return busy; } }
namespace OtaManager { bool checkBusy() { return false; } }
static std::vector<int> s_installs;
static uint32_t millis() { return 100000; }
static void celer_log_printf(const char*, ...) {}
static duk_context* s_heap;
struct SvcApp {
    unsigned elapsed;
    bool restartable, running = true, thr = true;
    bool stopped = false, needsLoad = false, backoffAt = false;
    MemoryManager::Pause pause{};
    std::string pkg = "app";
    uint32_t idle(uint32_t) const { return elapsed; }
};
static std::vector<SvcApp> s_apps;
static void releaseThread(SvcApp& a) { a.running = a.thr = false; }
static void dropHeap() { duk_destroy_heap(s_heap); s_heap = nullptr; }
#include "service_reclaim.inc"

int main() {
    using namespace MemoryManager;
    Region mem{4000000, 1000000};
    assert(mem.fragmentation() == 75 && !Region{}.fragmentation());
    assert(!strcmp(mem.reason(5000000), "capacidade"));
    assert(!strcmp(mem.reason(2000000), "fragmentacao"));
    assert(!strcmp(mem.reason(1000000), "alinhamento/outro"));
    unsigned calls = 0;
    auto allocate = [&]() -> unsigned* { return ++calls == 2 ? &calls : nullptr; };
    assert(retry("a", 32, 4, allocate) && attempts == 1 && recovered == 1);
    assert(!retry("b", 32, 4, allocate) && calls == 4 && attempts == 2 && recovered == 1);
    assert(retry("c", 32, 4, [&] { return &calls; }) && attempts == 2);

    failRegister = true;
    assert(!s_arena.allocate(16) && !blocks);
    failRegister = false;
    void* buffer = s_arena.allocate(8192 + 64);
    assert(buffer && s_arena.release(buffer) && !blocks);
    auto* p = (char*)serviceResize(nullptr, nullptr, 512);
    assert(p && blocks == 1 && live == 1);
    memset(p, 77, 512);
    failAlloc = true;
    assert(!serviceResize(nullptr, p, 16384) && p[511] == 77);
    failAlloc = false;
    p = (char*)serviceResize(nullptr, p, 16384);
    assert(p && !live && !blocks && p[511] == 77);
    assert(!serviceResize(nullptr, p, 0));
    std::vector<void*> v;
    while (auto* a = s_arena.allocate(4096)) v.push_back(a);
    assert(s_arena.reserved() == 4 * chunk);
    for (auto* a : v) assert(s_arena.release(a));
    assert(!blocks);

    for (unsigned i = 0; i < 30; ++i) {
        s_heap = duk_create_heap(serviceAlloc, serviceResize, serviceFree, nullptr, nullptr);
        assert(s_heap && live);
        assert(!duk_peval_string(s_heap, "var a=[];for(var i=0;i<500;++i)a.push('v'+i);a=null"));
        duk_pop(s_heap);
        s_apps = {{9999,true},{50000,false},{10000,true},{30000,true},{60000,true}};
        s_apps[4].needsLoad = true;
        busy = true;
        assert(!reclaim(65536));
        busy = false;
        assert(!s_inTick.test_and_set() && !reclaim(65536));
        s_inTick.clear();
        assert(!reclaim(32768) && reclaim(65536));
        assert(s_apps[3].pause.active && !s_apps[3].running && s_apps[2].running);
        assert(reclaim(65536) && !reclaim(65536) && s_apps[0].running && s_apps[1].running);
        s_apps = {{10000,true}};
        assert(reclaim(65536) && !s_heap && !blocks && !live && !s_arena.reserved());
    }
    Pause pause{UINT32_MAX - 999, true};
    assert(!pause.due(13999, false) && !pause.due(14000, true) && pause.due(14000, false));
    assert(!pause.resume(14000, {131071, 32768}) && !pause.due(15000, false));
    assert(pause.due(29000, false) && !pause.resume(29000, {131072, 32767}));
    assert(pause.due(44000, false) && pause.resume(44000, {131072, 32768}) && !pause.active);
}
