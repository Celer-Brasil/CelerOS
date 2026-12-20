#include "game.cpp"
#include <cassert>
alignas(4) static C pixels[600][1024];
static CelerScreen display = {pixels[0], 1024, 1024, 600, 0, 1, nullptr, nullptr};
struct Memory {
    Save save;
    uint8_t reserve[1216 * 1024 - sizeof(Save)];
};
static Memory memory;
static Save &save = memory.save;
static void compareFrame() {
    static C expected[600][1024];
    assert(core_farois(&memory, -3, (uintptr_t)&display) == 1);
    memcpy(expected, pixels, sizeof(pixels));
    memset(pixels, 0, sizeof(pixels));
    sceneDirty = true;
    display.flags = 3;
    draw(&display);
    assert(!memcmp(expected, pixels, sizeof(pixels)));
    display.flags = 1;
}
static void dump(const char *name) {
    compareFrame();
    FILE *f = fopen(name, "wb");
    assert(f);
    fwrite(pixels, 1, sizeof(pixels), f);
    fclose(f);
}
static void ticks(int n) {
    while (n-- > 0)
        simulate();
}
static int point(int x, int y) {
    return 1 + x + y * 1024;
}
static void press(int x, int y) {
    gesture(point(x, y), 0, 32);
    gesture(0, 0, 32);
}
static int rows;
static void acceptLine(void *, int y, const uint16_t *source) {
    assert(y >= 0 && y < 600 && source == frame[y] && source != pixels[y]);
    if (!rows)
        for (auto &line : pixels)
            for (auto c : line)
                assert(c == 0x5a5a);
    memcpy(pixels[y], source, 2048);
    rows++;
}
static void checkPresentation() {
    for (int panel : {Chart, Pause, Council}) {
        assert(core_farois(&memory, 0, 0x4d000000) == 1);
        page = panel;
        memset(pixels, 0x5a, sizeof(pixels));
        rows = 0;
        display.put = acceptLine;
        draw(&display);
        assert(rows == 600);
        for (int j = 0; j < 100; j++) {
            int state = core_farois(&memory, 100 << 20, 0);
            assert(state == 4 || state == 5);
            if (state == 5)
                assert(core_farois(&memory, -4, (uintptr_t)&display) == 1);
        }
        assert(rows == 600 && page == panel);
        memset(pixels, 0x5a, sizeof(pixels));
        rows = 0;
        display.flags = 3;
        assert(core_farois(&memory, -4, (uintptr_t)&display) == 1 && rows == 600);
        assert(!memcmp(frame, pixels, sizeof(pixels)));
        display.put = nullptr;
        display.flags = 1;
        page = Field;
        compareFrame();
        compareFrame();
    }
}
static void checkSea() {
    fresh(0);
    recruit(GUARD);
    ticks(10);
    // Arquivo da 1.1 termina imediatamente antes dos dados da frota.
    save.data = g;
    save.magic = 0x324f5246;
    save.checksum = check(g, previousSize);
    save.data.sea.visited = 7;
    assert(core_farois(&memory, 0, 0x4d000000 + previousSize + 8) == 1 && page == Pause);
    assert(!g.sea.visited && g.obj[0].remaining == 25 && g.obj[0].training == GUARD);
    for (int m = 0; m < 3; m++) {
        fresh(m);
        press(77, 246);
        assert(page == Chart && selectedIsland == 0);
        dump("carta.raw");
        press(768, 251);
        press(802, 439);
        assert(page == Chart && !g.started);
        press(240, 251);
        press(802, 439);
        assert(page == Field && g.sea.destination == 1 && g.bank.food == 155);
        ticks(72);
        assert(g.sea.remaining == 68);
        dump("caravela.raw");
        int x = shipX();
        assert(core_farois(&memory, -1, 0) == sizeof(Save));
        fresh(0);
        assert(core_farois(&memory, 0, 0x4d000000 + sizeof(Save)) == 1 && page == Pause && shipX() == x);
        press(512, 241);
        ticks(68);
        assert(g.sea.visited == 1 && g.bank.gold == 85);
        press(70, 107);
        press(515, 160);
        press(250, 257);
        press(902, 106);
        assert(g.town.tier == 1);
        press(85, 244);
        press(809, 432);
        assert(g.sea.destination == 2);
        ticks(165);
        dump("recife.raw");
        ticks(45);
        assert(visited(1));
        press(75, 244);
        press(813, 440);
        assert(g.sea.destination == 3);
        ticks(260);
        assert(visited(2) && g.bank.gold == 100);
        press(85, 242);
        dump("frota.raw");
        press(809, 438);
        assert(g.sea.defense == FinalTime);
        ticks(3);
        press(62, 311);
        assert(page == Target && hitsAt(aim) > 0);
        int original = aim;
        gesture(point(512, 280), 0, 20);
        gesture(point(543, 297), 0, 20);
        gesture(point(500, 532), 0, 20);
        gesture(0, 0, 20);
        assert(page == Target && aim != original && !g.sea.cooldown);
        press(512, 280);
        assert(aim == original);
        dump("mira.raw");
        ticks(70);
        assert(g.sea.defense == FinalTime - 3);
        press(812, 531);
        assert(page == Field && g.sea.cooldown == 0);
        press(62, 311);
        int targets = hitsAt(aim), count = g.town.defeated;
        press(490, 539);
        assert(g.sea.cooldown == Reload && g.town.defeated == count + targets);
        ticks(4);
        compareFrame();
        assert(core_farois(&memory, -1, 0) == sizeof(Save));
        fresh(m);
        assert(core_farois(&memory, 0, 0x4d000000 + sizeof(Save)) == 1 && page == Pause);
        assert(g.sea.cooldown == Reload - 4 && g.sea.defense == FinalTime - 7 && g.sea.visited == 7);
        press(512, 240);
        press(62, 311);
        assert(page == Field);
        press(974, 254);
        press(590, 535);
        press(692, 539);
        for (int j = 0; j < FinalTime && !g.won; j++) {
            ticks(1);
            if (j % 12 == 0 && !g.sea.cooldown) {
                press(62, 308);
                if (page == Target)
                    press(475, 527);
            }
        }
        printf("Frota %d: fim %d em %d tics, farol %d\n", m, g.won, g.tick, g.obj[0].hp);
        assert(g.won == 3 && page == End);
        dump("naval.raw");
    }
    fresh(0);
    assert(core_farois(&memory, -1, 0) == sizeof(Save));
    save.data.sea.destination = 5;
    save.checksum = check(save.data);
    assert(!restore(save));
}

