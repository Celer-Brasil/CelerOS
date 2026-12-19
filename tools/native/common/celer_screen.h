#pragma once
/**
 * @file celer_screen.h
 * @brief Terceiro argumento da entrada System.nativeScreen (API 60).
 *
 * Valido somente durante a chamada. RGB565 com bytes trocados. Escolha
 * uma via por quadro: entregue linhas inteiras a put, se disponivel, ou
 * escreva em px[y * stride + x]. O firmware copia a linha antes de voltar.
 */
#include <stdint.h>

typedef struct CelerScreen {
    uint16_t* px;
    int32_t stride;  /**< Distancia entre linhas, em pixels. */
    int32_t w;
    int32_t h;
    int32_t arg;     /**< a1 do JS. */
    int32_t flags;   /**< Bit 0: painel direto. Bit 1: repintar tudo. */
    void (*put)(void* ctx, int32_t y, const uint16_t* src);
    void* putCtx;
} CelerScreen;
