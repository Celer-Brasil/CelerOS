// TU unico do core SNES (host g++ e blob). Base: LakeSnes (MIT).
#if defined(__riscv)
// O interpretador precisa caber no cache de instrucoes de 16 KB do S31.
#pragma GCC push_options
#pragma GCC optimize ("O2", "no-inline-functions", "no-inline-small-functions")
#endif
#include "core/snes.c"
#include "core/cpu.c"
#include "core/apu.c"
#include "core/spc.c"
#include "core/dsp.c"
#if defined(__riscv)
#pragma GCC pop_options
#endif
#include "core/dma.c"
#include "core/ppu.c"
#include "core/cart.c"
#include "core/input.c"
#include "core/statehandler.c"
#include "core/snes_other.c"
