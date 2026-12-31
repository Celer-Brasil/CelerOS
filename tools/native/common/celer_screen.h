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
    int32_t flags;   /**< Bit 0: painel direto. Bit 1: repintar tudo. Bit 2: VID1. */
    void (*put)(void* ctx, int32_t y, const uint16_t* src);
    void* putCtx;
} CelerScreen;

/** Extensao opcional --video (VID1 em +116 do CLRN v2). Mantem o
 *  CelerScreen original. Com o bit 2 ativo, put e nulo e putCtx aponta
 *  para esta tabela, valida somente ate o retorno de nativeScreen. */
#define CELER_VIDEO_V1 0x31444956u
#define CELER_SCREEN_VIDEO 4
/** SWP1 em +120 pede troca de buffers. O core repinta todo o retangulo
 *  salvo com RETAINED (contem a cena de duas chamadas atras).
 *  A moldura JS vem do canvas do app. Sem o bit de resposta SWAP,
 *  o alvo continua sendo o do contrato VID1. */
#define CELER_SWAP_V1 0x31505753u
#define CELER_SCREEN_SWAP 8
#define CELER_SCREEN_RETAINED 16
/** Pedido de saida opcional do core SWP1. O painel pode concluir a troca
 *  durante a simulacao seguinte. Novo acesso ao back buffer aguarda GDMA.
 *  Firmwares anteriores continuam sincronizando na saida de nativeScreen. */
#define CELER_SCREEN_PIPELINE 32
#define CELER_VIDEO_FILL  1u
#define CELER_VIDEO_COPY  2u
#define CELER_VIDEO_SCALE2 4u

/** Coordenadas relativas ao alvo e dimensoes em pixels. Origem RGB565
 *  swap na scratch do modulo. srcOffset em bytes, srcStride em pixels.
 *  COPY exige tamanhos iguais. SCALE2 amplia exatamente 2x nos dois eixos.
 *  FILL ignora a origem e usa a palavra RGB565 ja na ordem do vidro. */
typedef struct CelerVideoOp {
    uint32_t op;
    uint16_t x, y, w, h;
    uint32_t srcOffset;
    uint16_t srcStride, srcW, srcH, color;
} CelerVideoOp;

typedef struct CelerVideo {
    uint32_t size, caps; /**< OR das operacoes disponiveis neste alvo. */
    void* ctx;
    /** Bloqueante, somente na tarefa dona e sem fork pendente.
     *  Zero pede fallback pela CPU, inclusive por alinhamento ou tamanho. */
    int (*submit)(void* ctx, const CelerVideoOp* op);
    uint32_t firstRow, rowCount; /**< Faixa escrita pela CPU. Padrao: tudo. */
} CelerVideo;

/** Sufixo opcional de VID1. A area interna permanece ate nativeFree.
 *  Pedir uma vez na tarefa dona antes do fork. Zero pede fallback. */
typedef struct CelerVideoExt {
    CelerVideo base;
    uint32_t scratchSize;
    void* (*work)(void* ctx, uint32_t bytes);
} CelerVideoExt;

static inline CelerVideo* celer_video(const CelerScreen* screen) {
    if (!screen || !(screen->flags & CELER_SCREEN_VIDEO) || screen->put) return 0;
    CelerVideo* v = (CelerVideo*)screen->putCtx;
    return v && v->size >= sizeof(CelerVideo) ? v : 0;
}

static inline CelerVideoExt* celer_video_ext(const CelerScreen* screen) {
    CelerVideo* v = celer_video(screen);
    return v && v->size >= sizeof(CelerVideoExt) ? (CelerVideoExt*)v : 0;
}

/** Declarar uma vez ao terminar. count=0 se nao houve escritas por CPU. */
static inline void celer_video_rows(const CelerScreen* screen, uint32_t first, uint32_t count) {
    CelerVideo* v = celer_video(screen);
    if (v) {
        v->firstRow = first;
        v->rowCount = count;
    }
}
