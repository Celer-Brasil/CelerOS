// Campanha original de tres capitulos. A persistencia so inclui o reino,
// nunca ponteiros da biblioteca, contatos ou o estado transitorio do desenho.
#include "core/Adventure.hpp"
enum Site { Castle, Mine, Obelisk, Camp, Chest, Grove, Tower, Fort };
constexpr int places = 15, last = 14;
struct Location {
    int x, y;
    Site kind;
};
constexpr Location locations[places] = {
    {86, 303, Castle}, {172, 154, Mine},    {183, 425, Grove}, {275, 283, Camp},    {361, 419, Chest},
    {390, 162, Tower}, {471, 313, Obelisk}, {553, 434, Camp},  {557, 175, Castle},  {657, 302, Mine},
    {723, 151, Tower}, {737, 424, Chest},   {815, 295, Camp},  {885, 438, Obelisk}, {938, 157, Fort}};
constexpr int roads[][2] = {{0, 1},  {0, 2},   {0, 3},   {1, 3},   {2, 3},   {3, 4},  {3, 5}, {4, 6},
                            {4, 7},  {5, 6},   {5, 8},   {6, 7},   {6, 8},   {7, 9},  {8, 9}, {9, 10},
                            {9, 11}, {10, 12}, {11, 12}, {11, 13}, {12, 13}, {12, 14}};
constexpr int invasion[] = {14, 12, 9, 7, 4, 3, 0};
constexpr const char *chapters[] = {"O vale verde", "A travessia", "A coroa de cinzas"};
constexpr const char *mission[] = {"Tome a Torre Oeste e vença na Cidadela Rubra.",
                                   "Tome as duas torres e liberte Pedra Alta antes da cidadela.",
                                   "Tome as duas torres e recupere o Tesouro Real antes da cidadela."};
constexpr const char *names[] = {"Aurora",          "Mina do vale", "Bosque antigo", "Posto do lobo",
                                 "Caravana",        "Torre oeste",  "Fonte celeste", "Acampamento",
                                 "Pedra Alta",      "Mina do rio",  "Torre leste",   "Tesouro real",
                                 "Guarda de ferro", "Fonte lunar",  "Cidadela rubra"};