static void checkExpansion() {
    fresh(0);
    press(80, 106);
    assert(page == Council);
    dump("obras.raw");
    press(700, 256);
    assert(page == Council && !placing); // Enfermaria bloqueada.
    press(500, 168);
    dump("avancos.raw");
    press(275, 250);
    assert(g.town.tier == 1 && g.bank.wood == 65 && g.bank.food == 120);
    press(274, 251);
    assert(g.bank.wood == 65); // Pesquisa unica.
    ticks(40);
    assert(g.tick == 0);
    press(716, 250);
    assert(g.town.tools && g.bank.gold == 20);
    press(280, 390);
    assert(g.town.forge && g.bank.gold == 0);
    press(780, 164);
    press(700, 250);
    assert(g.bank.food == 10 && g.bank.gold == 15);
    press(680, 396);
    assert(g.bank.wood == 75 && g.bank.gold == 0);
    press(235, 168);
    press(230, 245);
    assert(!page && placing == MILL && g.obj[focus].type == WORKER);
    press(590, 537);
    assert(ghost >= 0 && canBuild(ghost));
    int site = ghost;
    dump("obra.raw");
    press(475, 537);
    ticks(170);
    assert(blocks[site] >= People && g.obj[blocks[site]].type == MILL && !g.obj[blocks[site]].remaining);
    dump("vila.raw");
    for (int i = 2; i < People; i++)
        if (live(i))
            order(g.obj[i], Idle, -1);
    int before = g.bank.food;
    ticks(30);
    assert(g.bank.food == before + 6);
    g.bank = {350, 350, 350, 350};
    press(80, 110);
    press(650, 264);
    assert(placing == CLINIC);
    press(591, 538);
    site = ghost;
    assert(canBuild(site));
    int w = focus;
    press(473, 538);
    ticks(195);
    assert(blocks[site] >= People && !g.obj[blocks[site]].remaining);
    g.obj[w].hp = 30;
    ticks(10);
    assert(g.obj[w].hp == 36);
    press(69, 105);
    press(494, 170);
    press(668, 389);
    assert(g.town.tier == 2);
    press(665, 381);
    assert(!page && g.obj[0].training == BALLISTA);
    ticks(66);
    assert(g.obj[9].type == BALLISTA);
    dump("capital.raw");
    press(978, 389);
    assert(speed == 2);
    press(975, 390);
    assert(!speed);
    int now = g.tick;
    ticks(30);
    assert(g.tick == now);
    press(577, 548);
    press(686, 550);
    press(457, 548);
    press(577, 548);
    press(686, 550);
    assert(queued() == 5);
    int gold = g.bank.gold;
    press(577, 548);
    assert(queued() == 5 && g.bank.gold == gold);
    press(204, 437);
    assert(queued() == 4);
    dump("fila.raw");
    assert(core_farois(&memory, -1, 0) == sizeof(save));
    fresh(1);
    assert(restore(save) && g.town.tier == 2 && queued() == 4 && g.town.forge);
    page = Field;
    ticks(35);
    assert(queued() == 3 && g.obj[0].training == ARCHER);
    fresh(0);
    press(398, 40);
    assert(g.obj[focus].job == Gather && g.obj[g.obj[focus].target].type == GOLD);
    ticks(100);
    assert(g.bank.gold > 35);
    for (int m = 0; m < 3; m++) {
        fresh(m);
        for (int j = 0; j < 3; j++)
            recruit(GUARD);
        recruit(ARCHER);
        ticks(145);
        if (m > 0) {
            ticks(210);
            recruit(ARCHER);
            recruit(ARCHER);
            ticks(85);
        }
        press(64, 168);
        ticks(172);
        assert(control() == 1);
        dump("ponte.raw");
        ticks(3000);
        printf("Ponte %d: %d comboios, %d abates, fim %d em %d tics\n", m, g.town.dispatches, g.town.defeated,
               g.won, g.tick);
        assert(g.won == 2);
        compareFrame();
    }
}

