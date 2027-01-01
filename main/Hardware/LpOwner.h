#pragma once
#include "sdkconfig.h"

/** Os dois programas ocupam a mesma RTC. Quem perder a disputa roda no HP. */
namespace LpOwner {
#if CONFIG_CELEROS_LP_MIX && CONFIG_CELEROS_LP_GAME
inline unsigned taken;
inline bool claim() { return !__atomic_exchange_n(&taken, 1u, __ATOMIC_ACQUIRE); }
inline void release() { __atomic_store_n(&taken, 0u, __ATOMIC_RELEASE); }
#else
inline bool claim() { return true; }
inline void release() {}
#endif
}
