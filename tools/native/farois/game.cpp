// Farois - estrategia para Guition S31. Um passo da simulacao = 100 ms.
#include <stddef.h>
#include "aoe/terrain.hpp"
#include "aoe/resources.hpp"
#include "../common/celer_screen.h"
#ifndef HOST
#include "../runtime.c"
#else
#include <cstring>
#include <cstdio>
#endif
#include "art.inc"

using aoe::Resources;
using aoe::Terrain;
using aoe::TileType;
constexpr int N = 36, Count = N * N, Limit = 234, People = 64;
constexpr int Mid = 648, W = 1296, H = 648;
static int min2(int a, int b) {
    return a < b ? a : b;
}
static int max2(int a, int b) {
    return a > b ? a : b;
}
static int bound(int v, int a, int b) {
    return min2(max2(v, a), b);
}
static int mag(int x) {
    return x < 0 ? -x : x;
}
static int sq(int x) {
    return x * x;
}
static int col(int c) {
    return c % N;
}
static int row(int c) {
    return c / N;
}
static int dist(int a, int b) {
    return max2(mag(col(a) - col(b)), mag(row(a) - row(b)));
}
static int wx(int c) {
    return Mid + (col(c) - row(c)) * 18;
}
static int wy(int c) {
    return (col(c) + row(c)) * 9 + 9;
}
static int cell(int x, int y) {
    return (unsigned)x < N && (unsigned)y < N ? y * N + x : -1;
}
static int inverse(int x, int y) {
    return cell((x - Mid + 2 * y + 3600) / 36 - 100, (Mid - x + 2 * y + 3600) / 36 - 100);
}
constexpr int home = 24 * N + 9, fort = 8 * N + 25;
static uint32_t noise(uint32_t n) {
    n ^= n >> 16;
    n *= 0x7feb352d;
    n ^= n >> 15;
    n *= 0x846ca68b;
    return n ^ (n >> 16);
}

enum Job { Idle, Walk, Gather, Fight, Build, Assault };
struct Object {
    int type, at, hp, job, target, next, progress, cool, training, remaining, sel;
};
// Mantem o prefixo binario da versao 1.0 para importar as partidas do SD.
struct Expansion {
    int tier, tools, forge, queue[4], waiting;
    int escort, dispatches, patrol, defeated;
    int advance[People];
};
struct Voyage {
    int visited, port, destination, remaining, income, cooldown, defense;
};
struct State {
    Object obj[Limit];
    Resources bank;
    int camX, camY, zoom, map, tick, wave, bell, started, won;
    Expansion town;
    Voyage sea;
};
static State g{};
// Efeitos curtos de impacto nao fazem parte do salvamento.
struct Impact {
    int cell, tick, damage;
};
static Impact impacts[12];
static unsigned impactIndex;
static int speed = 1, tab;
enum Page { Field, Pause, Guide, End, Council, Chart, Target };
constexpr int EscortTime = 400;
static int crossing() {
    int x = g.map == 1 ? 19 : g.map == 2 ? 15 : 17;
    return cell(x, 33 - x);
}
static const char *tierName() {
    return g.town.tier == 2 ? "Capital" : g.town.tier ? "Porto" : "Vila";
}
static bool trainable(int k) {
    return (k >= WORKER && k <= ARCHER) || k == BALLISTA;
}
static int trainingTime(int k) {
    return k == BALLISTA ? 65 : 35;
}
static int workTime(int k) {
    return k == HOUSE ? 45 : k == MILL ? 55 : 75;
}
static aoe::tile_t land[Count];
static int blocks[Count], bridges[Count];
static int page, placing, ghost = -1, focus, notify, flash, spark = -1, ping, quit, beep, muted;
static const char *msg;
static bool live(int i) {
    return (unsigned)i < Limit && g.obj[i].hp > 0;
}
static bool unit(int i) {
    return i >= 2 && i < People;
}
static bool enemy(int i) {
    return i == 1 || g.obj[i].type == RAIDER || g.obj[i].type == WATCH;
}
static bool resource(int k) {
    return k >= TREE0 && k <= FOOD;
}
static bool soldier(int k) {
    return k == GUARD || k == ARCHER || k == BALLISTA;
}
static int radius(int k) {
    return k == PORT || k == CITADEL ? 1 : 0;
}
static int health(int k) {
    switch (k) {
    case MILL:
        return 200;
    case CLINIC:
        return 220;
    case BALLISTA:
        return 95;
    case WATCH:
        return 180;
    case PORT:
        return 850;
    case CITADEL:
        return 980;
    case TOWER:
        return 280;
    case HOUSE:
        return 180;
    case GUARD:
        return 120;
    case ARCHER:
        return 74;
    case WORKER:
        return 65;
    case RAIDER:
        return 86;
    default:
        return 160;
    }
}
static Resources price(int k) {
    switch (k) {
    case MILL:
        return {65, 0, 0, 10};
    case CLINIC:
        return {55, 0, 15, 0};
    case BALLISTA:
        return {60, 0, 25, 0};
    case WORKER:
        return {0, 35, 0, 0};
    case GUARD:
        return {0, 45, 10, 0};
    case ARCHER:
        return {30, 35, 0, 0};
    case HOUSE:
        return {55, 0, 0, 0};
    case TOWER:
        return {40, 0, 0, 35};
    default:
        return {};
    }
}
static void sound(int n) {
    if (!muted)
        beep = n;
}
static void say(const char *s, int tone = 2) {
    msg = s;
    notify = 30;
    sound(tone);
}
static void look(int c) {
    g.camX = wx(c);
    g.camY = wy(c);
}
static int sx(int c) {
    return 512 + (wx(c) - g.camX) * g.zoom;
}
static int sy(int c) {
    return 280 + (wy(c) - g.camY) * g.zoom;
}
static int atScreen(int x, int y) {
    return inverse(g.camX + (x - 512) / g.zoom, g.camY + (y - 280) / g.zoom);
}
static bool water(int c) {
    return Terrain::tile_type(land[c]) == TileType::water;
}
static bool freeTile(int c) {
    return c >= 0 && c < Count && blocks[c] < 0 && !water(c);
}
static void terrain() {
    aoe::Vector2dView<aoe::tile_t> grid(land, N);
    for (int i = 0; i < Count; i++) {
        int x = col(i), y = row(i), a = x - y, b = x + y - 33;
        int h = 15 + (int)(noise((a + 70) / 4 + g.map * 70) % 4);
        int cut = g.map == 0 ? 0 : g.map == 1 ? 4 : -4;
        bool sea = mag(b) > h || mag(a) > 29 || x < 1 || y < 1 || x > N - 2 || y > N - 2;
        bool strait = mag(a - cut) <= 2;
        bridges[i] = strait && (mag(b) <= 2 || (g.map && mag(b + (g.map == 1 ? 10 : -10)) <= 1));
        if (strait && !bridges[i])
            sea = true;
        if (dist(i, home) <= 5 || dist(i, fort) <= 5)
            sea = false;
        grid.at(x, y) = Terrain::tile_id(sea ? TileType::water : TileType::grass, noise(i + 545 * g.map) % 6);
        blocks[i] = -1;
    }
}
static void occupy(int i, int value) {
    Object &o = g.obj[i];
    int r = radius(o.type);
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++) {
            int c = cell(col(o.at) + x, row(o.at) + y);
            if (c >= 0)
                blocks[c] = value;
        }
}
static int add(int kind, int c) {
    if (!freeTile(c))
        return -1;
    int a = kind == PORT ? 0 : kind == CITADEL ? 1 : trainable(kind) || kind == RAIDER ? 2 : People;
    int b = a < 2 ? a + 1 : a == 2 ? People : Limit;
    while (a < b && live(a))
        ++a;
    if (a == b)
        return -1;
    if (unit(a))
        g.town.advance[a] = 0;
    Object &o = g.obj[a];
    o = {kind, c, health(kind), Idle, -1, -1, 0, 0, 0, 0, 0};
    if (!unit(a))
        occupy(a, a);
    return a;
}
static void clearSel() {
    for (auto &o : g.obj)
        o.sel = 0;
    focus = 0;
    placing = 0;
    ghost = -1;
}
static void selectOne(int i) {
    clearSel();
    if (live(i)) {
        focus = i;
        g.obj[i].sel = 1;
    }
}
static void order(Object &o, int job, int t) {
    o.job = job;
    o.target = t;
    o.cool = 0;
}
static int population(int &cap) {
    cap = 9;
    int n = 0;
    for (int i = 2; i < Limit; i++)
        if (live(i)) {
            if (unit(i) && !enemy(i))
                n++;
            if (g.obj[i].type == HOUSE && !g.obj[i].remaining)
                cap += 4;
        }
    cap = min2(cap, 38);
    return n;
}
static int nearby(int c, int r, int j = 0) {
    for (int d = r; d <= r + 4; d++)
        for (int k = 0; k <= d * 2; k++)
            for (int s = 0; s < 4; s++) {
                int side = (s + j) % 4;
                int a = cell(col(c) + (side < 2    ? k - d
                                       : side == 2 ? d
                                                   : -d),
                             row(c) + (side >= 2 ? k - d
                                       : side    ? d
                                                 : -d));
                if (!freeTile(a))
                    continue;
                int u = 2;
                while (u < People && (!live(u) || g.obj[u].at != a))
                    ++u;
                if (u == People)
                    return a;
            }
    return -1;
}
static bool sceneDirty;
static void mapPaint();
static void wound(int j, int damage);
// Cada ilha e visitada uma unica vez. O navio parte da ultima escala.
struct Route {
    const char *name;
    const char *reward;
    int ticks, wood, food, x;
};
constexpr Route routes[] = {{"Baía do Tesouro", "80 de madeira e 50 de ouro", 140, 0, 30, 400},
                            {"Recife Ametista", "3 de ouro a cada 5 segundos", 210, 35, 45, 665},
                            {"Forte do Sul", "Desbloqueia o canhão costeiro", 260, 55, 50, 948}};
