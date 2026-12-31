// Adaptador do ensaio de 32 bits. A arena e os callbacks sao os do firmware,
// com o TLSF do IDF no lugar de multi_heap e um pool unico como PSRAM.
#include "duktape.h"
#include "tlsf.h"

static tlsf_t psram;
constexpr unsigned MALLOC_CAP_SPIRAM = 1, MALLOC_CAP_8BIT = 2;
static void* heap_caps_malloc(size_t n, unsigned) { return tlsf_malloc(psram, n); }
static void heap_caps_free(void* p) { tlsf_free(psram, p); }
using multi_heap_handle_t = tlsf_t;
static tlsf_t multi_heap_register(void* p, size_t n) { return tlsf_create_with_pool(p, n, n); }
static size_t multi_heap_get_allocated_size(tlsf_t, void* p) { return tlsf_block_size(p); }
#define multi_heap_malloc tlsf_malloc
#define multi_heap_free tlsf_free
#define multi_heap_realloc tlsf_realloc
#include "ServiceArena.h"

namespace DeviceStats {
void noteJsAlloc() {}
void noteJsFree() {}
}
namespace CelerKernel {
void* heapAlloc(void* pool, size_t n) { return tlsf_malloc(pool, n); }
void* heapRealloc(void* pool, void* p, size_t n) { return tlsf_realloc(pool, p, n); }
void heapFree(void* pool, void* p) { tlsf_free(pool, p); }
}
#include "service_alloc.inc"

extern "C" duk_context* openService(tlsf_t pool) {
    assert(!s_arena.reserved());
    psram = pool;
    return duk_create_heap(serviceAlloc, serviceResize, serviceFree, pool, nullptr);
}
