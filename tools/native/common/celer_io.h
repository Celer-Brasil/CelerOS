#pragma once
#include <stdarg.h>
#include <stdint.h>
#include <stddef.h>

/** CLRN v2 com "CIO1" em +112. Inicio da scratch antes da primeira chamada.
 *  Um arquivo de leitura por modulo, mesma jail de nativeLoadFile. Os
 *  callbacks e o contexto valem somente durante chamadas do proprio modulo.
 *  open substitui o arquivo e devolve tamanho ou -1. read exige faixa exata.
 *  open(NULL) fecha. CelerOS tambem fecha em nativeFree e no fim do app. */
#define CELER_IO_V1 0x314f4943u
typedef struct CelerIO {
    uint32_t magic, size;
    void *ctx;
    int32_t (*open)(void *ctx, const char *path);
    int32_t (*read)(void *ctx, uint32_t offset, void *out, uint32_t length);
    int (*format)(char *out, size_t cap, const char *fmt, va_list args);
    void (*log)(const char *message);
    void (*yieldCPU)(void);
    /** Extensao opcional, testar size antes de usar. Durante nativeScreen
     *  fork inicia um trabalho curto do mesmo modulo no outro nucleo. Retorna
     *  0 quando indisponivel. Dados imutaveis ate join, sem chamadas ao OS.
     *  O loader tambem faz join antes de devolver o quadro ao compositor. */
    int (*forkFrame)(void *ctx, void (*fn)(void*), void *arg);
    void (*joinFrame)(void *ctx);
    /** Extensao opcional de enxame no LP (SWM1). Testar size >= sizeof(CelerIO)
     *  e ponteiros nao nulos. Contrato igual ao de CelerAppFrameSwarm: src/dst
     *  apontam para vetores CelerAgent, copiar sempre, chamar na tarefa dona. */
    uint32_t (*swarmSubmit)(void *ctx, const void *src, unsigned count, unsigned batch);
    int (*swarmTake)(void *ctx, uint32_t ticket, void *dst, unsigned batch);
    void (*swarmStop)(void *ctx);
} CelerIO;
#define CELER_IO_BASE_SIZE offsetof(CelerIO, forkFrame)
#define CELER_IO_SWARM_SIZE offsetof(CelerIO, swarmStop) + sizeof(((CelerIO *)0)->swarmStop)