int main(int argc, char **argv) {
    if (argc > 1) {
        FILE *f = fopen(argv[1], "rb");
        assert(f);
        size_t n = fread(&save, 1, sizeof(save), f);
        fclose(f);
        assert(n == legacySize + 8);
        assert(core_farois(&memory, 0, 0x4d000000 + n) == 1 && page == Pause);
        printf("Save 1.0 importado, mapa %d, tick %d, madeira %d\n", g.map, g.tick, g.bank.wood);
        page = 0;
    }
    assert(core_farois(&memory, 0, 0x4d000000) == 1);
    checkPresentation();
    checkSea();
    checkExpansion();
    fresh(0);
    assert(!core_farois(&memory, 0, 0));
    assert(core_farois(&memory, 0, 0x4d000000) == 1);
    dump("first.raw");
    page = 1;
    dump("pause.raw");
    page = 0;
    compareFrame();
    core_farois(&memory, (42 << 20) | point(950, 105), 0);
    core_farois(&memory, 42 << 20, 0);
    assert(g.zoom == 3);
    compareFrame();
    int a = point(300, 200);
    gesture(a, point(600, 200), 42);
    gesture(a, point(480, 200), 42);
    gesture(a, 0, 42);
    gesture(0, 0, 42);
    assert(g.zoom == 2 && !g.started);
    int cx = g.camX;
    gesture(a, 0, 42);
    gesture(point(200, 150), 0, 42);
    gesture(0, 0, 42);
    assert(g.camX == cx + 50 && !g.started);
    press(156, 540);
    assert(g.camX == 146 * W / 200 && g.camY == H / 2);
    fresh(0);
    for (int j = 0; j < 2; j++)
        press(sx(g.obj[4].at), sy(g.obj[4].at) - 23);
    assert(g.obj[2].sel && g.obj[3].sel && g.obj[4].sel && !g.obj[5].sel);
    fresh(0);
    int p = point(280, 220);
    for (int i = 0; i < 12; i++)
        gesture(p, 0, 42);
    gesture(point(750, 410), 0, 42);
    compareFrame();
    gesture(0, 0, 42);
    assert(g.obj[4].sel && g.obj[5].sel && g.obj[6].sel);
    dump("group.raw");
    press(970, 250);
    assert(focus == 0);
    press(585, 545);
    ticks(36);
    compareFrame();
    int limit;
    assert(population(limit) == 6 && g.bank.wood > 145 && g.bank.food > 140);
    assert(g.bank.gold == 25);
    press(805, 540);
    assert(g.obj[2].sel && g.obj[4].sel);
    press(595, 545);
    assert(placing == TOWER);
    int site = cell(12, 24);
    press(sx(site), sy(site));
    assert(ghost == site);
    compareFrame();
    press(469, 543);
    assert(!placing && blocks[site] >= People);
    for (int j = 0; j < 115; j++) {
        ticks(1);
        if (j % 7 == 0)
            compareFrame();
    }
    assert(g.obj[blocks[site]].remaining == 0 && g.bank.stone == 30);
    assert(core_farois(&save, -1, 0) == sizeof(Save));
    int tick = g.tick;
    fresh(1);
    assert(core_farois(&memory, 0, 0x4d000000 + sizeof(save)) == 1 && page == 1 && g.tick == tick &&
           g.map == 0);
    save.data.obj[2].at = -1;
    assert(!restore(save));
    save.checksum = check(save.data);
    assert(!restore(save));
    press(510, 240);
    press(966, 30);
    assert(page == 1);
    press(721, 320);
    press(500, 390);
    assert(page == 1);
    press(500, 390);
    assert(!page && g.map == 1);
    for (int m = 0; m < 3; m++) {
        fresh(m);
        assert(step(home + 2, fort, 2) >= 0);
        for (int i = 2; i < 7; i++)
            assert(live(i));
        g.started = 1;
        ticks(4800);
        assert(g.won == -1);
        compareFrame();
        printf("Mapa %d, sem defesa %d em %d tics\n", m, g.won, g.tick);
        fresh(m);
        for (int j = 0; j < 3; j++) {
            recruit(GUARD);
            ticks(40);
        }
        recruit(ARCHER);
        ticks(40);
        if (m == 2) {
            press(397, 32);
            ticks(400);
            press(70, 107);
            press(503, 169);
            press(276, 246);
            press(659, 387);
            assert(g.town.tier == 2);
            press(659, 387);
            ticks(70);
            recruit(BALLISTA);
            ticks(70);
        } else if (m > 0) {
            // Reforcos para enfrentar a torre e a guarda do bastiao.
            ticks(320);
            for (int j = 0; j < 3; j++)
                recruit(ARCHER);
            ticks(125);
        }
        press(950, 535);
        press(477, 535);
        ticks(1300);
        if (g.won != 1)
            printf("Combate: hp=%d tempo=%d fim=%d\n", g.obj[1].hp, g.tick, g.won);
        assert(g.won == 1);
        compareFrame();
        printf("Ataque %d, fim %d, rival %d, tics %d\n", m, g.won, g.obj[1].hp, g.tick);
    }
}
