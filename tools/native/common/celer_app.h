#pragma once
#include <stdint.h>

// APP1: uma chamada curta por quadro, no executor do aplicativo. O sistema
// conserva o framebuffer RGB565 (MSB primeiro) e faz o present ao retornar.
// Nenhum ponteiro emprestado pelo sistema pode sobreviver a uma chamada.
#define CELER_APP_V1 0x31505041u
struct CelerAppFrame {
    uint32_t abi, bytes, nowMs, deltaMs;
    uint16_t *pixels;
    int32_t width, height, stride, touchX, touchY; // sem toque: -1,-1
    // Saida: retangulo semiaberto, vazio se nao houve desenho.
    int32_t left, top, right, bottom;
    // Um registro persistente por packageName. NUL final obrigatorio.
    char storage[512];
    uint32_t save;
    void (*log)(const char *);
    int64_t (*micros)();
};
// Retorno 0: continuar, 1: sair, demais valores: falha do aplicativo.
using CelerAppTick = uint32_t (*)(CelerAppFrame *);

// Sufixo opcional de APP1 para modulos com JOB1 em +124. Testar bytes e
// os dois callbacks antes de usar. A tarefa recebe dados do modulo, sem
// acesso ao OS. Aguardar o termino antes de reutilizar os dados ou sair.
// forkFrame retorna zero se indisponivel. Nesse caso executar localmente.
#define CELER_APP_JOBS_V1 0x31424f4au
struct CelerAppFrameJobs {
    CelerAppFrame base;
    void *ctx;
    int (*forkFrame)(void *ctx, void (*fn)(void *), void *arg);
    void (*joinFrame)(void *ctx);
};

// Optional extension. Check base.bytes, assetAbi and loadAsset. A read
// addresses the app's assets.bin followed by assets1.bin at 128 KiB.
// The ROM CRC32 (little endian, initial value zero) must match. The result
// is borrowed until the next read or the end of this tick, whichever comes
// first. Only the task calling the APP1 entry point may request a block.
#define CELER_APP_ASSETS_V1 0x31545341u
struct CelerAppFrameAssets {
    CelerAppFrameJobs jobs;
    uint32_t assetAbi;
    void *assetCtx;
    const uint8_t *(*loadAsset)(void *ctx, uint32_t offset, uint32_t length, uint32_t crc);
};

// Optional suffix after AST1. Modules check base.bytes and touchAbi before
// setting requestTouches to CELER_APP_TOUCH_V1. The request takes effect on
// the following tick. Without it any second contact keeps exiting the app.
// The oldest visible contact is first. Track by id, not by array position.
#define CELER_APP_TOUCH_V1 0x31484354u
struct CelerAppPoint {
    uint16_t x, y, id, size;
};
struct CelerAppFrameTouches {
    CelerAppFrameAssets assets;
    uint32_t touchAbi, requestTouches, touchCount;
    CelerAppPoint touches[5];
};

// Optional APP1 audio suffix. Call only from the tick owner. The read-only
// bank is borrowed for this tick. PCM is signed mono at 11025 Hz, copied
// immediately. Return queued milliseconds, or -1 on failure. A zero count
// queries the queue. A null pointer with count -1 stops the device.
#define CELER_APP_AUDIO_V1 0x31445541u
struct CelerAppFrameAudio {
    CelerAppFrameTouches touch;
    uint32_t audioAbi;
    void *audioCtx;
    const uint8_t *(*soundBank)(void *, uint32_t bytes, uint32_t crc);
    int (*pcm)(void *, const int16_t *, int count);
};

// Optional APP1 video suffix after AUD1. Enables zero-copy direct double-buffered
// presentation on RGB panels, asynchronous VSYNC pipelining, and internal HP SRAM
// scratch for scanline buffers. Call only from the tick owner while no job runs.
#define CELER_APP_VIDEO_V1 0x31444956u
#define CELER_APP_VIDEO_DIRECT   1u
#define CELER_APP_VIDEO_RETAINED 2u
#define CELER_APP_VIDEO_SWAP     4u
#define CELER_APP_VIDEO_PIPELINE 8u
struct CelerAppFrameVideo {
    CelerAppFrameAudio audio;
    uint32_t videoAbi;
    uint32_t videoFlags; // output flags set by the app (SWAP | PIPELINE)
    void *videoCtx;
    uint16_t *(*acquireFb)(void *ctx, int32_t *stride, uint32_t *flags);
    void *(*videoWork)(void *ctx, uint32_t bytes);
};

// SWM1: extensao opcional apos o video. Verificar base.bytes e swarmAbi.
// O envio copia count agentes e devolve um ticket ou zero (usar o HP).
// take nao espera. Copia os primeiros batch resultados se o ticket acabou.
// O envio seguinte descarta um resultado anterior ja pronto. Nenhum
// ponteiro do app e guardado. Usar apenas na tarefa dona do quadro.
#include "celer_swarm.h"
#define CELER_APP_SWARM_V1 0x314d5753u
struct CelerAppFrameSwarm {
    CelerAppFrameVideo video;
    uint32_t swarmAbi;
    void *swarmCtx;
    uint32_t (*submit)(void *, const CelerAgent *, unsigned count, unsigned batch);
    int (*take)(void *, uint32_t ticket, CelerAgent *, unsigned batch);
    void (*stop)(void *);
};

// TRF1, opcional após SWM1. Destino é o framebuffer obtido por acquireFb
// neste tick. Coordenadas absolutas. srcOffset é relativo à base fornecida,
// que deve estar na imagem ou BSS contígua do app. Transferência síncrona,
// só na tarefa dona, sem job pendente. Zero pede fallback pela CPU.
#define CELER_APP_TRANSFERS_V1 0x31465254u
struct CelerVideoOp;
struct CelerAppFrameTransfers {
    CelerAppFrameSwarm swarm;
    uint32_t transferAbi, caps;
    int (*transfer)(void* videoCtx, const CelerVideoOp* op, const void* base, uint32_t bytes);
};

// INP1 opcional, depois de TRF1. Apenas com a permissao "input".
// Verifique base.bytes e inputAbi, escreva requestInput = CELER_APP_INPUT_V1.
// A partir do proximo tick, leia as teclas HID em ordem e o estado atual
// do gamepad (seq zero se ainda nao houve report). O mouse ja entra por toque.
#define CELER_APP_INPUT_V1 0x31504e49u
struct CelerAppKey {
    uint8_t usage, mods, down, reserved;
};
struct CelerAppPad {
    uint32_t seq, buttons;
    uint8_t dpad;
    int8_t lx, ly, rx, ry;
    uint8_t reserved[3];
};
struct CelerAppFrameInput {
    CelerAppFrameTransfers transfers;
    uint32_t inputAbi, requestInput, keyCount;
    CelerAppKey keys[16];
    CelerAppPad pad;
};
