#pragma once
namespace rv_display {
static unsigned leader() {
    unsigned best = 0;
    for (unsigned i = 1; i < state.actors; i++) {
        auto &a = state.actor[i], &b = state.actor[best];
        if (a.level > b.level || (a.level == b.level && a.kills > b.kills))
            best = i;
    }
    return best;
}
static int alternative() {
    auto &g = state.gear;
    const int current = shownWeapon(state.actor[0]);
    bool gun = current >= 28 || current < 0;
    for (int i = 0; i < g.count; i++)
        if (g.item[i] < 36 && (g.item[i] < 28) == gun)
            return i;
    return -1;
}
static void ranking(const ActorView &best) {
    panel(8, 119, 96, 47);
    label(15, 126, state.mode == GunFree ? "GUN GAME SOLO" : "GUN GAME TIMES", Ice);
    label(15, 140, "LIDER", Fog);
    number(80, 140, std::min(26, best.level + 1), Gold);
    label(15, 153, best.name, White);
}
static void nextGun() {
    panel(416, 60, 88, 50);
    if (state.warmup || state.gear.freeze) {
        label(423, 67, "INICIAL", Fog);
        icon(434, 78, 12);
        label(423, 98, "ELON", White);
    } else if (state.nextWeapon >= 0) {
        label(423, 67, "PROXIMA", Fog);
        icon(434, 78, state.nextWeapon);
        label(421, 98, itemName(state.nextWeapon), White);
    } else {
        label(422, 67, "NIVEL FINAL", Gold);
        icon(434, 78, 32);
        label(421, 98, "YELLOW DAGGER", White);
    }
}
static void progressTime(const ActorView &best) {
    if (state.warmup) {
        panel(181, 79, 150, 19);
        label(193, 85, "AQUECIMENTO", Ice);
        number(275, 85, state.warmup, White);
        label(301, 85, "S", White);
    } else if (best.level > state.lastLevel) {
        panel(165, 79, 182, 19);
        label(174, 85, "VENCEDOR", Gold);
        label(232, 85, best.name, White);
    }
}
static void progressButtons(int other) {
    auto &p = state.actor[0];
    panel(225, 267, 89, 26);
    panel(322, 267, 86, 26);
    if (other >= 0) {
        label(236, 277, state.gear.item[other] < 28 ? "ARMA" : "LAMINA", Ice);
    } else
        label(236, 277, "EQUIPADO", Fog);
    label(334, 277, "ARREMESSAR", p.weapon >= 28 && p.level < state.lastLevel ? Ice : Fog);
}
static void progressScores() {
    unsigned order[MaxBots]{};
    for (unsigned i = 0; i < state.actors; i++) {
        unsigned j = i;
        while (j) {
            auto &a = state.actor[i], &b = state.actor[order[j - 1]];
            if (a.level < b.level || (a.level == b.level && a.kills <= b.kills))
                break;
            order[j] = order[j - 1];
            --j;
        }
        order[j] = i;
    }
    rect(69, 60, 374, 202, Black);
    label(84, 70, state.summary ? "RESULTADO" : "GUN GAME", White, 2);
    label(84, 94, "JOGADOR", Fog);
    label(205, 94, "NIVEL", Fog);
    label(255, 94, "ARMA", Fog);
    label(356, 94, "ABATES", Fog);
    label(400, 94, "MORTES", Fog);
    for (unsigned i = 0; i < state.actors; i++) {
        auto &a = state.actor[order[i]];
        int y = 111 + 15 * i;
        if (!order[i])
            rect(78, y - 4, 356, 15, Steel);
        label(84, y, a.name, state.mode == GunFree ? (order[i] ? White : Gold) : a.team ? Ice : Gold);
        number(216, y, std::min(26, a.level + 1), Gold);
        label(255, y, a.hp > 0 ? itemName(shownWeapon(a)) : "ELIMINADO", a.hp > 0 ? White : Fog);
        number(364, y, a.kills, White);
        number(410, y, a.deaths, White);
    }
}
} // namespace rv_display
