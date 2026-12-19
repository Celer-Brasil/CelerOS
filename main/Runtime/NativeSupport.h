#pragma once
#include "sdkconfig.h"
#include "esp_idf_version.h"

// O IDF 6.1.1 passou a proteger o heap da PSRAM no RISC-V. XIP libera
// somente a secao de instrucoes do firmware. Saltar para um blob no heap
// gera Instruction access fault. Preservar o PMP e omitir a API nesse caso.
#if CONFIG_CELEROS_JS_NATIVE && !(CONFIG_IDF_TARGET_ARCH_RISCV && \
    CONFIG_ESP_SYSTEM_MEMPROT_PMP && CONFIG_SPIRAM_PRE_CONFIGURE_MEMORY_PROTECTION && \
    ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 1, 1))
#define CELEROS_NATIVE_AVAILABLE 1
#else
#define CELEROS_NATIVE_AVAILABLE 0
#endif
