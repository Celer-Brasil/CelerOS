// Custo do quadro no host, sem espera, JS ou DMA do painel. A/B com a
// versao anterior: use os headers e fontes dela e defina -DNES_RGB565.
// p=tools/native/nes
// g++ -std=c++17 -O3 -DCELER_HOST_TEST -I$p -I$p/../common test/cpp/nes_bench.cpp
//     $p/NesCore.cpp $p/Nes.cpp -o /tmp/nes_bench && /tmp/nes_bench
#include "Nes.h"
#include "emu_screen.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

namespace {
emu::ScreenComposer screen;
alignas(4) uint16_t base[1024], mix[1024], col[321], pixels[600 * 1024];
alignas(4) uint8_t scratch[100000];
int samples;

bool measure(int w, bool scroll)
{
    // NROM sintetica: aritmetica e acessos a RAM, padroes de CHR
    // variados, 64 sprites, quatro canais de audio e controles na tela.
    std::vector<uint8_t> rom(16 + 32768 + 8192);
    memcpy(rom.data(), "NES\x1a\x02\x01", 6);
    uint8_t* prg = rom.data() + 16;
    const uint8_t loop[] = {0xA5, 1, 0x69, 0x19, 0x85, 1, 0xE8, 0x9D, 0, 2, 0x4C, 0, 0x80};
    memcpy(prg, loop, sizeof(loop));
    for (int i = 32763; i < 32768; i += 2) prg[i] = 128;
    for (int i = 0; i < 8192; i++) prg[32768 + i] = (i * 57) ^ (i >> 5);

    nes::Nes n;
    if (!n.load(rom.data(), rom.size()) || !n.openScreen()) return false;
    n.reset();
    n.setByteSwap(true);
    n.setAudioSink([](const uint8_t*, uint32_t size) { samples += size / 2; });
    auto& ppu = n.cpu.bus.ppu;
    auto addr = [&](int hi) { ppu.cpuWrite(6, hi); ppu.cpuWrite(6, 0); };
    addr(0x20);
    for (int i = 0; i < 2048; i++) ppu.cpuWrite(7, (i * 37) ^ (i >> 2));
    addr(0x3F);
    for (int i = 0; i < 32; i++) ppu.cpuWrite(7, (i * 11) & 63);
    for (int i = 0; i < 256; i++) ppu.ptr_sprite[i] = (i * 43 + 9) % 239;
    addr(0x20);
    ppu.cpuWrite(1, 0x1E);
    n.cpu.apu.cpuWrite(0x4015, 15);
    for (int i = 0; i < 4; i++) {
        n.cpu.apu.cpuWrite(0x4000 + i * 4, 0xBF);
        n.cpu.apu.cpuWrite(0x4002 + i * 4, 0x86);
        n.cpu.apu.cpuWrite(0x4003 + i * 4, 0x08);
    }

    const int h = w == 1024 ? 600 : 480;
    emu::NativeScreen target{pixels, w, w, h, 0, 1, nullptr, nullptr};
    screen.init(scratch, 0, 20000, 40000, 60000, base, mix, col);
    if (!screen.setScale(256, 240, w == 1024 ? 640 : 480, w == 1024 ? 600 : 450)) return false;
    memset(scratch + 20000, 0x7F, 20000);
    if (!screen.stampMake(0, 100, 100)) return false;
    for (int i = 0; i < 4; i++) {
        const int x = 256 + 20 + i * (w - 140) / 3;
        screen.stampPlace(i | ((x & 1023) << 10) | ((x & 1024) << 20) | ((256 + h - 140) << 20));
    }
#ifdef NES_RGB565
    n.setChunkSink([](void*, const uint16_t* rows, int y, int count) {
        for (int i = 0; i < count; i++) screen.row(y + i, rows + i * 256);
    }, nullptr);
#else
    n.setIndexedSink([](int y, const uint8_t* src, const uint16_t* pal, int emphasis) {
        screen.rowIndexed(y, src, pal, emphasis);
    });
#endif

    constexpr int frames = 5000, warmup = 200;
    std::vector<int64_t> times;
    times.reserve(frames);
    int lo = 9999, hi = 0;
    for (int f = 0; f < frames + warmup; f++) {
        ppu.cpuWrite(5, scroll ? f : 0);
        ppu.cpuWrite(5, 0);
        samples = 0;
        const auto start = std::chrono::steady_clock::now();
        if (!screen.begin(&target)) return false;
        n.frame(0, true);
        screen.end();
        const auto dt = std::chrono::steady_clock::now() - start;
        if (f >= warmup) times.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(dt).count());
        lo = std::min(lo, samples);
        hi = std::max(hi, samples);
    }
    std::sort(times.begin(), times.end());
    unsigned digest = 0;
    for (int i = 0; i < w * h; i++) digest = digest * 31 + pixels[i];
    printf("%dx%d rolagem=%d mediana/p95 %.1f/%.1f us PCM %d-%d tela %08x\n", w, h, scroll,
           times[frames / 2] / 1e3, times[frames * 95 / 100] / 1e3, lo, hi, digest);
    return lo > 0;
}
}  // namespace

int main()
{
    for (int width : {480, 1024})
        if (!measure(width, false) || !measure(width, true)) return 1;
    return 0;
}