constexpr int SailY = 578, FinalTime = 750, Reload = 300;
constexpr Resources fleetCost(80, 0, 45, 0);
static int selectedIsland, aim, follow, blast, burstTick;
static bool visited(int i) {
    return (g.sea.visited & (1 << i)) != 0;
}
static int berth(int port) {
    return port ? routes[port - 1].x : 240;
}
static int shipX() {
    auto &f = g.sea;
    if (!f.destination)
        return berth(f.port);
    int end = berth(f.destination);
    return end + (berth(f.port) - end) * f.remaining / routes[f.destination - 1].ticks;
}
static int islandX(int i) {
    return 512 + (routes[i].x - g.camX) * g.zoom;
}
static int islandY() {
    return 280 + (530 - g.camY) * g.zoom;
}
static int discovered() {
    return visited(0) + visited(1) + visited(2);
}
static void landingParty() {
    // Botes inimigos tentam desembarcar ao sul da vila.
    for (int i = 0; i < 3 + g.map; i++) {
        int origin = cell(15 + i % 3, 26 - i % 3);
        int j = add(RAIDER, nearby(origin, 1, i));
        if (j >= 0)
            order(g.obj[j], Assault, 0);
    }
    say("Desembarque ao sul! Proteja o farol.", 1);
}
static void sailTick() {
    auto &f = g.sea;
    if (f.cooldown)
        f.cooldown--;
    if (visited(1) && ++f.income == 50) {
        f.income = 0;
        g.bank.gold += 3;
    }
    if (f.destination) {
        if (--f.remaining == 0) {
            int k = f.destination - 1;
            f.visited |= 1 << k;
            f.port = f.destination;
            f.destination = 0;
            follow = 0;
            if (k == 0) {
                g.bank += Resources(80, 0, 50, 0);
                say("Tesouro recuperado! +80 madeira e +50 ouro", 5);
            }
            if (k == 1)
                say("Ametista rende 3 de ouro a cada 5 segundos", 5);
            if (k == 2)
                say("Canhão pronto! Use a mira contra invasores.", 5);
        }
        // Deslocamentos em passos curtos evitam refazer o terreno a cada quadro.
        if (follow && mag(g.camX - shipX()) > 115)
            g.camX = shipX();
    }
    if (f.defense) {
        if (f.defense == FinalTime || f.defense == 490 || f.defense == 240)
            landingParty();
        if (--f.defense == 0) {
            g.won = 3;
            page = End;
            sound(5);
        }
    }
}

