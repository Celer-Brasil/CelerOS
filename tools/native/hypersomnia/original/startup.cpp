// Somente bancada. Separa a abertura sem alterar o modulo de jogo.
#include "view.cpp"
extern "C" __attribute__((aligned(4))) uint32_t core_startup(void *scratch, int cmd, uintptr_t arg) {
    auto &io = ext.io;
    if (cmd == -33)
        return !ready && configure(arg) && loadAssets(io);
    if (cmd == -34) {
        if (ready)
            return 0;
        ready = ext.call(io.ctx, 1, &storage->data.level) != 0;
        return ready;
    }
    if (cmd == -35 && ready) {
        state = {};
        state.result = Result::Playing;
        return ext.call(io.ctx, stepCommand, &state);
    }
    if (cmd == -36 && ready) {
        for (unsigned i = 0; i < state.actors; ++i) {
            const auto &a = state.actor[i];
            if (a.hp > 0 && !equip(io, i, a.weapon, a.team, a.offhand))
                return 0;
        }
        return state.actors;
    }
    return core_hyper(scratch, cmd, arg);
}
