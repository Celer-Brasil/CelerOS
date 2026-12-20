#include "port.cpp"
#include <cstdio>
static void test_screen() {
    static uint16_t pixels[600][1025];
    CelerScreen s{pixels[0], 1025, 1024, 600, 0, 0, nullptr, nullptr};
    assert(core_hyper(nullptr, -2, uintptr_t(&s)) == 1);
    for (auto &row : pixels)
        assert(row[1024] == 0);
    s.stride = 1023;
    assert(core_hyper(nullptr, -2, uintptr_t(&s)) == 0);
    int rows = 0;
    s.px = nullptr;
    s.putCtx = &rows;
    s.put = [](void *ctx, int y, const uint16_t *row) {
        assert((*static_cast<int *>(ctx))++ == y);
        assert(std::equal(row, row + 1024, pixels[y]));
    };
    assert(core_hyper(nullptr, -2, uintptr_t(&s)) == 1 && rows == 600);
}
static void test_reload() {
    core_hyper(nullptr, -1, 0);
    const unsigned miss = 5 | 16 | (100 << 5) | (60 << 14);
    for (int i = 0; i < 180 && game->player.ammo; i++)
        core_hyper(nullptr, 20, miss);
    assert(game->player.ammo == 0 && game->player.gun.num_fired_rounds == 24);
    assert(game->player.reload.lasts(game->clk));
    core_hyper(nullptr, 20, 5 | (1 << 23));
    auto before = game->clk.now;
    for (int i = 0; i < 100; i++)
        core_hyper(nullptr, 20, miss);
    assert(game->paused && before == game->clk.now);
    test_screen();
    core_hyper(nullptr, 20, 5 | (1 << 23));
    for (int i = 0; i < 70; i++)
        core_hyper(nullptr, 20, 5);
    assert(game->player.ammo == 24 && !game->paused);
}
int main() {
    test_reload();
    core_hyper(nullptr, -1, 0);
    assert(game && !game->started);
    test_screen();
    for (int i = 0; i < 60; ++i)
        core_hyper(nullptr, 17, 5);
    assert(game->clk.now.step == 0);
    for (int i = 0; i < 25; ++i) {
        auto p = game->bot.body.position;
        core_hyper(nullptr, 20, 5 | 16 | (int(p.x) << 5) | (int(p.y) << 14));
    }
    assert(game->ours == 1 && game->wait && !game->bot.hp.is_positive());
    test_screen();
    for (int i = 0; i < 90; ++i)
        core_hyper(nullptr, 20, 5);
    assert(game->bot.hp.get_value() == 100);
    for (int i = 0; i < 1200 && !game->theirs; ++i)
        core_hyper(nullptr, 20, 5);
    assert(game->theirs == 1);
    for (int i = 0; i < 75; ++i)
        core_hyper(nullptr, 20, 5);
    for (int i = 0; i < 100; ++i)
        core_hyper(nullptr, 20, 6);
    assert(game->player.body.position.x > 300);
    assert(clearPath({80, 75}, {200, 75}) < 1);
    assert(clearPath({80, 150}, {400, 150}) == 1);
    for (int i = 0; i < 20000; ++i) {
        core_hyper(nullptr, 10 + i % 80,
                   ((i / 40) % 3) | (((i / 120) % 3) << 2) | 16 | (450 << 5) | (150 << 14));
        assert(!blocked(game->player.body.position));
        assert(!blocked(game->bot.body.position));
    }
    assert(game->theirs > 0);
    std::puts("OK video, pausa, recarga, movimento, combate, colisao e 20000 passos de teste");
}
