// Bancada. Usa a camera de espectador sem mover personagens no Cosmos.
#include "view.cpp"
extern "C" __attribute__((aligned(4))) uint32_t core_water(void *scratch, int cmd, uintptr_t arg) {
    static unsigned tank;
    if (cmd == -62) {
        unsigned small = 0, big = 0;
        for (unsigned i = 0; i < sparks::used; ++i) {
            const auto &p = sparks::dots[i];
            const unsigned clip = sparks::patterns[p.pattern].clip;
            small += clip > 0 && clip <= 4;
            big += clip == 5 || clip == 6;
        }
        return (big << 16) | small;
    }
    if (cmd == -61) {
        tank = arg;
        return state.water.count;
    }
    if (cmd != -2 || !ready || inFlight || state.actors != 1)
        return core_hyper(scratch, cmd, arg);
    auto saved = state.camera;
    auto &target = state.actor[1];
    state.camera.index = 1;
    state.camera.hideDetails = true;
    target.x = tank == 2 ? 5064 : 3328;
    target.y = tank == 2 ? 3712 : tank ? 2528 : 544;
    __builtin_memcpy(target.name, tank == 2 ? "CYBERAQUA" : tank ? "LAB - SUL" : "LAB NORTE", 10);
    auto result = core_hyper(scratch, cmd, arg);
    state.camera = saved;
    return result;
}
