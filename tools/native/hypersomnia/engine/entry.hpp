#include "scene_id.hpp"
#include "gear_data.hpp"
#include "display.hpp"
#include "lz4/lz4.h"
// A cena descompactada fica na BSS. Depois da carga, a mesma memoria
// temporaria atende video, partida e o alocador do Box2D, em regioes distintas.
struct alignas(16) Work {
    rv_display::Scanline frame[H];
    Gear gear;
    alignas(Match) unsigned char storage[sizeof(Match)];
};
static Match *match;
constexpr int Scratch = 1264 * 1024;
static_assert(sizeof(Work) + 768 * 1024 <= Scratch);
extern "C" __attribute__((aligned(4))) uint32_t core_rv(void *scratch, int cmd, uintptr_t arg) {
    // O loader entrega CIO1 no inicio do scratch, antes de nativeLoadFile.
    if (cmd == -5 && scratch && !match && !(uintptr_t(scratch) % alignof(CelerIO))) {
        auto *io = static_cast<const CelerIO *>(scratch);
        if (io->magic != CELER_IO_V1 || io->size < sizeof(CelerIO) || !io->forkFrame || !io->joinFrame)
            return 0;
        rv_display::videoIO = *io;
        return 1;
    }
    if (cmd == -1) {
        if (!scratch || uintptr_t(scratch) % alignof(Work) || arg != SceneBytes || arg > Scratch || match)
            return 0;
        uint32_t id = 2166136261u;
        for (unsigned i = 0; i < arg; i++)
            id = (id ^ static_cast<uint8_t *>(scratch)[i]) * 16777619u;
        if (id != SceneId)
            return 0;
        int n = LZ4_decompress_safe((const char *)scratch, (char *)&scene, int(arg), sizeof scene);
        if (n != sizeof scene || !valid(scene.arena))
            return 0;
        auto *work = new (scratch) Work;
        if (LZ4_decompress_safe((const char *)packedGear, (char *)&work->gear, sizeof packedGear,
                                sizeof(Gear)) != sizeof(Gear))
            return 0;
        rv_display::gear = &work->gear;
        rv_display::frame = work->frame;
#ifndef HOST
        nes_arena_use(static_cast<unsigned char *>(scratch) + sizeof(Work), Scratch - sizeof(Work));
#endif
        match = new (work->storage) Match;
        match->init();
        return match->c.physics.world.GetBodyCount();
    }
    if (!match)
        return 0;
    if (cmd == -2)
        return rv_display::present(reinterpret_cast<CelerScreen *>(arg), *match);
    if (cmd == -3)
        return match->c.clk.now.step;
    if (cmd >= 0)
        match->update(cmd, arg);
    return match->fps;
}
