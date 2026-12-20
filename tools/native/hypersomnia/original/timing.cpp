// Teste de bancada. O mesmo modulo de video entrega os estados do servico real.
// O resumo serve apenas para comparar as duas execucoes no mesmo aparelho.
#include "view.cpp"
extern "C" __attribute__((aligned(4))) uint32_t core_timing(void *scratch, int cmd, uintptr_t arg) {
#ifdef __riscv
    if (cmd == -61) {
        // Amostra entre blocos, fora do tempo medido e sem alterar o jogo.
        uint32_t hart;
        asm volatile("csrr %0, mhartid" : "=r"(hart));
        return hart;
    }
#endif
    if (cmd != -21)
        return core_hyper(scratch, cmd, arg);
    if (!ready || inFlight)
        return 0;
    auto *data = reinterpret_cast<const uint8_t *>(&state);
    uint32_t sum = arg;
    // Mantenha a mesma base para comparar com o firmware anterior ao historico.
    for (unsigned i = 0; i < sizeof(gait::Snapshot); ++i)
        sum = (sum ^ data[i]) * 16777619u;
    return sum;
}