constexpr int price[] = {75, 55, 105};
constexpr int growth[] = {5, 7, 3};
constexpr ResourceAmount buildingCost[] = {{400, 2}, {550, 4}, {700, 5}};
constexpr ResourceAmount academyCost[] = {{450, 2}, {550, 3}, {500, 2}};
constexpr int goals[][4] = {{5, 14, -1, -1}, {5, 8, 10, 14}, {5, 10, 11, 14}};
struct Campaign {
    AdventureKingdom kingdom;
    AdventureArmy army;
    int chapter, where, cleared, buildings, stock[3], points, relics, patrol, days, won;
    uint32_t seed;
    bool owns(int i) const { return cleared & (1 << i); }
    bool built(int i) const { return buildings & (1 << i); }
    // Bits 3..5 preservam o layout dos arquivos de campanha da versao 0.2.
    int ally(int n) const { return built(3 + n) ? n + 6 : n; }
    ResourceAmount promotionCost(int n) const {
        auto cost = academyCost[n];
        cost.gold -= relics * 35;
        return cost;
    }
    bool promote(int n) {
        if (!built(1) || built(3 + n) || !kingdom.currentResources.spend(promotionCost(n)))
            return false;
        buildings |= 1 << (3 + n);
        estimate();
        return true;
    }
    int danger() const { return patrol < 0 ? -1 : invasion[patrol]; }
    int deadline() const { return 22 - 2 * chapter; }
    Location location(int i) const {
        Location l = locations[i];
        if (chapter == 1)
            l.y = 585 - l.y;
        if (chapter == 2) {
            constexpr int route[] = {0, 2, 1, 3, 5, 4, 6, 8, 7, 9, 11, 10, 12, 14, 13};
            l.x = locations[route[i]].x;
            l.y = locations[route[i]].y;
        }
        return l;
    }
    bool roadOpen(int a, int b) const {
        if (chapter == 1)
            return !(a == 0 && b == 3) && !(a == 6 && b == 8) && !(a == 10 && b == 12);
        if (chapter == 2)
            return !(a == 0 && b == 3) && !(a == 5 && b == 8) && !(a == 6 && b == 7);
        return true;
    }
    bool locked(int i) const {
        if (i == last)
            for (int goal : goals[chapter])
                if (goal >= 0 && goal != last && !owns(goal))
                    return true;
        return false;
    }
    // Primeiro trecho de uma rota futura. A viagem continua exigindo
    // controle de cada local intermediario em marchCost.
    int waypoint(int to) const {
        if (where == danger() || to == where)
            return where;
        if (locked(to))
            for (int goal : goals[chapter])
                if (goal >= 0 && !owns(goal)) {
                    to = goal;
                    break;
                }
        int queue[places] = {where}, first[places] = {}, tail = 1;
        first[where] = -1;
        for (int head = 0; head < tail; head++) {
            int a = queue[head];
            for (auto &r : roads) {
                if (!roadOpen(r[0], r[1]))
                    continue;
                int b = r[0] == a ? r[1] : r[1] == a ? r[0] : -1;
                if (b < 0 || first[b] || (b == last && b != to))
                    continue;
                first[b] = a == where ? b + 1 : first[a];
                if (b == to)
                    return first[b] - 1;
                queue[tail++] = b;
            }
        }
        return -1;
    }
    bool hostile(int i) const {
        if (unsigned(i) >= places)
            return false;
        Site kind = locations[i].kind;
        return i == danger() || (!owns(i) && (kind == Camp || kind == Tower || kind == Fort));
    }
    int strength(int i) const {
        int rank = i == last       ? 11
                   : i == danger() ? 6
                   : i == 3        ? 2
                   : i == 5        ? 4
                   : i == 7        ? 5
                   : i == 10       ? 7
                                   : 8;
        return rank + 2 * chapter + days / 7;
    }
    int foes(int i, int n) const {
        int rank = strength(i);
        if (n == 0)
            return rank + 2 + (i == 7 ? 4 : 0);
        if (n == 1)
            return rank + (locations[i].kind == Tower ? 4 : 0);
        return (rank + 1) / 2 + (i == last ? 2 : 0);
    }
    int marchCost(int to) const {
        if (to == where)
            return 0;
        if (locked(to))
            return -1;
        int dist[places] = {}, queue[places], tail = 1;
        dist[where] = 1;
        queue[0] = where;
        for (int head = 0; head < tail; head++) {
            int a = queue[head];
            for (auto &road : roads) {
                if (!roadOpen(road[0], road[1]))
                    continue;
                int b = road[0] == a ? road[1] : road[1] == a ? road[0] : -1;
                if (b < 0 || dist[b])
                    continue;
                if (b == to)
                    return dist[a] * 700;
                dist[b] = dist[a] + 1;
                if (owns(b) && b != danger())
                    queue[tail++] = b;
            }
        }
        return -1;
    }
    void estimate() {
        for (int i = 0; i < 3; i++)
            army.squad.stacks[i].speed = troop[ally(i)].speed;
        AdventureEstimation::calculateSquadSpeed(army.squad);
        AdventureEstimation::calculateHeroStatsAfterSquad(army.hero, army.squad);
        army.hero.estimated.manaRegenAbs = built(2) ? 6 : 3;
    }
    void begin(int index, uint32_t rng) {
        auto hero = army.hero;
        int items = relics, unspent = points;
        *this = {};
        seed = rng ? rng : 1;
        chapter = index;
        where = 0;
        cleared = 1;
        days = 1;
        patrol = 0;
        kingdom.currentResources = {750, 4};
        kingdom.dayIncome = {110, 1};
        kingdom.weekIncome = {250, 2};
        for (int i = 0; i < 3; i++) {
            army.squad.stacks[i] = {numbers[i] + index * 2, troop[i].speed};
            stock[i] = growth[i];
        }
        if (index) {
            army.hero = hero;
            relics = items;
            points = unspent;
        } else
            army.hero.intelligence = 2;
        estimate();
        army.hero.mana = army.hero.estimated.maxMana;
        AdventureEstimation::calculateDayStart(army.hero);
    }
    bool recruit(int i) {
        auto &count = army.squad.stacks[i].count;
        if (!stock[i] || count >= 99 || !kingdom.currentResources.spend({price[i], 0}))
            return false;
        stock[i]--;
        count++;
        return true;
    }
    bool build(int i) {
        if (built(i) || !kingdom.currentResources.spend(buildingCost[i]))
            return false;
        buildings |= 1 << i;
        if (i == 0)
            kingdom.dayIncome.gold += 100;
        if (i == 1)
            for (int j = 0; j < 3; j++)
                stock[j] += growth[j];
        if (i == 2) {
            army.hero.intelligence++;
            estimate();
            army.hero.mana = army.hero.estimated.maxMana;
        }
        return true;
    }
    void day() {
        days++;
        kingdom.nextDay();
        estimate();
        AdventureEstimation::calculateDayStart(army.hero);
        if (kingdom.currentDate.weekStart)
            for (int i = 0; i < 3; i++)
                stock[i] += growth[i] * (built(1) ? 2 : 1);
        if (patrol >= 0 && days % 3 == 0 && patrol < 6)
            patrol++;
    }
    void reward(int i, bool combat) {
        auto &hero = army.hero;
        int level = hero.level();
        if (combat) {
            hero.experience += 600 + strength(i) * 60;
            kingdom.currentResources += {300, 2};
            if (i == danger())
                patrol = -1;
        }
        if (!owns(i)) {
            cleared |= 1 << i;
            switch (locations[i].kind) {
            case Mine:
                kingdom.dayIncome.gold += 90;
                break;
            case Grove:
                kingdom.dayIncome.wood += 2;
                kingdom.currentResources.wood += 4;
                break;
            case Castle:
                kingdom.dayIncome.gold += 120;
                break;
            case Chest:
                kingdom.currentResources.gold += 450;
                if (i == 4)
                    hero.attack++;
                else
                    hero.defense++;
                relics++;
                break;
            case Obelisk:
                hero.mana = hero.estimated.maxMana;
                hero.experience += 450;
                break;
            default:
                break;
            }
        }
        points += hero.level() - level;
        if (i == last)
            won = 1;
    }
    bool valid() const {
        if (chapter < 0 || chapter > 2 || where < 0 || where >= places || !(cleared & 1) || !owns(where) ||
            patrol < -1 || patrol > 6 || days < 1 || days > deadline() || won < 0 || won > 1 ||
            kingdom.currentResources.gold < 0 || kingdom.currentResources.gold > 50000 ||
            kingdom.currentResources.wood < 0 || kingdom.currentResources.wood > 500)
            return false;
        if (buildings < 0 || buildings > 63 || (buildings > 7 && !built(1)) || points < 0 || points > 12 ||
            relics < 0 || relics > 6 || cleared < 0 || cleared >= (1 << places) || won != int(owns(last)) ||
            kingdom.currentDate.month != 1 || kingdom.currentDate.week != 1 + (days - 1) / 7 ||
            kingdom.currentDate.day != 1 + (days - 1) % 7 || kingdom.dayIncome.gold < 0 ||
            kingdom.dayIncome.gold > 1000 || kingdom.dayIncome.wood < 0 || kingdom.dayIncome.wood > 8 ||
            kingdom.weekIncome.gold != 250 || kingdom.weekIncome.wood != 2)
            return false;
        for (int n : stock)
            if (n < 0 || n > 100)
                return false;
        int total = 0;
        for (auto &s : army.squad.stacks) {
            if (s.count < 0 || s.count > 99 || s.speed <= 0 || s.speed > 10)
                return false;
            total += s.count;
        }
        auto &h = army.hero;
        return total && h.intelligence >= 2 && h.intelligence <= 24 && h.attack >= 0 && h.attack <= 24 &&
               h.defense >= 0 && h.defense <= 24 && h.mana >= 0 && h.mana <= 240 && h.experience >= 0 &&
               h.experience < 100000 && h.movePointsRemain >= 0 && h.movePointsRemain <= 2000;
    }
};
