#include "sdkconfig.h"
#include "MixBlock.h"

MixBlock mix_block;
#if CONFIG_ULP_COPROC_TYPE_LP_CORE && !CONFIG_ULP_LP_CORE_MEMPROT
uint32_t mix_dest;
#endif

// Um unico produtor (celermusic) e consumidor. O HP nao recicla o bloco
// ate receber done, mesmo se ja precisou sintetizar a copia local.
int main(void) {
    uint32_t previous = 0;
    for (;;) {
#if CONFIG_ULP_COPROC_TYPE_RISCV
        // ULP do S3: somente SRAM RTC, sem cache ou reordenacao de
        // hardware. Barreira do compilador sem emitir FENCE no ULP.
        uint32_t seq = __atomic_load_n(&mix_block.request, __ATOMIC_RELAXED);
        __atomic_signal_fence(__ATOMIC_ACQUIRE);
#else
        uint32_t seq = __atomic_load_n(&mix_block.request, __ATOMIC_ACQUIRE);
#endif
        if (seq == previous) continue;
#if CONFIG_ULP_COPROC_TYPE_LP_CORE && !CONFIG_ULP_LP_CORE_MEMPROT
        mixRenderTo(&mix_block, (uint32_t*)(uintptr_t)mix_dest);
#else
        mixRender(&mix_block);
#endif
#if CONFIG_ULP_COPROC_TYPE_RISCV
        __atomic_signal_fence(__ATOMIC_RELEASE);
        __atomic_store_n(&mix_block.done, seq, __ATOMIC_RELAXED);
#else
        __atomic_store_n(&mix_block.done, seq, __ATOMIC_RELEASE);
#endif
        previous = seq;
    }
}
