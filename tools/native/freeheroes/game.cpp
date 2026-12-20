// Vale da Aurora - batalha para o painel de 1024 x 600 da Guition.
#include "core/Battle.hpp"
#include "../common/celer_screen.h"
#ifdef HOST
#include <cstring>
#else
#include "../runtime.c"
#endif
#include "atlas.inc"
using namespace FreeHeroes::Core;
using Pos = BattlePosition;

static constexpr Unit troop[] = {{"Guarda", 4, 6, 8, 9, 25, 5, 0},
                                 {"Arqueira", 2, 3, 7, 4, 11, 6, 12},
                                 {"Ferreiro", 5, 8, 10, 10, 32, 3, 0},
                                 {"Lâmina", 3, 5, 9, 5, 17, 5, 0},
                                 {"Atiradora", 2, 4, 6, 3, 10, 4, 10},
                                 {"Colosso", 6, 9, 10, 9, 38, 3, 0},
                                 {"Paladino", 5, 7, 9, 11, 30, 5, 0, Unlimited},
                                 {"Geada", 2, 4, 8, 5, 13, 7, 14, Sharpshooter},
                                 {"Trovão", 6, 9, 11, 11, 36, 4, 0, FreeAttack},
                                 {"Tritão", 3, 5, 8, 5, 16, 6, 0, FreeAttack},
                                 {"Oráculo", 2, 4, 6, 4, 11, 4, 10, BattleMage},
                                 {"Couraça", 5, 8, 9, 10, 40, 3, 0, Unlimited},
                                 {"Brasa", 3, 5, 8, 6, 16, 6, 0, Pierce},
                                 {"Espectro", 2, 4, 6, 3, 10, 5, 12, Sharpshooter},
                                 {"Vulcão", 6, 9, 10, 9, 39, 4, 0, Scorch}};
static constexpr const char *perks[] = {"Sem habilidade especial",         "Contra-ataca sem limite",
                                        "Tiro pleno a qualquer distância", "Evita contra-ataques",
                                        "Dano pleno no corpo a corpo",     "Ignora metade da defesa",
                                        "Meio dano nos vizinhos do alvo"};
static constexpr const char *arenas[] = {"Vale verde", "Desafio do vale", "Maré sombria", "Fogo e cinzas"};
static int foeId(int chapter, int n) { return n + (chapter ? 6 + chapter * 3 : 3); }
static constexpr int numbers[] = {9, 14, 6, 11, 12, 5};
static constexpr Pos start[] = {{1, 3}, {0, 1}, {1, 5}, {10, 2}, {11, 0}, {10, 4}};
static int cx(Pos p) { return 63 + 78 * p.x + ((p.y & 1) ? 0 : 39); }
static int cy(Pos p) { return 192 + 54 * p.y; }
static int absval(int a) { return a < 0 ? -a : a; }
static bool inside(int x, int y, int left, int top, int w, int h) {
    return unsigned(x - left) < unsigned(w) && unsigned(y - top) < unsigned(h);
}
static Pos pick(int x, int y) {
    for (int i = 0; i < cells; i++) {
        Pos p{i % width, i / width};
        int dx = absval(x - cx(p)), dy = absval(y - cy(p));
        if (dx <= 39 && dy * 39 + dx * 18 <= 36 * 39)
            return p;
    }
    return {};
}

