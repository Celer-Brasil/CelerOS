#pragma once
// Uma task so: pegar o mutex duas vezes seria impasse no aparelho, entao falha.
#include "FreeRTOS.h"
typedef bool* SemaphoreHandle_t;
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return new bool(false); }
inline int xSemaphoreTake(SemaphoreHandle_t m, TickType_t) { if (*m) return 0; *m = true; return pdTRUE; }
inline void xSemaphoreGive(SemaphoreHandle_t m) { *m = false; }
