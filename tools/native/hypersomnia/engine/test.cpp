#include <cstdio>
#include "game.cpp"

static uint16_t pixelsOut[H * 2][W * 2];
static int nextRow;
static void scanline(void *, int y, const uint16_t *data) {
    assert(nextRow++ == y);
    assert(std::equal(data, data + W * 2, pixelsOut[y]));
}

// Emula a conclusao da segunda metade no join, inclusive quando a
// plataforma recusa trabalho por falta de memoria.
static bool allowWorker;
static int jobs;
static void (*pending)(void *);
static void *job;
static int schedule(void *, void (*fn)(void *), void *arg) {
    assert(!pending);
    if (!allowWorker)
        return 0;
    pending = fn;
    job = arg;
    return 1;
}
static void finish(void *) {
    assert(pending);
    pending(job);
    pending = nullptr;
    ++jobs;
}

// A referencia sempre copia o piso inteiro antes dos objetos, como em 0.2.
static void checkPanel(CelerScreen &screen, bool repaint = false) {
    if (repaint)
        std::memset(screen.px, 0x5a, sizeof pixelsOut);
    screen.flags = repaint ? 3 : 1;
    assert(rv_display::present(&screen, *match));
    assert(!pending);
    auto &layer = rv_display::layer;
    std::fill_n(layer.tiles, rv_display::Bands, ~0u);
    for (int y = 0; y < H; ++y)
        std::copy_n(&scene.ground[match->viewY() + y][match->viewX()], W, rv_display::frame[y]);
    rv_display::drawObjects(*match);
    for (int y = 0; y < H * 2; ++y)
        for (int x = 0; x < W * 2; ++x)
            assert(pixelsOut[y][x] == __builtin_bswap16(rv_display::frame[y / 2][x / 2]));
}

