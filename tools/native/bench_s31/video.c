// Prova na placa: confere o resultado real no framebuffer, incluindo
// as bordas e a vizinhanca de cada transferencia. Sem ROM ou JS por pixel.
#include "../common/celer_screen.h"
#include "../runtime.c"

static uint16_t pattern(unsigned x, unsigned y) {
    return (uint16_t)(x * 173 + y * 131);
}

uint32_t core_video(void* scratch, int32_t cmd, int32_t arg) {
    CelerScreen* screen = (CelerScreen*)(uintptr_t)(uint32_t)arg;
    CelerVideo* v = celer_video(screen);
    if (!v || !cmd) return v ? v->caps : 0;
    if (screen->w < 640 || screen->h < 480) return 0;
    uint16_t* src = scratch;
    CelerVideoOp op = {cmd, 64, 16, 256, 224, 0, 256, 256, 224, 0xb72a};
    for (unsigned y = 0; y < 224; y++)
        for (unsigned x = 0; x < 256; x++) src[y * 256 + x] = pattern(x, y);
    uint16_t* dst = screen->px + op.y * screen->stride + op.x;
    dst[-1] = 0x3421;
    dst[op.w] = 0x1568;
    uint32_t start = ccount();
    if (!v->submit(v->ctx, &op)) return 0;
    uint32_t elapsed = ccount() - start;
    if (dst[-1] != 0x3421 || dst[op.w] != 0x1568) return 1;
    for (unsigned y = 0; y < op.h; y++) {
        for (unsigned x = 0; x < op.w; x++) {
            uint16_t expected = cmd == CELER_VIDEO_FILL ? op.color : pattern(x, y);
            if (dst[x] != expected) return 2;
        }
        dst += screen->stride;
    }
    // A origem invalida precisa ser recusada antes de chegar ao driver.
    op.op = CELER_VIDEO_COPY;
    op.srcOffset = 0xffffffc0u;
    if (v->submit(v->ctx, &op)) return 3;
    celer_video_rows(screen, 16, 1);
    return elapsed;
}
