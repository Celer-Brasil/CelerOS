#pragma once
/**
 * @file CodeCache.h
 * @brief Bytecode dos apps JS na sobra do slot OTA em execucao (placas sem PSRAM).
 */
#include <stddef.h>
#include "sdkconfig.h"

namespace CodeCache {
#if CONFIG_CELEROS_JS_CODE_FLASH
// Chamar antes de criar o heap do app em foreground.
void beginApp(const char* src, size_t len);
// Chamar antes de criar o heap do svchost (sem thread de servico viva).
void beginServices();
#else
inline void beginApp(const char*, size_t) {}
inline void beginServices() {}
#endif
}
