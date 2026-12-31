// Experimento de host, fora do CI. Ver Documentation/Estudo_Memoria.pt-BR.md.
// Dois heaps logicos Duktape usam o TLSF do IDF, como no perfil com PSRAM.
// Carga sintetica. Nao simula a MMU nem a politica de fallback para SRAM.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "duktape.h"
#include "tlsf.h"

_Static_assert(sizeof(void *) == 4, "Compile com -m32 para usar o TLSF do IDF");
enum { KiB = 1024, capacity = 5120 * KiB, count = 7, serviceBudget = 256 * KiB };
enum { page = 64 * KiB, scratchBytes = 894 * KiB, pages = (scratchBytes + page - 1) / page };
enum Mode { Warm, Mixed, Collect, Trim, Isolated, Stop, Dynamic };
static const char *const names[] = {"pre-carga", "intercalado", "gc", "descarte", "isolado", "parada", "dinamico"};
duk_context *openService(tlsf_t pool);

duk_bool_t celer_exec_timeout_check(void *udata) { (void)udata; return 0; }

static void *allocJs(void *pool, duk_size_t n) { return tlsf_malloc(pool, n); }
static void *resizeJs(void *pool, void *p, duk_size_t n) { return tlsf_realloc(pool, p, n); }
static void freeJs(void *pool, void *p) { if (p) tlsf_free(pool, p); }

static duk_context *openJs(tlsf_t pool) {
    duk_context *ctx = duk_create_heap(allocJs, resizeJs, freeJs, pool, NULL);
    assert(ctx);
    return ctx;
}

struct Snapshot { size_t total, largest, blocks; };

static bool measure(void *ptr, size_t bytes, int used, void *data) {
    (void)ptr;
    struct Snapshot *s = data;
    if (!used) {
        s->total += bytes;
        if (s->largest < bytes) s->largest = bytes;
        ++s->blocks;
    }
    return true;
}

static struct Snapshot snapshot(tlsf_t pool) {
    assert(tlsf_check(pool) == 0 && tlsf_check_pool(tlsf_get_pool(pool)) == 0);
    struct Snapshot s = {0};
    tlsf_walk_pool(tlsf_get_pool(pool), measure, &s);
    s.largest = tlsf_fit_size(pool, s.largest);
    return s;
}

static void run(enum Mode mode, size_t spriteKiB) {
    void *mem = aligned_alloc(page, capacity);
    assert(mem);
    tlsf_t pool = tlsf_create_with_pool(mem, capacity, capacity);
    assert(pool);
    const struct Snapshot initial = snapshot(pool);
    void *storage = NULL;
    tlsf_t background = pool;
    if (mode == Isolated) {
        storage = tlsf_malloc(pool, serviceBudget);
        assert(storage);
        background = tlsf_create_with_pool(storage, serviceBudget, serviceBudget);
        assert(background);
    }
    duk_context *svc = mode == Dynamic ? openService(pool) : openJs(background);
    assert(svc);
    if (mode == Warm)
        for (int i = 0; i < count; ++i) duk_push_fixed_buffer(svc, 8 * KiB);

    // App A termina. As referencias do servico sobrevivem a troca.
    duk_context *a = openJs(pool);
    void *sprites[count];
    for (int i = 0; i < count; ++i) {
        sprites[i] = tlsf_memalign(pool, 64, spriteKiB * KiB);
        assert(sprites[i]);
        if (mode != Warm) duk_push_fixed_buffer(svc, 8 * KiB);
    }
    for (int i = 0; i < count; ++i) tlsf_free(pool, sprites[i]);
    duk_destroy_heap(a);
    if (mode == Trim) duk_set_top(svc, 0);
    if (mode == Trim || mode == Collect) duk_gc(svc, 0);
    if (mode == Stop) {
        duk_destroy_heap(svc);
        svc = NULL;
    }

    // App B. Dois pedidos simultaneos, imagem aproximada e scratch de 894 KiB.
    duk_context *b = openJs(pool);
    const struct Snapshot before = snapshot(pool);
    void *image = tlsf_memalign(pool, 64, 947200);
    const struct Snapshot after = snapshot(pool);
    void *scratch = image ? tlsf_memalign(pool, 64, scratchBytes) : NULL;
    const char *result = !image ? "falha-imagem" : !scratch ? "falha-scratch" : "ok";
    if (scratch) tlsf_free(pool, scratch);

    // Segunda tentativa com a imagem viva. Mede apenas a reserva das paginas.
    void *parts[pages];
    int n = -1;  // imagem recusada, sem teste de paginas
    if (image) {
        n = 0;
        while (n < pages && (parts[n] = tlsf_memalign(pool, page, page))) ++n;
        for (int j = 0; j < n; ++j) tlsf_free(pool, parts[j]);
        tlsf_free(pool, image);
    }
    const struct Snapshot restored = snapshot(pool);
    assert(restored.total == before.total && restored.largest == before.largest &&
           restored.blocks == before.blocks);

    // Pedido independente, proximo da capacidade. Mostra o custo de isolar.
    void *big = tlsf_memalign(pool, 64, 4800 * KiB);
    printf("%3zu %-12s %8zu %8zu %5zu %8zu %8zu %-13s %3d %s\n", spriteKiB, names[mode],
           before.total, before.largest, before.blocks, after.total, after.largest,
           result, n, big ? "ok" : "falha");
    if (big) tlsf_free(pool, big);
    duk_destroy_heap(b);
    if (svc) duk_destroy_heap(svc);
    if (storage) {
        assert(snapshot(background).blocks == 1);
        tlsf_destroy(background);
        tlsf_free(pool, storage);
    }
    const struct Snapshot end = snapshot(pool);
    assert(end.total == initial.total && end.blocks == 1);
    tlsf_destroy(pool);
    free(mem);
}

int main(void) {
    printf("KiB modo            livre    maior blocos  livre+I  maior+I resultado     pag 4800K\n");
    for (size_t size = 256; size <= 640; size += 64)
        for (enum Mode mode = Warm; mode <= Dynamic; ++mode)
            run(mode, size);
    return 0;
}
