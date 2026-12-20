#define HOST
#include "game.cpp"
#include <cassert>
#include <cstdio>
static uint16_t bytes[301 * 512];
static Color output[600][1024];
static CelerScreen screen{output[0], 1024, 1024, 600, 0, 0, nullptr, nullptr};
static void capture(const char *file) {
    int id = core_battle(bytes, -7, 0);
    assert(id >= 0 && id < 5);
    if (id != resident) {
        assert(!core_battle(bytes, -3, (uintptr_t)&screen));
        constexpr const char *names[] = {"city", "map", "vale", "tide", "ash"};
        char path[80];
        snprintf(path, sizeof(path), "scenes/v030/%s.bin", names[id]);
        FILE *asset = fopen(path, "rb");
        assert(asset);
        size_t size = fread(bytes, 1, sizeof(bytes), asset);
        assert(feof(asset) && size == unsigned(sceneBytes()));
        fclose(asset);
        assert(!core_battle(bytes, -8, size - 1));
        bytes[0] ^= 1;
        assert(!core_battle(bytes, -8, size));
        bytes[0] ^= 1;
        assert(core_battle(bytes, -8, size));
    }
    assert(core_battle(bytes, -3, (uintptr_t)&screen) == 1);
    FILE *f = fopen(file, "wb");
    assert(f);
    fprintf(f, "P6\n1024 600\n255\n");
    for (auto &row : output)
        for (auto px : row) {
            unsigned c = __builtin_bswap16(px);
            fputc(c >> 8 & 248, f);
            fputc(c >> 3 & 252, f);
            fputc(c << 3 & 248, f);
        }
    fclose(f);
}
static void touch(int x, int y) {
    core_battle(bytes, 20, 1 + x + 1024 * y);
    core_battle(bytes, 20, 0);
}
static void fieldTest() {
    BattleFieldPathFinder f;
    bool blocked[cells] = {};
    for (int i = 0; i < cells; i++) {
        Pos a{i % width, i / width};
        assert(pick(cx(a), cy(a)) == a);
        f.floodFill(a, blocked);
        for (int j = 0; j < cells; j++) {
            Pos b{j % width, j / width};
            assert(f.distanceTo(b) == a.hexDistance(b));
            assert(f.fromStartTo(b, 0) == a);
        }
    }
    blocked[1] = true;
    f.floodFill({0, 0}, blocked);
    assert(f.distanceTo({1, 0}) == -1 && f.distanceTo({2, 0}) == 3);
}
static void damageTest() {
    Game g{};
    g.reset(0, 3);
    for (int power = -40; power <= 80; power++) {
        g.all[0].unit.attack = 50 + power;
        g.all[3].unit.defense = 50;
        int factor = 40 + (power > 0 ? 2 * std::min(power, 60) : std::max(-28, power));
        assert(g.fullDamageEstimate(0, 3, false, Roll::Min) == 4 * 9 * factor / 40);
    }
}
static void play() {
    auto &g = game;
    assert(core_battle(bytes, -2, 37) == 1 && g.current() == 1);
    touch(220, 389);
    assert(adv.page == Arena);
    capture("arenas.ppm");
    touch(220, 193);
    assert(adv.page == Combat);
    capture("start.ppm");
    core_battle(bytes, 10, 1 + cx(start[4]) + 1024 * cy(start[4]));
    core_battle(bytes, 10, 1048576);
    core_battle(bytes, 10, 0);
    assert(g.inspect == -1);
    touch(cx(start[4]), cy(start[4]));
    assert(g.plan.target == 4 && g.plan.ranged && g.phase == Ready);
    capture("target.ppm");
    touch(743, 550);
    assert(g.inspect == -1 && g.current() == 1);
    touch(cx(start[3]), cy(start[3]));
    touch(850, 550);
    for (int i = 0; i < 25 && g.phase != Ready; i++)
        core_battle(bytes, 100, 0);
    assert(g.current() == 0 && g.all[1].shots == 11 && g.all[3].count < numbers[3]);
    touch(975, 550);
    assert(g.menu);
    capture("pause.ppm");
    touch(514, 406);
    assert(!g.menu && g.current() == 1);
    assert(g.doWait() && g.current() == 0 && g.roundQueue[5] == 1);
    g.doGuard();
    assert(g.all[0].roundState.guardBonus == 1);
    g.reset(0, 33);
    g.all[3].pos = {1, 1};
    g.updateState();
    assert(!g.canShoot());
    g.tap(cx({1, 1}), cy({1, 1}));
    g.tap(cx({1, 1}), cy({1, 1}));
    for (int i = 0; i < 15 && g.phase != Counter; i++)
        g.advance(100);
    assert(g.phase == Counter && g.response > 0 && g.all[3].roundState.retaliated);
}
static void simulate() {
    auto &g = game;
    for (int mode = 0; mode < 4; mode++) {
        int wins = 0;
        for (int seed = 1; seed <= 100; seed++) {
            g.reset(mode, seed);
            for (int tick = 0; tick < 3000 && !g.winner; tick++) {
                if (g.phase == Ready) {
                    Pos target = g.choose();
                    if (g.finder.isValid(target)) {
                        g.tap(cx(target), cy(target));
                        assert(g.finder.isValid(g.plan.dest));
                    }
                    g.tap(910, 540);
                } else
                    g.advance(100);
                bool seen[cells] = {};
                for (auto &s : g.all)
                    if (s.count) {
                        assert(g.finder.isValid(s.pos) && !seen[s.pos.index()]);
                        seen[s.pos.index()] = true;
                        assert(s.health > 0 && s.health <= s.unit.maxHealth && s.shots >= 0);
                    }
            }
            assert(g.winner && g.phase == Over);
            if (g.winner == 1)
                wins++;
        }
        printf("Modo %d: %d vitorias em 100 batalhas automaticas\n", mode, wins);
    }
    capture("end.ppm");
    int mode = g.scenario;
    touch(686, 411);
    assert(g.scenario != mode && g.phase == Ready);
    touch(975, 550);
    touch(672, 410);
    assert(!g.menu);
    touch(975, 550);
    touch(318, 415);
    assert(adv.page == Title);
}
static void campaignTest() {
    core_battle(bytes, -2, 31);
    capture("home.ppm");
    touch(208, 316);
    assert(adv.page == Brief && adv.active);
    touch(190, 477);
    assert(adv.page == World);
    capture("world.ppm");
    assert(!adv.allowed(last) && adv.allowed(1));
    touch(90, 550);
    assert(adv.page == Town);
    touch(710, 210);
    touch(405, 314);
    assert(adv.c.built(0) && adv.c.kingdom.currentResources.gold == 295);
    touch(852, 532);
    touch(175, 161);
    touch(674, 411);
    assert(adv.c.owns(1) && adv.c.army.hero.movePointsRemain == 800);
    Slot first, later;
    adv.save(&first);
    adv.sequence++;
    adv.nextDay();
    adv.save(&later);
    Adventure copy{};
    copy.restore(&later, sizeof(Slot));
    copy.restore(&first, sizeof(Slot));
    assert(copy.sequence == 2 && copy.c.days == 2);
    copy = {};
    later.data.where = -1;
    copy.restore(&later, sizeof(Slot));
    copy.restore(&first, sizeof(Slot));
    assert(copy.sequence == 1 && copy.c.where == 1);
    touch(275, 294);
    touch(691, 411);
    assert(adv.page == Combat && !adv.freeBattle);
    touch(64, 549);
    assert(adv.page == Book);
    capture("book.ppm");
    touch(443, 374);
    assert(adv.page == Combat && adv.mana == 12);
    touch(64, 549);
    touch(431, 202);
    assert(adv.mana == 12 && adv.page == Book);
    touch(484, 475);
    adv.autoFight();
    assert(game.winner == 1);
    touch(699, 410);
    assert(adv.c.owns(3) && adv.c.army.hero.mana == 12);
    int prev = adv.c.stock[0];
    for (int day = 3; day <= 8; day++)
        adv.nextDay();
    assert(adv.c.stock[0] == prev + growth[0] && adv.c.kingdom.currentDate.weekStart);
    for (int day = 9; day <= 18; day++)
        adv.nextDay();
    assert(adv.page == Loss);
}
static void winCampaign() {
    adv = {};
    adv.random = 101;
    adv.tap(155, 300);
    const int paths[3][14] = {{1, 3, 4, 6, 5, 8, 9, 11, 9, 10, 12, 14},
                              {1, 3, 5, 8, 9, 10, 9, 11, 12, 14},
                              {1, 3, 5, 6, 8, 9, 10, 9, 11, 12, 14}};
    for (int chapter = 0; chapter < 3; chapter++) {
        assert(adv.page == Brief && adv.c.chapter == chapter);
        adv.tap(165, 465);
        auto &c = adv.c;
        assert(c.build(0));
        for (int i : paths[chapter]) {
            if (!i)
                break;
            if (c.marchCost(i) > c.army.hero.movePointsRemain)
                adv.nextDay();
            if (adv.page == Visit && c.danger() == c.where) {
                adv.tap(506, 406);
                assert(game.winner == 1);
                adv.tap(690, 407);
            }
            assert(adv.allowed(i));
            while (c.points) {
                adv.change(Hero);
                adv.tap(700, c.army.hero.attack > c.army.hero.defense ? 295 : 190);
            }
            if (c.days >= 3)
                c.build(1);
            for (int n : {1, 2, 0})
                while (c.recruit(n)) {
                }
            adv.enterWorld();
            adv.tap(c.location(i).x, c.location(i).y);
            assert(adv.page == Visit && adv.target == i);
            adv.tap(c.hostile(i) ? 510 : 665, 421);
            if (adv.page == Combat) {
                if (game.winner != 1)
                    fprintf(stderr, "Derrota capitulo %d no local %d, dia %d\n", chapter, i, c.days);
                assert(game.winner == 1);
                adv.tap(680, 409);
            }
            assert(c.valid() && c.where == i);
        }
        assert(adv.page == Victory && c.won);
        printf("Capitulo %d vencido no dia %d, nivel %d\n", chapter + 1, c.days, c.army.hero.level());
        adv.tap(203, 486);
    }
    assert(adv.page == Title);
}
static void upgrades() {
    core_battle(bytes, -2, 9);
    adv.begin(0);
    adv.begin(1);
    adv.enterWorld();
    auto &c = adv.c;
    touch(445, 550);
    assert(adv.page == Guide);
    capture("mission.ppm");
    touch(180, 435);
    assert(adv.page == Visit && adv.target == last && adv.detour() == 1);
    touch(674, 408);
    assert(adv.target == 1 && adv.allowed(1) && c.where == 0);
    touch(278, 409);
    touch(104, 549);
    touch(626, 541);
    assert(adv.page == Academy);
    touch(512, 427);
    assert(c.ally(1) == 1 && c.kingdom.currentResources.gold == 750);
    touch(805, 545);
    touch(708, 282);
    assert(c.built(1));
    touch(621, 538);
    touch(512, 427);
    assert(c.ally(1) == 1 && adv.notice == 2);
    c.kingdom.currentResources = {2500, 15};
    c.relics = 2;
    adv.notice = 0;
    capture("academy.ppm");
    for (int i = 0; i < 3; i++) {
        int gold = c.kingdom.currentResources.gold;
        touch(184 + i * 318, 420);
        touch(184 + i * 318, 420);
        assert(c.ally(i) == i + 6 && c.kingdom.currentResources.gold == gold - academyCost[i].gold + 70);
    }
    assert(c.valid() && c.army.squad.armySpeed == 4);
    Slot slot;
    adv.save(&slot);
    adv = {};
    adv.restore(&slot, sizeof(slot));
    assert(adv.active && c.ally(2) == 8);
    adv.target = 3;
    adv.fight();
    for (int i = 0; i < 6; i++)
        assert(game.portrait[i] == i + 6);
    capture("river.ppm");
    touch(93, 36);
    assert(adv.page == Roster);
    capture("roster.ppm");
    touch(510, 540);
    assert(adv.page == Combat);
    adv.begin(2);
    assert(c.ally(1) == 1 && c.relics == 2);
    adv.change(Title);
    touch(210, 389);
    touch(750, 369);
    assert(game.scenario == 3);
    capture("fire.ppm");
    assert(game.canRetaliate(3, 0));
    game.all[0].roundState.retaliated = true;
    assert(game.canRetaliate(3, 0) && !game.canRetaliate(2, 5));
    assert(game.fullDamageEstimate(1, 4, true, Roll::Min) >= 28);
    game.all[1].pos = {2, 3};
    int hp = game.all[1].effectiveHealth(), hp2 = game.all[2].effectiveHealth();
    int d = game.strike(5, 0, false);
    assert(game.all[1].effectiveHealth() == hp - d / 2 && game.all[2].effectiveHealth() == hp2);
    for (int ch = 0; ch < 3; ch++) {
        c.begin(ch, 42);
        c.patrol = -1;
        for (int a = 0; a < last; a++)
            for (int b = 0; b < places; b++) {
                c.where = a;
                c.cleared = 1 | (1 << a);
                int waypoint = c.waypoint(b);
                assert(waypoint >= 0 && waypoint < last && c.marchCost(waypoint) <= 700 &&
                       c.marchCost(waypoint) >= 0);
            }
    }
}
int main() {
    assert(!core_battle(nullptr, -2, 0));
    fieldTest();
    damageTest();
    play();
    simulate();
    campaignTest();
    upgrades();
    winCampaign();
}