static void fresh(int m) {
    burstTick = -100;
    follow = 0;
    g = State{};
    memset(impacts, 0, sizeof(impacts));
    speed = 1;
    tab = 0;
    g.map = m;
    g.zoom = 2;
    g.bell = 900;
    g.bank = {145, 185, 35, 65};
    look(home);
    g.camX += 33;
    g.camY -= 8;
    page = flash = quit = notify = 0;
    ping = 0;
    terrain();
    add(PORT, home);
    add(CITADEL, fort);
    int tree = add(TREE0, cell(5, 23)), food = add(FOOD, cell(9, 28));
    add(FOOD, cell(8, 28));
    add(GOLD, cell(12, 20));
    add(GOLD, cell(13, 20));
    add(STONE, cell(14, 25));
    add(STONE, cell(14, 26));
    add(HOUSE, cell(10, 21));
    add(HOUSE, cell(6, 25));
    int u = add(WORKER, cell(6, 26));
    order(g.obj[u], Gather, tree);
    u = add(WORKER, cell(9, 26));
    order(g.obj[u], Gather, food);
    add(WORKER, cell(11, 24));
    add(GUARD, cell(12, 22));
    add(ARCHER, cell(12, 23));
    for (int j = 0; j < 2 + m; j++) {
        int n = add(RAIDER, nearby(fort, 2, j));
        if (n >= 0)
            g.obj[n].cool = 5;
    }
    if (m > 0)
        add(WATCH, cell(22, 7));
    // Bosques e jazidas afastados da rota central de ataque.
    for (int j = 0; j < 382; j++) {
        unsigned h = noise(j + m * 2821 + 73);
        int c = h % Count;
        if (mag(row(c) + col(c) - 33) < 4 || dist(c, home) <= 4 || dist(c, fort) <= 3 || bridges[c] ||
            !freeTile(c))
            continue;
        int kind = (h / Count) % 14;
        int t = kind == 1 ? FOOD : kind == 2 ? STONE : kind == 3 ? GOLD : TREE0 + int((h >> 25) % 3);
        if (add(t, c) < 0)
            break;
    }
    selectOne(0);
    mapPaint();
}
// Busca em largura com fila fixa, recalculada apenas ao cruzar uma celula.
static int step(int from, int goal, int reach) {
    static int16_t seen[Count], q[Count];
    memset(seen, 0xff, sizeof(seen));
    int n = 1;
    q[0] = from;
    seen[from] = from;
    for (int j = 0; j < n; j++) {
        int a = q[j];
        if (dist(a, goal) <= reach)
            return seen[a];
        for (int s = 0; s < 8; s++) {
            static const int dx[] = {1, 0, -1, 0, 1, 1, -1, -1}, dy[] = {0, 1, 0, -1, 1, -1, 1, -1};
            int b = cell(col(a) + dx[s], row(a) + dy[s]);
            if (!freeTile(b) || seen[b] != -1)
                continue;
            if (s > 3 && (!freeTile(a + dx[s]) || !freeTile(a + N * dy[s])))
                continue;
            seen[b] = a == from ? b : seen[a];
            q[n++] = b;
        }
    }
    return -1;
}
static int victim(int i, int reach) {
    int id = -1, best = 9999;
    for (int j = 0; j < Limit; j++) {
        if (unit(i) && g.town.advance[i] >= 2 && (!unit(j) || dist(g.obj[j].at, crossing()) > 3))
            continue;
        if (!live(j) || enemy(j) == enemy(i) || resource(g.obj[j].type))
            continue;
        int d = dist(g.obj[i].at, g.obj[j].at) - radius(g.obj[j].type);
        int score = d + (unit(j) ? 0 : 2);
        if (d <= reach && score < best) {
            best = score;
            id = j;
        }
    }
    return id;
}
static void hit(int i, int j) {
    Object &a = g.obj[i];
    int t = a.type;
    if (a.cool)
        return;
    a.cool = t == ARCHER ? 10 : t == TOWER ? 9 : 12;
    int damage = t == BALLISTA ? (unit(j) ? 12 : 66)
                 : t == GUARD  ? 21
                 : t == WORKER ? 5
                 : t == TOWER  ? 23
                 : t == ARCHER ? 14
                 : t == WATCH  ? 8
                               : 11;
    if (t == BALLISTA)
        a.cool = 19;
    if (j == 1 && t != BALLISTA)
        damage = max2(2, damage / (2 + g.map / 2));
    if (g.town.forge && (soldier(t) || t == TOWER))
        damage += 5;
    wound(j, damage);
}
static void wound(int j, int damage) {
    auto &b = g.obj[j];
    impacts[impactIndex++ % 12] = {b.at, g.tick, damage};
    b.hp -= damage;
    if (j == 1 && b.hp <= 490 && b.hp + damage > 490) {
        for (int a = 0; a <= g.map; a++)
            add(RAIDER, nearby(fort, 2, a));
        say("O rival chamou a guarda do farol!", 1);
    }
    if (b.hp <= 0) {
        if (!unit(j))
            occupy(j, -1);
        if (j == 0 || j == 1) {
            g.won = j == 1 ? 1 : -1;
            page = 3;
            sound(j == 1 ? 5 : 1);
        } else if (enemy(j)) {
            g.town.defeated++;
            g.bank.gold += 4;
            sound(3);
        }
    }
}
static void harvest(Object &o, Object &r) {
    if (o.cool)
        return;
    int t = r.type;
    int n = min2(g.town.tools ? 8 : 5, r.hp);
    o.cool = 18;
    r.hp -= n;
    g.bank += Resources(t <= TREE2 ? n : 0, t == FOOD ? n : 0, t == GOLD ? n : 0, t == STONE ? n : 0);
    if (!r.hp) {
        sceneDirty = true;
        occupy(o.target, -1);
        int best = 10;
        o.job = Idle;
        for (int j = People; j < Limit; j++) {
            Object &p = g.obj[j];
            int d = dist(o.at, p.at);
            if (live(j) && d < best && (p.type == t || (p.type >= TREE0 && p.type <= TREE2 && t <= TREE2))) {
                order(o, Gather, j);
                best = d;
            }
        }
    }
}
static int queued() {
    return g.town.waiting + (g.obj[0].remaining > 0);
}
static void startTraining(int kind) {
    Object &b = g.obj[0];
    b.training = kind;
    b.remaining = trainingTime(kind);
}
static void cancelTraining() {
    auto &v = g.town;
    if (!queued())
        return;
    int k;
    if (v.waiting)
        k = v.queue[--v.waiting];
    else {
        k = g.obj[0].training;
        g.obj[0].training = g.obj[0].remaining = 0;
    }
    g.bank += price(k);
    g.bank.clamp();
    say("Última ordem cancelada. Recursos devolvidos.");
}
static int control() {
    bool ally = false, rival = false;
    for (int i = 2; i < People; i++)
        if (live(i) && dist(g.obj[i].at, crossing()) <= 2) {
            if (enemy(i))
                rival = true;
            else if (soldier(g.obj[i].type))
                ally = true;
        }
    return rival ? -1 : ally ? 1 : 0;
}
static void convoy() {
    auto &v = g.town;
    if (v.patrol)
        v.patrol--;
    int held = control();
    if (held != 1) {
        if (held < 0)
            v.escort = max2(0, v.escort - 1);
        return;
    }
    if (!v.patrol) {
        v.patrol = 300;
        for (int i = 0; i < 1 + g.map + v.dispatches; i++) {
            int j = add(RAIDER, nearby(fort, 2, i));
            if (j >= 0)
                order(g.obj[j], Walk, crossing());
        }
        say("Patrulha rival a caminho da ponte!", 1);
    }
    if (++v.escort >= EscortTime) {
        v.escort = 0;
        v.dispatches++;
        g.bank += Resources(30, 30, 20, 15);
        say("Comboio salvo! Chegaram ouro e provisões.", 4);
        if (v.dispatches == 3) {
            g.won = 2;
            page = End;
            sound(5);
        }
    }
}
static void simulate() {
    if (!g.started || page || !speed)
        return;
    g.tick++;
    sailTick();
    if (g.won)
        return;
    convoy();
    if (g.won)
        return;
    if (--g.bell == 0) {
        g.wave++;
        g.bell = max2(340, 840 - 45 * g.wave - 50 * g.map);
        for (int i = 0; i < min2(12, 2 + g.wave + g.map); i++) {
            int j = add(RAIDER, nearby(fort, 2, i));
            if (j < 0)
                break;
            order(g.obj[j], Assault, 0);
        }
        say("Saqueadores a caminho!", 1);
    }
    Object &base = g.obj[0];
    if (base.remaining > 0 && --base.remaining == 0) {
        if (add(base.training, nearby(home, 2)) < 0) {
            g.bank += price(base.training);
            say("Sem espaço no cais");
        } else
            say("Reforço pronto no farol", 4);
        base.training = 0;
        auto &v = g.town;
        if (v.waiting) {
            startTraining(v.queue[0]);
            --v.waiting;
            for (int i = 0; i < v.waiting; i++)
                v.queue[i] = v.queue[i + 1];
        }
    }
    for (int i = 2; i < Limit && !g.won; i++) {
        if (!live(i))
            continue;
        Object &o = g.obj[i];
        int k = o.type;
        if (o.cool)
            o.cool--;
        if (k == MILL && !o.remaining && g.tick % 30 == 0)
            g.bank.food += 6;
        if (k == CLINIC && !o.remaining && g.tick % 10 == 0) {
            for (int j = 2; j < People; j++)
                if (live(j) && !enemy(j) && dist(g.obj[j].at, o.at) <= 5) {
                    Object &patient = g.obj[j];
                    patient.hp = min2(health(patient.type), patient.hp + 6);
                }
        }
        if ((k == TOWER || k == WATCH) && !o.remaining) {
            int j = victim(i, k == WATCH ? 4 : 6);
            if (j >= 0)
                hit(i, j);
        }
        if (!unit(i))
            continue;
        if (o.next >= 0) {
            o.progress += k == BALLISTA ? 14 : k == RAIDER ? 17 : 22;
            if (o.progress >= 100) {
                if (freeTile(o.next))
                    o.at = o.next;
                o.next = -1;
                o.progress = 0;
            }
            continue;
        }
        int range = k == BALLISTA ? 7 : k == ARCHER ? 5 : 1;
        if (o.job == Assault || o.job == Idle) {
            int j = victim(i, k == WORKER ? 1 : k == BALLISTA ? 7 : k == ARCHER ? 6 : 4);
            if (j >= 0)
                order(o, Fight, j);
        }
        if (o.job == Fight && g.town.advance[i] >= 2 && live(o.target) &&
            dist(g.obj[o.target].at, crossing()) > 3)
            order(o, Walk, g.town.advance[i] - 2);
        if (o.job == Idle)
            continue;
        // Um indice liberado pode ser reutilizado por um reforco aliado.
        if (o.job != Walk &&
            (!live(o.target) || ((o.job == Fight || o.job == Assault) &&
                                 (enemy(i) == enemy(o.target) || resource(g.obj[o.target].type))))) {
            if (g.town.advance[i] >= 2 && soldier(k))
                order(o, Walk, g.town.advance[i] - 2);
            else if (g.town.advance[i] == 1 && soldier(k))
                order(o, Assault, 1);
            else if (k == RAIDER && g.wave)
                order(o, Assault, 0);
            else
                order(o, Idle, -1);
            continue;
        }
        int goal = o.job == Walk ? o.target : g.obj[o.target].at;
        int reach = o.job == Walk
                        ? 0
                        : radius(g.obj[o.target].type) + ((o.job == Fight || o.job == Assault) ? range : 1);
        if (dist(o.at, goal) <= reach) {
            if (o.job == Walk) {
                order(o, Idle, -1);
                continue;
            }
            Object &p = g.obj[o.target];
            if (o.job == Gather && resource(p.type))
                harvest(o, p);
            else if (o.job == Gather)
                order(o, Idle, -1);
            else if (o.job == Build) {
                if (p.remaining > 0 && --p.remaining == 0)
                    say("Construção concluída", 4);
                if (!p.remaining)
                    order(o, Idle, -1);
            } else
                hit(i, o.target);
        } else {
            o.next = step(o.at, goal, reach);
            if (o.next < 0) {
                order(o, Idle, -1);
                if (o.sel)
                    say("Caminho bloqueado", 1);
            }
        }
    }
    g.bank.clamp();
    if (!live(focus))
        selectOne(0);
}
static int px(const Object &o, bool y) {
    int p = y ? sy(o.at) : sx(o.at);
    if (o.next >= 0)
        p += ((y ? sy(o.next) : sx(o.next)) - p) * o.progress / 100;
    return p;
}
static void group(int kind, bool all = false) {
    int first = -1;
    for (int i = 2; i < People; i++) {
        Object &o = g.obj[i];
        if (!live(i) || (all ? !soldier(o.type) : o.type != kind))
            continue;
        if (first < 0) {
            first = i;
            selectOne(i);
        }
        o.sel = 1;
    }
    if (first < 0)
        say("Recrute no farol", 1);
    else
        sound(2);
}
static void recruit(int kind) {
    int cap, n = population(cap);
    if (!trainable(kind) || (kind == BALLISTA && g.town.tier < 2))
        return say("Requer Capital", 1);
    if (queued() >= 5)
        return say("Fila cheia. Toque no X para desfazer.", 1);
    if (n + queued() >= cap)
        return say("Construa mais casas", 1);
    if (!g.bank.can_afford(price(kind)))
        return say("Recursos insuficientes", 1);
    g.bank -= price(kind);
    if (queued())
        g.town.queue[g.town.waiting++] = kind;
    else
        startTraining(kind);
    g.started = 1;
    sound(4);
}
static void assign(int job, int target) {
    if (target < 0)
        return say("Destino bloqueado", 1);
    int n = 0;
    for (int i = 2; i < People; i++) {
        Object &o = g.obj[i];
        if (!live(i) || !o.sel || ((job == Gather || job == Build) && o.type != WORKER))
            continue;
        int dst = target;
        if (job == Walk && n) {
            // Espiral ao redor da bandeira. Cada soldado busca uma casa diferente.
            int capacity = 0;
            for (int ring = 1; ring <= 6 && dst == target; ring++)
                for (int u = -ring; u <= ring && dst == target; u++)
                    for (int v = -ring; v <= ring; v++) {
                        if (max2(mag(u), mag(v)) != ring)
                            continue;
                        int c = cell(col(target) + u, row(target) + v);
                        if (freeTile(c) && ++capacity == n) {
                            dst = c;
                            break;
                        }
                    }
        }
        g.town.advance[i] = (job == Assault);
        order(o, job, dst);
        n++;
    }
    if (!n)
        return say("Selecione uma unidade", 1);
    g.started = 1;
    spark = job == Walk ? target : g.obj[target].at;
    ping = 10;
    sound(job == Fight ? 1 : 3);
    if (job == Assault) {
        look(fort);
        say("Tropas avançando até o farol rival");
    }
}
static bool canBuild(int c) {
    if (!freeTile(c) || bridges[c] || dist(c, home) > 10 || mag(row(c) + col(c) - 33) <= 1)
        return false;
    for (int i = 2; i < People; i++)
        if (live(i) && (g.obj[i].at == c || g.obj[i].next == c))
            return false;
    return true;
}
static void build() {
    if (!canBuild(ghost))
        return say("Escolha solo livre perto do farol", 1);
    if (!g.bank.can_afford(price(placing)))
        return say("Recursos insuficientes", 1);
    if (step(g.obj[focus].at, ghost, 1) < 0)
        return say("Sem caminho para a obra", 1);
    int i = add(placing, ghost);
    if (i < 0)
        return say("Limite de construções", 1);
    g.bank -= price(placing);
    g.obj[i].remaining = workTime(placing);
    assign(Build, i);
    placing = 0;
    ghost = -1;
}
static void camera(int x, int y) {
    g.camX = bound(x, 120, W - 120);
    g.camY = bound(y, 130, H - 130);
}
static void zoom(int z, int x = 512, int y = 280) {
    if (z < 1 || z > 3)
        return;
    int u = g.camX + (x - 512) / g.zoom, v = g.camY + (y - 280) / g.zoom;
    g.zoom = z;
    camera(u - (x - 512) / z, v - (y - 280) / z);
}
static int picked(int x, int y) {
    int id = -1, best = 1000000;
    for (int i = 0; i < Limit; i++) {
        if (!live(i))
            continue;
        Object &o = g.obj[i];
        const Sprite &s = art[o.type];
        int w = max2(22, s.w * g.zoom / 2), h = max2(40, s.h * g.zoom);
        int dx = mag(x - px(o, false)), dy = px(o, true) - y;
        if (dx > w || dy < -10 || dy > h)
            continue;
        int score = (unit(i) ? 0 : 10000) + dx + mag(dy - h / 2);
        if (score < best) {
            best = score;
            id = i;
        }
    }
    return id;
}
static int lastPick = -1, twice;
static void groundTap(int x, int y) {
    int c = atScreen(x, y);
    if (placing) {
        ghost = c;
        if (!canBuild(c))
            say("Solo ocupado ou fora da vila", 1);
        else
            say("Confirme a posição na barra");
        return;
    }
    int id = picked(x, y);
    if (id >= 0) {
        Object &o = g.obj[id];
        if (unit(id) && !enemy(id)) {
            if (lastPick == id && twice > 0)
                group(o.type);
            else {
                selectOne(id);
                sound(2);
            }
            lastPick = id;
            twice = 350;
            return;
        }
        if (enemy(id)) {
            if (!unit(focus))
                group(GUARD, true);
            if (unit(focus))
                assign(Fight, id);
            return;
        }
        if (resource(o.type)) {
            if (g.obj[focus].type != WORKER) {
                int best = -1, d = 999;
                for (int j = 2; j < People; j++) {
                    Object &p = g.obj[j];
                    if (!live(j) || p.type != WORKER)
                        continue;
                    int cost = dist(p.at, o.at) + (p.job == Idle ? 0 : 64);
                    if (cost < d) {
                        d = cost;
                        best = j;
                    }
                }
                if (best < 0)
                    return say("Recrute um colono no farol", 1);
                selectOne(best);
            }
            assign(Gather, id);
            return;
        }
        if (id && o.remaining && g.obj[focus].type == WORKER) {
            assign(Build, id);
            return;
        }
        selectOne(id);
        sound(2);
        return;
    }
    if (freeTile(c) && unit(focus))
        assign(Walk, c);
    else if (c < 0 || !freeTile(c))
        say("Escolha um terreno livre", 1);
    else
        selectOne(0);
}
// Cada opcao alimenta o mesmo cartao no painel e o comando de toque.
struct Offer {
    int icon;
    const char *name, *detail;
    Resources cost;
    int requiresTier;
};
static Offer offer(int index) {
    if (tab == 0) {
        const Offer works[] = {{MILL, "Moinho", "6 alimentos a cada 3 s", price(MILL), 0},
                               {CLINIC, "Enfermaria", "Cura 6 por segundo em 5 casas", price(CLINIC), 1},
                               {HOUSE, "Casa", "Mais 4 vagas na vila", price(HOUSE), 0},
                               {TOWER, "Torre", "Protege até 6 casas", price(TOWER), 0}};
        return works[index];
    }
    if (tab == 1) {
        const Offer tech[] = {
            {PORT, "Fundar porto", "Abre comércio e enfermaria", {80, 65, 0, 0}, 0},
            {TOOLS, "Ferramentas", "Coleta de 5 para 8 por vez", {30, 0, 15, 0}, 0},
            {FORGE, "Forja", "Tropas e torres ganham 5 de dano", {0, 60, 20, 0}, 1},
            {CITADEL, "Erguer capital", "Libera balistas e conserta o farol", {0, 100, 0, 65}, 1}};
        if (index == 3 && g.town.tier == 2)
            return {BALLISTA, "Treinar balista", "Alcance 7. Forte contra edifícios", price(BALLISTA), 2};
        return tech[index];
    }
    const Offer trade[] = {{GOLD, "Vender madeira", "Receba 15 de ouro", {50, 0, 0, 0}, 1},
                           {GOLD, "Vender alimentos", "Receba 15 de ouro", {0, 50, 0, 0}, 1},
                           {STONE, "Comprar pedra", "Receba 40 de pedra", {0, 0, 15, 0}, 1},
                           {WOOD, "Comprar madeira", "Receba 40 de madeira", {0, 0, 15, 0}, 1}};
    return trade[index];
}
static bool researched(int k) {
    return (k == PORT && g.town.tier) || (k == TOOLS && g.town.tools) || (k == FORGE && g.town.forge);
}
static int builder(int destination) {
    int best = -1, score = 999;
    for (int i = 2; i < People; i++) {
        auto &o = g.obj[i];
        if (!live(i) || o.type != WORKER || o.job == Build)
            continue;
        int d = dist(o.at, destination) + (o.job == Idle ? 0 : 64);
        if (d < score) {
            score = d;
            best = i;
        }
    }
    return best;
}
static void quickGather(int r) {
    int worker = builder(home);
    if (worker < 0)
        return say("Recrute um colono ou termine a obra", 1);
    int best = -1, d = 999;
    for (int j = People; j < Limit; j++) {
        auto &o = g.obj[j];
        if (!live(j) || !(r == WOOD ? (o.type >= TREE0 && o.type <= TREE2) : o.type == r))
            continue;
        int cost = dist(o.at, g.obj[worker].at);
        if (cost < d && step(g.obj[worker].at, o.at, 1) >= 0) {
            d = cost;
            best = j;
        }
    }
    if (best < 0)
        return say("Nenhuma fonte acessível", 1);
    selectOne(worker);
    assign(Gather, best);
    look(g.obj[best].at);
    say("Colono enviado para coleta");
}
static void councilTap(int x, int y) {
    if (x >= 834 && y < 140) {
        page = Field;
        return;
    }
    if (x < 140 || x >= 884)
        return;
    if (y >= 139 && y < 201) {
        tab = (x - 140) / 248;
        sound(2);
        return;
    }
    if (y < 210 || y >= 462)
        return;
    int index = (x >= 512) + 2 * (y >= 336);
    Offer o = offer(index);
    if (researched(o.icon))
        return say("Já desenvolvido");
    if (o.requiresTier > g.town.tier)
        return say("Funde um porto em Avanços", 1);
    if (!g.bank.can_afford(o.cost))
        return say("Recursos insuficientes", 1);
    if (tab == 0) {
        int w = builder(home);
        if (w < 0)
            return say("Você precisa de um colono disponível", 1);
        selectOne(w);
        look(home);
        placing = o.icon;
        page = Field;
        return say("Toque em um losango verde ou use Sugerir");
    }
    if (o.icon == BALLISTA) {
        selectOne(0);
        page = Field;
        recruit(BALLISTA);
        return;
    }
    g.bank -= o.cost;
    g.started = 1;
    if (tab == 2) {
        const Resources reward[] = {{0, 0, 15, 0}, {0, 0, 15, 0}, {0, 0, 0, 40}, {40, 0, 0, 0}};
        g.bank += reward[index];
        g.bank.clamp();
        return say("Troca concluída", 4);
    }
    if (o.icon == TOOLS)
        g.town.tools = 1;
    if (o.icon == FORGE)
        g.town.forge = 1;
    if (o.icon == PORT)
        g.town.tier = 1;
    if (o.icon == CITADEL) {
        g.town.tier = 2;
        g.obj[0].hp = health(PORT);
    }
    say("Avanço concluído!", 5);
}
static void suggestSite() {
    int best = -1, score = 99999;
    for (int c = 0; c < Count; c++) {
        if (!canBuild(c) || c == ghost)
            continue;
        int x = sx(c), y = sy(c);
        if (x < 105 || x > 902 || y < 176 || y > 408)
            continue;
        int cost = mag(x - (placing == TOWER ? 768 : 231)) + mag(y - 330);
        for (int i = 0; i < Limit; i++)
            if (live(i) && !unit(i) && !resource(g.obj[i].type) && dist(c, g.obj[i].at) < 3)
                cost += 240;
        if (cost < score && step(g.obj[focus].at, c, 1) >= 0) {
            score = cost;
            best = c;
        }
    }
    ghost = best;
    if (best < 0)
        say("Mova o mapa até a vila e tente de novo", 1);
    else
        say("Confirme a posição ou toque em outro local");
}
static void escortOrder() {
    group(GUARD, true);
    if (!soldier(g.obj[focus].type))
        return;
    assign(Walk, crossing());
    look(crossing());
    // Guarnecer a rota e uma ordem persistente, sem perseguir a base rival.
    for (int i = 2; i < People; i++)
        if (g.obj[i].sel && live(i))
            g.town.advance[i] = 2 + g.obj[i].target;
    say("Defenda a ponte por 40 s para passar um comboio");
}

