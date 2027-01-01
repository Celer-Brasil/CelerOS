#pragma GCC optimize("O3")
#include "../../../tools/native/common/celer_swarm.h"

uint32_t game_request, game_done, game_src, game_dst, game_count, game_batch;
// Manter o laco de vizinhanca na RAM local evita atravessar o barramento
// para cada par. A entrada e a saida do HP sao areas privadas do firmware.
static CelerAgent agents[CELER_SWARM_MAX];
static CelerSwarmGrid grid;

int main(void) {
    uint32_t last = 0;
    for (;;) {
        uint32_t id = __atomic_load_n(&game_request, __ATOMIC_ACQUIRE);
        if (id == last) continue;
        unsigned n = game_count, batch = game_batch;
        const CelerAgent *src = (const CelerAgent *)(uintptr_t)game_src;
        __builtin_memcpy(agents, src, n * sizeof(*src));
        celerSwarmIndex(&grid, agents, n);
        celerSwarmRange(&grid, agents, 0, batch, (CelerAgent *)(uintptr_t)game_dst);
        __atomic_store_n(&game_done, id, __ATOMIC_RELEASE);
        last = id;
    }
}
