// Duktape com o bytecode num CodeLog simulado: TODA funcao sai da RAM.
#include "Kernel/Core/CodeLog.h"
#include <cstdio>
#include <cstring>
static uint32_t F[256 * 1024];
static celer::CodeLog L;
extern "C" {
uintptr_t celer_code_lo = 0, celer_code_len = 0;
const uint32_t* celer_code_store(void*, const void* ins, size_t stride, size_t n) {
    if (!L.ready()) {
        memset(F, 0xFF, sizeof F);
        L.attach(F, sizeof F / 4, {[](uint32_t o, const uint32_t* d, uint32_t k) {
                                       for (uint32_t i = 0; i < k; i++) F[o + i] &= d[i];
                                       return true;
                                   },
                                   [] { memset(F, 0xFF, sizeof F); return true; }});
        L.begin(1, 1);
        celer_code_lo = (uintptr_t)F;
        celer_code_len = sizeof F;
    }
    const uint32_t* p = L.store(ins, stride, n);
    if (!p) puts("ERRO: funcao fora do log");
    return p;
}
}