int main(int argc, char **argv) {
    assert(argc == 2);
    for (unsigned pixel = 0; pixel < 65536; ++pixel)
        assert(rv_display::pairPixels(pixel) == __builtin_bswap16(pixel) * 0x10001u);
    alignas(Work) static char buf[Scratch];
    CelerIO io{};
    io.magic = CELER_IO_V1;
    io.size = CELER_IO_BASE_SIZE;
    io.forkFrame = schedule;
    io.joinFrame = finish;
    assert(!core_rv(&io, -5, 0));
    io.size = sizeof(io);
    assert(core_rv(&io, -5, 0));
    auto f = fopen(argv[1], "rb");
    assert(f);
    auto n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    assert(!core_rv(buf, -1, n / 2));
    buf[n / 2] ^= 1;
    assert(!core_rv(buf, -1, n));
    buf[n / 2] ^= 1;
    auto count = core_rv(buf, -1, n);
    assert(count == scene.arena.count + 4 + Players + Shots);
    for (auto *body = match->c.physics.world.GetBodyList(); body; body = body->GetNext()) {
        assert(body->GetWorldCenter() == body->GetPosition());
        assert(std::isfinite(body->GetAngle()));
    }
    assert(!core_rv(buf, -1, n));
    assert(!core_rv(buf, -2, 0));
    CelerScreen screen{};
    screen.px = pixelsOut[0];
    screen.w = screen.stride = W * 2;
    screen.h = H * 2;
    core_rv(buf, 50, 5);
    assert(!match->started);
    assert(core_rv(buf, -2, uintptr_t(&screen)));
    screen.put = scanline;
    assert(core_rv(buf, -2, uintptr_t(&screen)));
    assert(nextRow == H * 2);
    screen.put = nullptr;
    checkPanel(screen);
    allowWorker = true;
    checkPanel(screen, true);
    auto before = jobs;
    checkPanel(screen);
    assert(jobs == before && before == 1);
    auto &player = match->c.actors[0];
    constexpr uint32_t menu = 1u << 27;
    auto selectWeapon = [&](int id) {
        auto step = core_rv(buf, -3, 0);
        core_rv(buf, 50, 5 | menu);
        assert(match->arsenal);
        checkPanel(screen);
        core_rv(buf, 300, 6 | 16);
        assert(match->arsenal && core_rv(buf, -3, 0) == step);
        core_rv(buf, 50, 5 | ((id + 1) << 28));
        assert(!match->arsenal && player.equipped == id && core_rv(buf, -3, 0) == step);
        checkPanel(screen);
    };
    assert(player.slots[0].ammo == 50 && player.slots[1].ammo == 30 && player.slots[2].ammo == 8);
    selectWeapon(1);
    selectWeapon(0);
    assert(!match->started);
    auto spawn = player.pos;
    core_rv(buf, 100, 6 | 16 | (1 << 24));
    assert(match->started && player.pos.x > spawn.x && player.slot().ammo < weapons[0].magazine);
    assert(std::any_of(std::begin(match->c.physics.shots), std::end(match->c.physics.shots),
                       [](auto &s) { return s.owner == 1 && s.ticks > 0; }));
    unsigned tick = core_rv(buf, -3, 0);
    assert(tick == 4);
    core_rv(buf, 100, 5 | (1 << 23));
    core_rv(buf, 150, 6 | 16);
    assert(match->paused && tick == core_rv(buf, -3, 0));
    checkPanel(screen);
    checkPanel(screen, true);
    int remaining = player.slot().ammo;
    selectWeapon(2);
    assert(match->paused && player.slot().ammo == 8);
    selectWeapon(0);
    assert(match->paused && player.slot().ammo == remaining);
    core_rv(buf, 50, 5 | (1 << 23) | (1 << 26));
    assert(!match->paused && player.slot().reload.lasts(match->c.clk));
    for (int i = 0; i < 70; i++)
        core_rv(buf, 17, 5);
    assert(player.slot().ammo == weapons[0].magazine);
    selectWeapon(2);
    core_rv(buf, 34, 5 | 16 | (1 << 24));
    assert(player.slot().ammo == 7);
    selectWeapon(1);
    assert(std::any_of(std::begin(match->c.physics.shots), std::end(match->c.physics.shots),
                       [](auto &s) { return s.owner == 1 && s.ticks > 0 && s.damage == 98; }));
    core_rv(buf, 34, 5 | 16 | (1 << 24));
    assert(player.slot().ammo == 29);
    core_rv(buf, 34, 5 | (1 << 26));
    assert(player.slot().reload.lasts(match->c.clk));
    selectWeapon(2);
    assert(!player.slots[1].reload.lasts(match->c.clk));
    core_rv(buf, 34, 5 | 16 | (1 << 24));
    assert(player.slot().ammo == 7 && player.slots[1].ammo == 29);
    match->c.respawn();
    assert(player.equipped == 2 && player.slot().ammo == 8 && player.slots[1].ammo == 30);
    selectWeapon(0);
    bool scored = false, finished = false, skipped = false;
    for (int i = 0; i < 10000; i++) {
        bool ending = match->countdown > 0 && match->countdown <= 2;
        core_rv(buf, 17, (i / 150 % 2 ? 6 : 4) | 16 | (1 << 24));
        scored |= match->score[0] + match->score[1] > 0;
        finished |= match->score[0] == 5 || match->score[1] == 5;
        if (!skipped && match->countdown > 2) {
            allowWorker = true;
            checkPanel(screen, true);
            auto submitted = jobs;
            match->tick();
            checkPanel(screen);
            assert(jobs == submitted);
            skipped = true;
        }
        if (i % 40 == 0 || i < 150 || ending) {
            allowWorker = (i % 3) != 0;
            checkPanel(screen, i % 37 == 0);
        }
        for (auto &a : match->c.actors)
            assert(a.pos.x >= 0 && a.pos.x < scene.arena.width && a.pos.y >= 0 &&
                   a.pos.y < scene.arena.height);
    }
    assert(scored && finished && skipped && jobs > 100);
    printf("OK %u corpos, %u solidos, %u passos, video, arsenal, recarga, pausa e placar ate 5\n", count,
           scene.arena.count, match->c.clk.now.step);
    match->~Match();
}
