// Compara cada pixel com nearest de referencia, incluindo bordas e faixas
// estaticas. O produtor reutiliza imediatamente sua unica linha desalinhada.
#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>
#include "../IndexedVideo.h"

struct Worker {
    std::thread thread;
    int calls = 0;
    bool refuse = false;
    static int fork(void* ctx, void (*fn)(void*), void* arg) {
        auto& self = *static_cast<Worker*>(ctx);
        assert(!self.thread.joinable());
        if (self.refuse && ++self.calls % 2 == 0) return 0;
        self.thread = std::thread(fn, arg);
        return 1;
    }
    static void join(void* ctx) { static_cast<Worker*>(ctx)->thread.join(); }
};

int main() {
    static_assert(nes::IndexedVideo::bytes <= 256 * 240 * 2);
    alignas(16) uint8_t mem[nes::IndexedVideo::bytes]{};
    uint16_t base[1024], mix[1024], cols[321], palettes[8][64];
    for (int p = 0; p < 8; ++p)
        for (int i = 0; i < 64; ++i) palettes[p][i] = 1 + i + p * 64;
    emu::ScreenComposer screen{};
    screen.init(nullptr, 0, 0, 0, 0, base, mix, cols);
    nes::IndexedVideo video{};
    Worker worker;
    CelerIO io{};
    io.ctx = &worker;
    io.forkFrame = Worker::fork;
    io.joinFrame = Worker::join;
    constexpr int stride = 1040;
    for (int w : {640, 512, 384, 256, 800, 1024, 341}) {
        int h = w == 341 ? 256 : w >= 640 ? 600 : w * 15 / 16;
        int width = w <= 640 ? 640 : 1024;
        assert(screen.setScale(256, 240, w, h));
        std::vector<uint16_t> actual(stride * 600, 0xdead), expected(actual);
        CelerVideo ranges{};
        ranges.size = sizeof ranges;
        CelerScreen panel{actual.data()+8,stride,width,600,0,1|CELER_SCREEN_VIDEO,nullptr,&ranges};
        for (int f = 0; f < 7; ++f) {
            if (f == 5) { std::fill(actual.begin(),actual.end(),0xdead); screen.invalidate(); }
            assert(screen.begin(&panel));
            worker.refuse = f == 2;
            video.begin(screen, f == 3 ? nullptr : &io, mem);
            for (int y = 0; y < 600; ++y)
                std::fill_n(&expected[y*stride+8], width, 0);
            for (int y = 0; y < 240; ++y) {
                uint8_t row[260];
                auto* pixels = row + (y % 4);
                int emphasis = (y + (f >= 4 && y == 77)) & 7;
                for (int x = 0; x < 256; ++x) {
                    int change = (f >= 2 && x == (y * 31 % 256)) || (f >= 3 && x == 255);
                    pixels[x] = (x * 11 + y + change + (f == 6 ? 7 : 0)) & 63;
                    int x0 = 8 + (width-w)/2 + x*w/256, x1 = 8 + (width-w)/2 + (x+1)*w/256;
                    for (int v = (y*h+239)/240; v < ((y+1)*h+239)/240; ++v)
                        std::fill_n(&expected[((600-h)/2+v)*stride+x0], x1-x0, palettes[emphasis][pixels[x]]);
                }
                video.row(y,pixels,palettes[emphasis],emphasis);
                memset(row,0xff,sizeof row);
            }
            unsigned sent = video.finish();
            assert(sent == (f == 3 ? 0u : f == 2 ? 3u : 6u));
            assert(!worker.thread.joinable());
            screen.end();
            assert(actual == expected);
            if (f == 1) assert(ranges.rowCount == 0);
            if (f == 4) assert(ranges.rowCount == unsigned((78*h+239)/240 - (77*h+239)/240));
            if (f == 5) assert(ranges.rowCount == 600);
        }
    }
    puts("Anemoia S31: 49 quadros, pixels e faixas OK");
}
