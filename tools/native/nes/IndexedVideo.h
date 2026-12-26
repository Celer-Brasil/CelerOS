#pragma once

#include <new>
#include "../common/celer_io.h"
#include "../common/emu_screen.h"

namespace nes {

/** A PPU reutiliza a linha a cada chamada. Guarda os indices de cor em
 *  dois lotes alternados no framebuffer ocioso. As oito paletas RGB565
 *  sao constantes enquanto roda o quadro. So um consumidor usa o compositor.
 *  O produtor continua a emulacao sem acessar o lote em processamento. */
class IndexedVideo {
    struct Batch {
        emu::ScreenComposer* screen;
        uint8_t* history;
        unsigned count;
        struct Row {
            int y, emphasis;
            const uint16_t* palette;
            uint8_t pixels[256];
        } rows[40];
    };
    Batch* fill;
    Batch* buffers;
    CelerIO* io;
    bool pending;
    unsigned sent;

    static void draw(void* arg) {
        auto* batch = static_cast<Batch*>(arg);
        for (unsigned i = 0; i < batch->count; ++i) {
            const auto& r = batch->rows[i];
            batch->screen->rowIndexed256(r.y, r.pixels, r.palette, r.emphasis, batch->history);
        }
    }
    void join() {
        if (pending) io->joinFrame(io->ctx);
        pending = false;
    }

public:
    static constexpr size_t bytes = 2 * sizeof(Batch) + 256 * 240;
    void begin(emu::ScreenComposer& screen, CelerIO* callbacks, void* mem) {
        buffers = fill = ::new (mem) Batch[2];
        io = callbacks;
        sent = 0;
        pending = false;
        for (int i = 0; i < 2; ++i) {
            buffers[i].screen = &screen;
            buffers[i].history = static_cast<uint8_t*>(mem) + 2 * sizeof(Batch);
            buffers[i].count = 0;
        }
    }
    void row(int y, const uint8_t* src, const uint16_t* palette, int emphasis) {
        auto& r = fill->rows[fill->count++];
        r.y = y;
        r.emphasis = emphasis;
        r.palette = palette;
        memcpy(r.pixels, src, sizeof(r.pixels));
        if (fill->count < sizeof(fill->rows) / sizeof(r)) return;
        join();
        pending = io && io->forkFrame && io->joinFrame && io->forkFrame(io->ctx, draw, fill);
        if (pending) {
            ++sent;
            fill = buffers + (fill == buffers);
        } else {
            draw(fill);
        }
        fill->count = 0;
    }
    unsigned finish() {
        join();
        if (fill->count) draw(fill);
        return sent;
    }
};
}  // namespace nes
