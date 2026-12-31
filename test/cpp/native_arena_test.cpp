// Host regression for the freestanding CLRN allocator. Keep libc available
// for the host test and sanitizers, as for C3D's second physics worker.
#include <cassert>
#include <cstdint>
#define malloc arena_malloc
#define free arena_free
#define calloc arena_calloc
#define memcpy arena_memcpy
#define memmove arena_memmove
#define memcmp arena_memcmp
#define memset arena_memset
#include "../../tools/native/runtime.c"

int main() {
    alignas(16) static uint8_t pool[1024 * 1024];
    nes_arena_use(pool, sizeof pool);
    void* blocks[6144];
    for (auto& p : blocks) {
        p = arena_malloc(104);
        assert(p);
    }
    // Loading new objects must not scan thousands of occupied blocks.
    assert(!g_blocks);
    arena_free(blocks[6100]);
    arena_free(blocks[0]);
    arena_free(blocks[3000]);
    // The highest-address suitable block wins regardless of free order.
    assert(arena_malloc(104) == blocks[6100]);
    assert(arena_malloc(104) == blocks[3000]);
    assert(arena_malloc(104) == blocks[0]);
    assert(!g_blocks);
    auto* large = arena_malloc(256);
    assert(large);
    arena_free(large);
    arena_free(blocks[6100]);
    auto* larger = arena_malloc(512);
    assert(larger && larger != large);
    assert(arena_malloc(128) == large);
    assert(arena_malloc(64) == blocks[6100]);
    assert(!arena_malloc(sizeof pool));
    arena_free(nullptr);
    arena_free(large);
    nes_arena_reset();
    assert(!g_blocks && arena_malloc(104) == blocks[0]);
    nes_arena_use(pool, sizeof(Block) + 8);
    assert(arena_malloc(8));
    assert(!arena_malloc(1));
}