static void openChart(int k) {
    follow = 0;
    page = Chart;
    if (k < 0) {
        k = g.sea.destination ? g.sea.destination - 1 : 0;
        if (!g.sea.destination)
            while (k < 2 && visited(k))
                k++;
    }
    selectedIsland = k;
    sound(2);
}
static void chartTap(int x, int y) {
    auto &f = g.sea;
    if (x >= 870 && y < 142) {
        page = Field;
        return;
    }
    if (y >= 149 && y < 371 && x >= 104 && x < 920) {
        selectedIsland = (x - 104) / 272;
        sound(2);
        return;
    }
    if (y < 395 || y > 480)
        return;
    if (x < 343) {
        if (x >= 115) {
            page = Field;
            g.zoom = 2;
            camera(routes[selectedIsland].x, 510);
        }
        return;
    }
    if (x < 666 || x > 919)
        return;
    if (f.destination) {
        page = Field;
        follow = 1;
        g.zoom = 2;
        camera(shipX(), 510);
        return;
    }
    if (f.defense) {
        page = Field;
        look(home);
        return;
    }
    if (f.visited == 7) {
        if (!g.bank.can_afford(fleetCost))
            return say("Faltam recursos para armar a frota", 1);
        g.bank -= fleetCost;
        f.defense = FinalTime;
        page = Field;
        look(home);
        say("Defenda a vila por 75 segundos!", 5);
        return;
    }
    if (visited(selectedIsland))
        return say("Ilha aliada. Escolha outro destino.");
    if (selectedIsland && !g.town.tier)
        return say("Funde um porto em Conselho > Avanços", 1);
    auto &r = routes[selectedIsland];
    Resources provision(r.wood, r.food, 0, 0);
    if (!g.bank.can_afford(provision))
        return say("Faltam provisões para a viagem", 1);
    g.bank -= provision;
    g.started = 1;
    f.destination = selectedIsland + 1;
    f.remaining = r.ticks;
    page = Field;
    follow = 1;
    g.zoom = 2;
    camera(shipX(), 510);
    say("Velas ao vento! Toque no farol para voltar.", 4);
}
static bool inShot(int i, int c) {
    return live(i) && g.obj[i].type == RAIDER && dist(g.obj[i].at, c) <= 2;
}
static int hitsAt(int c) {
    int n = 0;
    for (int i = 2; i < People; i++)
        if (inShot(i, c))
            n++;
    return n;
}
static int localThreat() {
    int closest = -1, range = 7;
    for (int i = 2; i < People; i++) {
        if (!live(i) || !enemy(i))
            continue;
        int d = dist(g.obj[i].at, home);
        if (d < range) {
            closest = i;
            range = d;
        }
    }
    return closest;
}
static void targetCannon() {
    if (g.sea.cooldown)
        return say("Canhão recarregando", 1);
    int best = -1;
    for (int i = 2; i < People; i++)
        if (live(i) && g.obj[i].type == RAIDER) {
            int c = g.obj[i].at;
            if (dist(c, home) > 12 && dist(c, crossing()) > 3)
                continue;
            int score = hitsAt(c) * 32 - dist(c, home);
            if (score > best) {
                best = score;
                aim = c;
            }
        }
    if (best < 0)
        return say("Nenhum invasor perto da vila ou da ponte");
    page = Target;
    look(aim);
    sound(4);
}
static void aimTap(int x, int y) {
    if (y < 480 && y >= 68) {
        int c = atScreen(x, y);
        if (c >= 0 && (dist(c, home) <= 12 || dist(c, crossing()) <= 3))
            aim = c;
        return;
    }
    if (y < 480)
        return;
    if (x >= 670) {
        page = Field;
        return;
    }
    if (x < 360 || !hitsAt(aim))
        return;
    for (int i = 2; i < People; i++)
        if (inShot(i, aim))
            wound(i, 90);
    g.sea.cooldown = Reload;
    blast = aim;
    burstTick = g.tick;
    page = Field;
    g.bank.clamp();
    say("Salva costeira!", 5);
}

