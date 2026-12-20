#include "campaign.hpp"

enum Page {
    Title,
    Confirm,
    Brief,
    World,
    Town,
    Hero,
    Guide,
    Visit,
    Combat,
    Victory,
    Loss,
    Book,
    Pause,
    Academy,
    Arena,
    Roster
};
struct Slot {
    uint32_t magic, sequence;
    Campaign data;
    uint32_t check;
    uint32_t sum() const {
        uint32_t h = 2166136261u;
        auto p = (const uint8_t *)this;
        for (unsigned i = 0; i < sizeof(Slot) - 4; i++)
            h = (h ^ p[i]) * 16777619u;
        return h;
    }
};
static_assert(sizeof(Slot) == 180);
struct Adventure {
    Page page;
    Campaign c;
    uint32_t sequence, random;
    int target, mana, castRound, notice;
    bool active, dirty, error, freeBattle, exit;
    // Dois arquivos alternados. A gravacao interrompida preserva o anterior.
    void restore(const void *src, int bytes) {
        Slot slot;
        if (bytes != sizeof(slot))
            return;
        memcpy(&slot, src, sizeof(slot));
        if (slot.magic != 0x31484643 || slot.sum() != slot.check || slot.sequence <= sequence ||
            !slot.data.valid())
            return;
        c = slot.data;
        c.estimate();
        sequence = slot.sequence;
        active = true;
    }
    void save(void *dst) {
        Slot slot{0x31484643, sequence + 1, c, 0};
        slot.check = slot.sum();
        memcpy(dst, &slot, sizeof(slot));
        dirty = false;
    }
    void change(Page p) {
        page = p;
        notice = 0;
    }
    void begin(int n) {
        c.begin(n, ++random);
        active = dirty = true;
        change(Brief);
    }
    void enterWorld() {
        change(c.won ? Victory : c.patrol == 6 ? Loss : World);
        target = c.where;
    }
    void nextDay() {
        if (c.days >= c.deadline() || c.patrol == 6) {
            change(Loss);
            return;
        }
        c.day();
        dirty = true;
        target = c.where;
        notice = c.kingdom.currentDate.weekStart ? 3 : 0;
        if (c.patrol == 6)
            change(Loss);
        else if (c.danger() == c.where)
            change(Visit);
    }
    bool allowed(int i) const {
        if (unsigned(i) >= places)
            return false;
        int cost = c.marchCost(i);
        return cost >= 0 && cost <= c.army.hero.movePointsRemain && (c.where != c.danger() || i == c.where);
    }
    void fight() {
        game.reset(0, c.seed);
        for (int i = 0; i < 3; i++) {
            game.deploy(i, c.ally(i), c.army.squad.stacks[i].count);
            game.deploy(i + 3, foeId(c.chapter, i), c.foes(target, i));
            auto &a = game.all[i], &d = game.all[i + 3];
            a.unit.attack += c.army.hero.attack;
            a.unit.defense += c.army.hero.defense;
            d.unit.attack += 2 * c.chapter;
            d.unit.defense += c.chapter;
            if (target == last)
                d.unit.defense += 2;
            if ((c.chapter + target) % 2)
                d.pos.y = 5 - d.pos.y;
            if (target == 7 || target == 3)
                d.pos.x -= 2;
        }
        // As torres e a fortaleza estreitam a passagem no campo.
        if (target == last || locations[target].kind == Tower) {
            for (int y = 1; y < 5; y++) {
                if (y == 2 + c.chapter % 2)
                    continue;
                game.rocks[Pos{5 + (y & 1), y}.index()] = true;
            }
        }
        game.updateState();
        game.ready();
        mana = c.army.hero.mana;
        castRound = 0;
        freeBattle = false;
        change(Combat);
    }
    void arrive(bool fought) {
        c.army.hero.movePointsRemain -= c.marchCost(target);
        c.where = target;
        if (fought) {
            for (int i = 0; i < 3; i++)
                c.army.squad.stacks[i].count = game.all[i].count;
            c.army.hero.mana = mana;
            c.seed = game.seed;
        }
        c.reward(target, fought);
        dirty = true;
        enterWorld();
        if (locations[target].kind == Castle)
            change(Town);
    }
    int detour() const {
        if (allowed(target))
            return -1;
        int next = c.waypoint(target);
        return next != target && allowed(next) ? next : -1;
    }
    void travel() {
        if (!allowed(target))
            return;
        if (c.hostile(target))
            fight();
        else
            arrive(false);
    }
    void autoFight() {
        // Mesmo motor de regras do modo manual, sem esperar as animacoes.
        for (int step = 0; step < 2000 && game.phase != Over; step++) {
            if (game.phase == Ready)
                game.phase = Think;
            game.advance(2000);
        }
    }
    int spellCost(int i) const { return i == 0 ? 6 : i == 1 ? 4 : 8; }
    int strongest() const {
        int best = -1;
        for (int i = 3; i < 6; i++)
            if (game.all[i].count &&
                (best < 0 || game.all[i].effectiveHealth() > game.all[best].effectiveHealth()))
                best = i;
        return best;
    }
    int power() const { return 24 + c.army.hero.level() * 5 + c.army.hero.intelligence * 4; }
    void cast(int i) {
        int cost = spellCost(i);
        if (castRound == game.round || mana < cost)
            return;
        if (i == 0)
            game.all[strongest()].damageLoss(power());
        if (i == 1)
            for (int j = 0; j < 3; j++)
                game.all[j].unit.defense += 2;
        if (i == 2)
            for (int j = 3; j < 6; j++)
                if (game.all[j].count)
                    game.all[j].damageLoss(power() / 2);
        mana -= cost;
        castRound = game.round;
        game.updateState();
        game.ready();
        change(Combat);
    }
    void combatTap(int x, int y) {
        if (game.menu || game.phase == Over) {
            bool over = game.phase == Over;
            if (inside(x, y, 256, 382, 160, 68)) {
                if (freeBattle)
                    change(Title);
                else if (over && game.winner == 1) {
                    arrive(true);
                    if (page == World)
                        change(Hero);
                } else if (over) {
                    enterWorld();
                    change(Town);
                } else
                    enterWorld();
            } else if (inside(x, y, 432, 382, 160, 68)) {
                if (freeBattle)
                    game.reset(game.scenario, game.seed + 1);
                else
                    fight();
            } else if (inside(x, y, 608, 382, 160, 68)) {
                if (!over)
                    game.menu = false;
                else if (freeBattle)
                    game.reset((game.scenario + 1) % 4, game.seed + 1);
                else if (game.winner == 1)
                    arrive(true);
                else
                    enterWorld();
            }
            return;
        }
        if (game.phase == Ready && inside(x, y, 8, 4, 220, 56)) {
            change(Roster);
            return;
        }
        if (!freeBattle && game.phase == Ready && inside(x, y, 0, 502, 310, 98)) {
            change(Book);
            return;
        }
        game.tap(x, y);
    }
    void tap(int x, int y) {
        switch (page) {
        case Title:
            if (inside(x, y, 60, 205, 320, 62) && active)
                enterWorld();
            if (inside(x, y, 60, 282, 320, 62)) {
                if (active)
                    change(Confirm);
                else
                    begin(0);
            }
            if (inside(x, y, 60, 359, 320, 62))
                change(Arena);
            if (inside(x, y, 60, 436, 320, 62))
                exit = true;
            break;
        case Arena:
            if (inside(x, y, 390, 504, 244, 66))
                change(Title);
            for (int i = 0; i < 4; i++)
                if (inside(x, y, 42 + i % 2 * 478, 104 + i / 2 * 191, 460, 172)) {
                    game.reset(i, ++random);
                    freeBattle = true;
                    change(Combat);
                }
            break;
        case Roster:
            if (inside(x, y, 390, 514, 244, 66))
                change(Combat);
            break;
        case Confirm:
            if (inside(x, y, 270, 349, 225, 66))
                change(Title);
            if (inside(x, y, 525, 349, 225, 66))
                begin(0);
            break;
        case Brief:
            if (inside(x, y, 60, 455, 330, 66))
                enterWorld();
            break;
        case World:
            for (int i = 0; i < places; i++)
                if (inside(x, y, c.location(i).x - 45, c.location(i).y - 58, 90, 101)) {
                    target = i;
                    change(Visit);
                    return;
                }
            if (inside(x, y, 12, 516, 185, 72))
                change(Town);
            if (inside(x, y, 207, 516, 181, 72))
                change(Hero);
            if (inside(x, y, 400, 516, 171, 72))
                change(Guide);
            if (inside(x, y, 582, 516, 230, 72))
                nextDay();
            if (inside(x, y, 825, 516, 185, 72))
                change(Pause);
            break;
        case Visit:
            if (inside(x, y, 238, 386, 160, 70))
                enterWorld();
            else if (allowed(target)) {
                if (inside(x, y, 410, 386, 176, 70) && c.hostile(target)) {
                    fight();
                    autoFight();
                }
                if (inside(x, y, 598, 386, 188, 70))
                    travel();
            } else if (inside(x, y, 598, 386, 188, 70)) {
                int next = detour();
                if (next >= 0)
                    target = next;
                else if (c.army.hero.movePointsRemain < 700) {
                    enterWorld();
                    nextDay();
                }
            }
            break;
        case Academy:
            if (inside(x, y, 750, 506, 240, 70))
                change(Town);
            for (int i = 0; i < 3; i++)
                if (inside(x, y, 41 + i * 318, 390, 302, 68)) {
                    if (c.built(3 + i))
                        break;
                    if (!c.built(1))
                        notice = 4;
                    else if (c.promote(i)) {
                        dirty = true;
                        notice = 1;
                    } else
                        notice = 2;
                }
            break;
        case Town:
            if (inside(x, y, 528, 506, 205, 70)) {
                change(Academy);
                break;
            }
            if (inside(x, y, 750, 506, 240, 70)) {
                enterWorld();
                break;
            }
            for (int i = 0; i < 3; i++) {
                if (inside(x, y, 38, 153 + i * 104, 460, 92)) {
                    dirty = c.recruit(i);
                    notice = dirty ? 1 : 2;
                }
                if (inside(x, y, 525, 153 + i * 104, 458, 92)) {
                    dirty = c.build(i);
                    notice = dirty ? 1 : 2;
                }
            }
            break;
        case Hero:
            if (inside(x, y, 750, 506, 240, 70)) {
                enterWorld();
                break;
            }
            if (c.points)
                for (int i = 0; i < 3; i++)
                    if (inside(x, y, 540, 151 + i * 105, 420, 90)) {
                        c.points--;
                        dirty = true;
                        auto &h = c.army.hero;
                        if (i == 0)
                            h.attack++;
                        if (i == 1)
                            h.defense++;
                        if (i == 2) {
                            h.intelligence++;
                            c.estimate();
                            h.mana += 10;
                        }
                    }
            break;
        case Guide:
            for (int i = 0; i < 4; i++) {
                int goal = goals[c.chapter][i];
                if (goal >= 0 && inside(x, y, 40, 143 + i * 84, 490, 75)) {
                    target = goal;
                    change(Visit);
                }
            }
            if (c.danger() >= 0 && inside(x, y, 558, 143, 427, 195)) {
                target = c.danger();
                change(Visit);
            }
            if (inside(x, y, 750, 506, 240, 70))
                enterWorld();
            break;
        case Pause:
            if (inside(x, y, 252, 386, 160, 68)) {
                dirty = true;
                change(Title);
            }
            if (inside(x, y, 429, 386, 160, 68)) {
                dirty = true;
                enterWorld();
            }
            if (inside(x, y, 606, 386, 166, 68))
                enterWorld();
            break;
        case Combat:
            combatTap(x, y);
            break;
        case Book:
            for (int i = 0; i < 3; i++)
                if (inside(x, y, 213, 176 + i * 85, 598, 75))
                    cast(i);
            if (inside(x, y, 378, 445, 268, 66))
                change(Combat);
            break;
        case Victory:
            if (inside(x, y, 60, 455, 330, 66)) {
                if (c.chapter < 2)
                    begin(c.chapter + 1);
                else
                    change(Title);
            }
            break;
        case Loss:
            if (inside(x, y, 60, 455, 330, 66))
                begin(c.chapter);
            if (inside(x, y, 60, 374, 330, 66))
                change(Title);
            break;
        }
    }
};
static Adventure adv{};
