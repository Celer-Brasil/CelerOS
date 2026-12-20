// Do Anemoia so o sintetizador de audio e a paleta. O SMB-Vanilla
// fornece diretamente os tiles, as cores e os comandos de som.
#define NES_BLOB 1
#define EMU_BLOB 1
#include <new>
#ifndef CELER_HOST_TEST
extern "C" void *malloc(std::size_t);
extern "C" void free(void *);
#endif
#include "common/emu_screen.h"
#include "nes/core/ppu_palettes.h"
#include "nes/core/apu2A03.cpp"

// O jogo nao usa o leitor DMC.
uint8_t Bus::cpuRead(uint16_t) { return 0; }

namespace {
alignas(Apu2A03) uint8_t storage[sizeof(Apu2A03)];
Apu2A03 *apu;
uint8_t *pcm;
uint32_t bytes;
emu::ScreenComposer screen;
uint16_t base[1024], mix[1024], col[257];

void sink(const uint8_t *data, uint32_t n) {
    if (n <= 4096 - bytes) {
        memcpy(pcm + bytes, data, n);
        bytes += n;
    }
}
}

extern "C" void output_init(void *scratch) {
    pcm = static_cast<uint8_t *>(scratch);
    apu = new (storage) Apu2A03();
    apu->reset();
    apu->setAudioSink(sink);
    screen.init(pcm, 0, 0, 0, 0, base, mix, col);
    screen.setScale(256, 240, 640, 600);
}

extern "C" void sound_write(void *, uint16_t addr, uint8_t data) {
    if (addr == 0x4015) data &= 15;
    apu->cpuWrite(addr, data);
}

extern "C" uint32_t output_finish(CelerScreen *target, const uint8_t *frame) {
    bytes = 0;
    apu->clockN(14890);
    apu->flushAudio();
    if (target) {
        if (!screen.begin(target)) return 0;
        for (int y = 0; y < 240; ++y)
            screen.rowIndexed(y, frame + y * 256, palette_NTSC565_swap[0], 0);
        screen.end();
    }
    return bytes;
}