static int pendingMap;
static void tap(int x, int y) {
    notify = 0;
    follow = 0;
    if (page == Chart)
        return chartTap(x, y);
    if (page == Target)
        return aimTap(x, y);
    if (page == Council)
        return councilTap(x, y);
    if (page) {
        if (page == 2) {
            page = g.won ? 3 : 1;
            return;
        }
        if (x < 236 || x > 788)
            return;
        if (y >= 212 && y < 282 && !g.won) {
            page = 0;
            return;
        }
        if (y >= 288 && y <= 352) {
            pendingMap = (pendingMap + (x < 512 ? 2 : 1)) % 3;
            flash = 0;
            sound(2);
        }
        if (y >= 362 && y < 428) {
            if (!flash && g.started && !g.won) {
                flash = 35;
                return;
            }
            fresh(pendingMap);
            lastPick = -1;
            return;
        }
        if (y >= 435 && y < 510)
            quit = 1;
        if (y >= 142 && y < 204) {
            if (x < 535)
                page = 2;
            else {
                muted = !muted;
                sound(2);
            }
        }
        return;
    }
    if (y < 68) {
        if (x >= 923) {
            page = 1;
            pendingMap = g.map;
            flash = 0;
        } else if (x >= 730) {
            int danger = localThreat();
            look(danger < 0 ? fort : g.obj[danger].at);
        } else if (x < 155) {
            page = Council;
            tab = 0;
        } else if (!placing && x < 599) {
            int icons[] = {WOOD, FOOD, GOLD, STONE};
            quickGather(icons[(x - 155) / 111]);
        } else if (!placing) {
            look(home);
            selectOne(0);
        }
        return;
    }
    if (x < 164 && y < 137) {
        page = Council;
        tab = 0;
        sound(2);
        return;
    }
    if (x < 164 && y >= 142 && y < 210) {
        escortOrder();
        return;
    }
    if (x < 164 && y >= 212 && y < 279) {
        openChart(-1);
        return;
    }
    if (x < 164 && y >= 282 && y < 350 && visited(2)) {
        targetCannon();
        return;
    }
    if (x >= 930 && y >= 355 && y <= 425) {
        speed = (speed + 1) % 3;
        say(speed == 2 ? "Tempo acelerado"
            : speed    ? "Tempo normal"
                       : "Planeje suas ordens e toque em Voltar");
        return;
    }
    if (queued() && x < 242 && y >= 411 && y < 480) {
        if (x >= 180)
            cancelTraining();
        else {
            selectOne(0);
            look(home);
        }
        return;
    }
    if (x >= 930 && y > 84 && y < 355) {
        int a = (y - 85) / 68;
        if (a == 0)
            zoom(g.zoom + 1);
        if (a == 1)
            zoom(g.zoom - 1);
        if (a == 2) {
            look(home);
            selectOne(0);
        }
        if (a == 3) {
            look(fort);
        }
        return;
    }
    if (y < 480) {
        if (!placing) {
            for (int i = 0; i < 3; i++)
                if (mag(islandX(i) - x) < max2(26, 45 * g.zoom) && y >= islandY() - 65 * g.zoom &&
                    y <= islandY() + 32) {
                    openChart(i);
                    return;
                }
        }
        groundTap(x, y);
        return;
    }
    if (x < 220)
        return;
    int k = g.obj[focus].type;
    if (x < 420) {
        look(g.obj[focus].at);
        return;
    }
    if (x >= 766) {
        group(WORKER, x >= 887);
        return;
    }
    int slot = (x - 420) / 115;
    if (placing) {
        if (slot == 0)
            build();
        if (slot == 1)
            suggestSite();
        if (slot == 2) {
            placing = 0;
            ghost = -1;
        }
    } else if (!focus)
        recruit(WORKER + slot);
    else if (k == WORKER && slot < 2) {
        int kind = slot ? TOWER : HOUSE;
        if (!g.bank.can_afford(price(kind)))
            return say("Recursos insuficientes", 1);
        placing = kind;
        ghost = -1;
        say("Escolha o local da obra ou toque em Sugerir");
    } else if (unit(focus)) {
        if (slot == 0)
            assign(Assault, 1);
        if (slot == 1) {
            assign(Walk, nearby(home, 2));
            look(home);
        }
        if (slot == 2) {
            for (int i = 2; i < People; i++)
                if (g.obj[i].sel) {
                    g.town.advance[i] = 0;
                    order(g.obj[i], Idle, -1);
                }
            sound(2);
        }
    } else if (slot == 0) {
        selectOne(0);
        look(home);
    }
}
struct Touch {
    int mode, x, y, x0, y0, camX, camY, base, age;
};
static Touch t;
static void gesture(int p, int q, int dt) {
    twice = max2(0, twice - dt);
    if (!p) {
        if (t.mode == 1 && mag(t.x - t.x0) + mag(t.y - t.y0) < 30)
            tap(t.x0, t.y0);
        if (t.mode == 3) {
            bool any = false;
            for (int i = 2; i < People; i++)
                if (live(i) && !enemy(i)) {
                    Object &o = g.obj[i];
                    int x = px(o, false), y = px(o, true) - g.zoom * 12;
                    if (x >= min2(t.x, t.x0) - 10 && x <= max2(t.x, t.x0) + 10 && y >= min2(t.y, t.y0) - 10 &&
                        y <= max2(t.y, t.y0) + 10) {
                        if (!any) {
                            selectOne(i);
                            any = true;
                        }
                        o.sel = 1;
                        if (o.type == WORKER)
                            focus = i;
                    }
                }
            if (any)
                sound(2);
            else
                say("Nenhuma unidade na área");
        }
        t.mode = 0;
        return;
    }
    int x = (p - 1) % 1024, y = (p - 1) / 1024;
    follow = 0;
    if (!t.mode)
        t = {(!page && x < 220 && y >= 480) ? 4 : 1, x, y, x, y, g.camX, g.camY, 0, 0};
    t.x = x;
    t.y = y;
    t.age += dt;
    if (page == Target && t.y0 >= 68 && t.y0 < 480) {
        // Deslizar ate o rodape jamais confirma o disparo.
        t.mode = 6;
        if (y >= 68 && y < 480)
            aimTap(x, y);
        return;
    }
    if (q && !page) {
        int a = (q - 1) % 1024, b = (q - 1) / 1024;
        int d = max2(mag(a - x), mag(b - y)) + min2(mag(a - x), mag(b - y)) / 2;
        if (t.mode != 5) {
            t.mode = 5;
            t.base = d;
        }
        if (mag(d - t.base) > 58) {
            zoom(g.zoom + (d > t.base ? 1 : -1), (a + x) / 2, (y + b) / 2);
            t.base = d;
        }
        return;
    }
    if (t.mode == 4) {
        camera((x - 10) * W / 200, (y - 490) * H / 100);
        return;
    }
    if (t.mode == 1 && !page && t.y0 >= 68 && t.y0 < 480 && t.x0 < 930) {
        if (mag(x - t.x0) + mag(y - t.y0) > 12)
            t.mode = 2;
        else if (t.age >= 375 && !placing) {
            t.mode = 3;
            sound(3);
        }
    }
    if (t.mode == 2)
        camera(t.camX + (t.x0 - x) / g.zoom, t.camY + (t.y0 - y) / g.zoom);
}
#include "view.hpp"