enum Phase { Ready, Think, Walk, Attack, Hit, Counter, Over };
struct Game : BattleManager {
    Phase phase;
    Plan plan;
    Pos selected;
    int timer, damage, response, inspect, scenario;
    bool menu;
    int portrait[stacks];
    void deploy(int i, int id, int n) {
        portrait[i] = id;
        all[i] = {troop[id], start[i], n, troop[id].maxHealth, troop[id].shots, {}};
    }
    void clearSelection() {
        selected = {};
        plan = {};
        inspect = -1;
    }
    void ready() {
        clearSelection();
        phase = winner ? Over : current() >= armySize ? Think : Ready;
        timer = 500;
    }
    void reset(int mode, uint32_t rng) {
        *this = {};
        scenario = mode;
        seed = rng ? rng : 1;
        for (int i = 0; i < stacks; i++) {
            int id = mode < 2 ? i : i < armySize ? i + 6 : foeId(mode - 1, i - armySize);
            constexpr int reinforcements[][3] = {{0, 0, 0}, {1, 1, 1}, {6, 6, 7}, {5, 4, 4}};
            int extra = i >= armySize ? reinforcements[mode][i - armySize] : 0;
            deploy(i, id, numbers[i] + extra);
        }
        startNewRound();
        updateState();
        ready();
    }
    // Escolha local da maquina: prioriza abate, depois dano e distancia.
    Pos choose() const {
        Pos result;
        int best = -10000;
        for (int i = 0; i < stacks; i++) {
            if (!all[i].count || !enemy(current(), i))
                continue;
            Plan p = approach(i);
            if (!finder.isValid(p.dest))
                continue;
            auto &s = all[current()];
            int score = -p.dest.hexDistance(all[i].pos) * 10;
            if (p.target >= 0) {
                score = 100 + 500 * s.count * s.unit.minDamage / all[i].effectiveHealth();
                if (all[i].shots)
                    score += 40;
            }
            if (score > best) {
                best = score;
                result = all[i].pos;
            }
        }
        return result;
    }
    void finish() {
        all[current()].roundState.finishedTurn = true;
        updateState();
        ready();
    }
    void commit() {
        phase = Walk;
        timer = finder.distanceTo(plan.dest) * 100;
        damage = response = 0;
    }
    bool advance(int dt) {
        if (menu || phase == Ready || phase == Over)
            return false;
        timer -= dt;
        if (timer > 0)
            return phase == Walk || phase == Attack;
        int i = current(), j = plan.target;
        switch (phase) {
        case Think:
            selected = choose();
            plan = findPlanMove(selected);
            if (finder.isValid(plan.dest))
                commit();
            else {
                doGuard();
                ready();
            }
            break;
        case Walk:
            all[i].pos = plan.dest;
            if (j < 0)
                finish();
            else {
                phase = Attack;
                timer = 240;
            }
            break;
        case Attack:
            damage = strike(i, j, plan.ranged);
            timer = 480;
            phase = Hit;
            break;
        case Hit:
            if (!plan.ranged && canRetaliate(i, j)) {
                all[j].roundState.retaliated = true;
                response = strike(j, i, false);
                phase = Counter;
                timer = 550;
            } else
                finish();
            break;
        case Counter:
            finish();
            break;
        default:
            break;
        }
        return true;
    }
    void tap(int x, int y) {
        if (inside(x, y, 940, 510, 80, 80)) {
            menu = true;
            return;
        }
        if (phase != Ready)
            return;
        if (inside(x, y, 620, 510, 150, 80)) {
            if (finder.isValid(plan.dest))
                clearSelection();
            else if (doWait())
                ready();
            return;
        }
        if (inside(x, y, 777, 510, 157, 80)) {
            if (finder.isValid(plan.dest))
                commit();
            else {
                doGuard();
                ready();
            }
            return;
        }
        if (y < 64 || y >= 502)
            return;
        Pos p = pick(x, y);
        // Aceita tambem a cabeca de uma tropa onde a casa acima esta vazia.
        if (findStack(p) < 0)
            for (auto &s : all)
                if (s.count && inside(x, y, cx(s.pos) - 31, cy(s.pos) - 55, 62, 52))
                    p = s.pos;
        if (selected == p && finder.isValid(plan.dest)) {
            commit();
            return;
        }
        selected = p;
        inspect = findStack(p);
        plan = findPlanMove(p);
    }
};
static Game game{};
static uint8_t *background;
#include "adventure.hpp"
// Uma janela de cena no SD. A area de save nunca e usada como imagem.
constexpr int saveOffset = 300 * 1024;
static int resident;
static int sceneId() {
    switch (adv.page) {
    case Combat:
    case Book:
    case Roster:
        return 2 + (adv.freeBattle ? std::max(0, game.scenario - 1) : adv.c.chapter);
    case World:
    case Visit:
    case Pause:
        return 1;
    default:
        return 0;
    }
}
static int sceneBytes() { return sceneId() == 0 ? 600 * 512 : 440 * 512; }
#include "view.hpp"

// Um gesto por contato. Arrasto longo, multitoque ou troca de turno cancela.
static int contact, refresh;
extern "C" __attribute__((aligned(4))) uint32_t core_battle(void *scratch, int cmd, uintptr_t arg) {
    if (cmd == -2) {
        if (!scratch)
            return 0;
        background = (uint8_t *)scratch;
        resident = -1;
        contact = refresh = 0;
        game.reset(0, arg);
        adv = {};
        adv.random = arg;
        return 1;
    }
    if (!background)
        return 0;
    auto storage = (uint8_t *)scratch + saveOffset;
    if (cmd == -7)
        return sceneId();
    if (cmd == -8) {
        resident = -1;
        if (arg != uintptr_t(sceneBytes()))
            return 0;
        uint32_t h = 2166136261u;
        for (uintptr_t n = 0; n < arg; n++)
            h = (h ^ background[n]) * 16777619u;
        if (h != sceneHash[sceneId()])
            return 0;
        resident = sceneId();
        return 1;
    }
    if (cmd == -4) {
        adv.restore(storage, int(arg));
        return 1;
    }
    if (cmd == -5) {
        adv.save(storage);
        return sizeof(Slot);
    }
    if (cmd == -6) {
        adv.error = !arg;
        if (arg)
            adv.sequence++;
        return 1;
    }
    if (cmd == -3) {
        if (resident != sceneId())
            return 0;
        auto out = (CelerScreen *)arg;
        if (!out || out->w != 1024 || out->h != 600 || (!out->put && (!out->px || out->stride < 1024)))
            return 0;
        draw(out);
        return 1;
    }
    bool redraw = false;
    if (arg) {
        if (!contact)
            contact = (int)arg;
        if (arg > 1024 * 600 ||
            (contact > 0 && (absval(int((arg - 1) & 1023) - ((contact - 1) & 1023)) > 18 ||
                             absval(int((arg - 1) / 1024) - (contact - 1) / 1024) > 18)))
            contact = -1;
    } else {
        if (contact > 0) {
            adv.tap((contact - 1) % 1024, (contact - 1) / 1024);
            redraw = true;
        }
        contact = 0;
    }
    int dt = std::clamp(cmd, 0, 120);
    Phase old = game.phase;
    if (adv.page == Combat && game.advance(dt))
        redraw = true;
    if (old != game.phase && contact)
        contact = -1;
    if (adv.dirty)
        return 3 + ((adv.sequence + 1) & 1);
    if (adv.exit)
        return 2;
    refresh -= dt;
    if (!redraw && refresh > 0)
        return 0;
    refresh = 1200;
    return 1;
}
