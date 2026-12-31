#pragma once

#include <multi_heap.h>
#include <esp_heap_caps.h>
#include <stdint.h>
#include <string.h>

namespace AppServices {

/// Blocos privados do svchost, serializados pelo SvcGuard. Nunca publicar
/// sub-blocos no heap_caps. O ultimo free devolve a arena inteira ao IDF.
class ServiceArena {
    static constexpr size_t chunk = 32 * 1024;
    // Inclui buffers JS de 8 KiB com o cabecalho do Duktape. Acima
    // disso uma unica alocacao ja ocuparia quase metade da arena.
    static constexpr size_t maxRequest = 12 * 1024;
    struct Slot {
        void* base = nullptr;
        multi_heap_handle_t heap = nullptr;
        uint32_t live = 0;
    } slots[4];

    Slot* owner(void* p) {
        for (auto& s : slots)
            if (s.base && uintptr_t(p) - uintptr_t(s.base) < chunk) return &s;
        return nullptr;
    }

    static void discard(Slot& s) {
        heap_caps_free(s.base);
        s = {};
    }

public:
    // Pedidos grandes e transbordo seguem o caminho normal do kernel.
    void* allocate(size_t n) {
        if (!n || n > maxRequest) return nullptr;
        Slot* empty = nullptr;
        for (auto& s : slots) {
            if (!s.heap) { if (!empty) empty = &s; continue; }
            if (void* p = multi_heap_malloc(s.heap, n)) { ++s.live; return p; }
        }
        if (!empty) return nullptr;
        Slot& s = *empty;
        s.base = heap_caps_malloc(chunk, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!s.base) return nullptr;
        s.heap = multi_heap_register(s.base, chunk);
        void* p = s.heap ? multi_heap_malloc(s.heap, n) : nullptr;
        if (p) ++s.live;
        else discard(s);
        return p;
    }

    bool release(void* p) {
        Slot* s = owner(p);
        if (!s) return false;
        multi_heap_free(s->heap, p);
        if (!--s->live) discard(*s);
        return true;
    }

    size_t size(void* p) {
        Slot* s = owner(p);
        return s ? multi_heap_get_allocated_size(s->heap, p) : 0;
    }

    void* resize(void* p, size_t n) {
        Slot* s = owner(p);
        return s && n <= maxRequest ? multi_heap_realloc(s->heap, p, n) : nullptr;
    }

    size_t reserved() const {
        size_t bytes = 0;
        for (auto& s : slots) if (s.heap) bytes += chunk;
        return bytes;
    }
};
}  // namespace AppServices