struct Save {
    uint32_t magic, checksum;
    State data;
};
static_assert(sizeof(Save) < 16384, "reserva do JS");
constexpr unsigned legacySize = offsetof(State, town);
constexpr unsigned previousSize = offsetof(State, sea);
static_assert(legacySize + 8 == 10356 && previousSize + 8 == 10660, "Formato dos saves anteriores");
static uint32_t check(const State &state, unsigned length = sizeof(State)) {
    auto s = (const uint8_t *)&state;
    uint32_t v = 2166136261u;
    for (unsigned i = 0; i < length; i++)
        v = (v ^ s[i]) * 16777619u;
    return v;
}
static bool restore(const Save &s) {
    const State &a = s.data;
    const auto &f = a.sea;
    if ((unsigned)f.visited > 7 || (unsigned)f.port > 3 || (unsigned)f.destination > 3 ||
        (unsigned)f.income >= 50 || (unsigned)f.cooldown > Reload || (unsigned)f.defense > FinalTime ||
        (f.defense && f.visited != 7) || (f.cooldown && !(f.visited & 4)) ||
        (f.port && !(f.visited & (1 << (f.port - 1)))) ||
        (f.destination ? (f.remaining < 1 || f.remaining > routes[f.destination - 1].ticks ||
                          (f.visited & (1 << (f.destination - 1))))
                       : f.remaining != 0))
        return false;
    if (s.magic != 0x334f5246 || s.checksum != check(a) || (unsigned)a.map > 2 || a.won || a.zoom < 1 ||
        a.zoom > 3 || a.obj[0].hp <= 0 || a.obj[1].hp <= 0 || a.obj[0].at != home || a.obj[1].at != fort ||
        a.obj[0].type != PORT || a.obj[1].type != CITADEL || a.bell < 1 || a.bell > 900)
        return false;
    const auto &v = a.town;
    for (int a : v.advance)
        if ((unsigned)a >= Count + 2)
            return false;
    if ((unsigned)v.tier > 2 || a.tick < 0 || a.tick > 1000000000 || a.wave < 0 || a.wave > 2000000 ||
        (unsigned)v.waiting > 4 || (unsigned)v.escort >= EscortTime || (unsigned)v.dispatches > 2 ||
        (v.waiting && !a.obj[0].remaining))
        return false;
    for (int j = 0; j < v.waiting; j++)
        if (!trainable(v.queue[j]))
            return false;
    if (a.obj[0].remaining && !trainable(a.obj[0].training))
        return false;
    for (int i = 0; i < Limit; i++) {
        auto &o = a.obj[i];
        if (o.hp <= 0)
            continue;
        if (o.hp > health(o.type) || (unsigned)o.type > BALLISTA || (unsigned)o.at >= Count || o.next < -1 ||
            o.next >= Count || o.progress < 0 || o.progress > 100 || o.job < Idle || o.job > Assault ||
            (unit(i) && !trainable(o.type) && o.type != RAIDER) ||
            (i >= People && !(resource(o.type) || o.type == HOUSE || o.type == TOWER || o.type == WATCH ||
                              o.type == MILL || o.type == CLINIC)) ||
            (o.job != Idle && (unsigned)o.target >= (unsigned)(o.job == Walk ? Count : Limit)))
            return false;
    }
    g = a;
    follow = 0;
    burstTick = -100;
    memset(impacts, 0, sizeof(impacts));
    terrain();
    g.bank.clamp();
    camera(g.camX, g.camY);
    for (int i = 0; i < Limit; i++)
        if (live(i) && !unit(i))
            occupy(i, i);
    mapPaint();
    selectOne(0);
    pendingMap = g.map;
    page = 1;
    return true;
}
static int elapsed;
static void synth(int16_t *pcm, int note) {
    int phase = 0;
    for (int i = 0; i < 3072; i++) {
        phase = (phase + 12 + note * 12 + (i > 1350 ? note * 4 : 0)) & 4095;
        pcm[i] = (mag(phase - 2048) - 1024) * (3072 - i) / 930;
    }
}
extern "C" __attribute__((aligned(4))) uint32_t core_farois(void *scratch, int cmd, uintptr_t arg) {
    Save &s = *(Save *)scratch;
    if (cmd == 0) {
        composed = false;
        if ((arg >> 24) != 0x4d)
            return 0;
        arg &= 0xffffff;
        // Buffer da tela separado da imagem do CLRN. Reserva inicial para som e save.
        frame = (C(*)[1024])((uint8_t *)scratch + 16384);
        bool old = arg == legacySize + 8 && s.magic == 0x314f5246;
        bool previous = arg == previousSize + 8 && s.magic == 0x324f5246;
        if ((old || previous) && s.checksum == check(s.data, arg - 8)) {
            if (old)
                s.data.town = {};
            s.data.sea = {};
            s.magic = 0x334f5246;
            s.checksum = check(s.data);
            arg = sizeof(s);
        }
        if (arg != sizeof(s) || !restore(s))
            fresh(0);
        return 1;
    }
    if (!frame)
        return 0;
    if (cmd == -1) {
        s.magic = g.won ? 0 : 0x334f5246;
        s.data = g;
        s.checksum = check(g);
        return sizeof(s);
    }
    if (cmd == -2) {
        quit = 0;
        page = g.won ? 3 : 0;
        say("Falha ao salvar no SD", 1);
        return 1;
    }
    if (cmd == -3 || cmd == -4) {
        CelerScreen *out = (CelerScreen *)arg;
        if (!out || out->w != 1024 || out->h != 600 || (!out->put && (!out->px || out->stride < 1024)))
            return 0;
        if (cmd == -3 || !composed)
            draw(out);
        else if ((out->flags & 3) != 1)
            presentRows(out);
        return 1;
    }
    static int refresh;
    int oldAim = aim, old = t.mode, wasX = g.camX, wasY = g.camY, wasZ = g.zoom;

    int dt = bound(cmd >> 20, 1, 200);
    gesture(cmd & 0xfffff, (int)arg, dt);
    refresh -= dt;
    bool redraw = !composed || oldAim != aim || (old && !t.mode) || t.mode == 3 || wasX != g.camX ||
                  wasY != g.camY || wasZ != g.zoom;
    elapsed += dt;
    while (elapsed >= 100) {
        if ((g.started && !page && speed) || notify == 1 || flash == 1 || ping)
            redraw = true;
        if (notify)
            notify--;
        if (flash)
            flash--;
        if (ping)
            ping--;
        simulate();
        if (speed == 2)
            simulate();
        elapsed -= 100;
    }
    if (!live(focus))
        selectOne(0);
    if (quit)
        return 2;
    bool probe = refresh <= 0;
    if (redraw || probe)
        refresh = 750;
    if (beep) {
        synth((int16_t *)scratch, beep);
        beep = 0;
        return 3;
    }
    // O painel pode ter sido usado pelo sistema durante uma pausa.
    return redraw ? 1 : probe ? 5 : 4;
}
