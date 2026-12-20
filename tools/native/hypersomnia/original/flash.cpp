// Bancada. Reapresenta o mesmo passo com e sem a composicao de luzes.
#include "view.cpp"
extern "C" __attribute__((aligned(4))) uint32_t core_flash(void *scratch, int cmd, uintptr_t arg) {
    static bool hide;
    if (cmd == -62) {
        hide = arg != 0;
        return state.lights.count ? state.lights.data[0].radius : 0;
    }
    if (cmd != -2 || !hide)
        return core_hyper(scratch, cmd, arg);
    const auto count = state.lights.count;
    state.lights.count = 0;
    const auto result = core_hyper(scratch, cmd, arg);
    state.lights.count = count;
    return result;
}
