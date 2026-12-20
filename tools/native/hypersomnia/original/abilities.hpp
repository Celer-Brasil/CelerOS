#pragma once
namespace rv_display {
static constexpr const char *spellNames[] = {"FURY OF THE AEONS", "ULTIMATE WRATH", "ELECTRIC TRIAD", "HASTE",
                                             "EXALTATION",        "ECHOES"};
static bool canCast(const Ability &s) {
    return s.learned && s.available && !s.wait && state.gear.energy >= s.energy;
}
static void spellPanel() {
    auto &g = state.gear;
    for (int i = 0; i < SpellCount; i++) {
        int x = 18 + 240 * (i % 2), y = 122 + 44 * (i / 2);
        auto &s = g.spell[i];
        bool active = s.learned ? canCast(s) : s.price && g.in_zone && s.price <= state.credits;
        rect(x, y, 235, 40, active ? Steel : 0x1084);
        icon(x + 1, y + 11, 46 + i);
        label(x + 48, y + 8, spellNames[i], s.learned ? Ice : White);
        label(x + 183, y + 8, "PE", Fog);
        number(x + 202, y + 8, s.energy, Ice);
        if (!s.learned) {
            if (s.price) {
                label(x + 48, y + 24, "COMPRAR", active ? Gold : Fog);
                cash(x + 112, y + 24, s.price, active ? Gold : Fog);
            } else
                label(x + 48, y + 24, "INDISPONIVEL", Fog);
        } else if (s.wait) {
            label(x + 48, y + 24, "RECARGA", Fog);
            number(x + 110, y + 24, s.wait, White);
        } else
            label(x + 48, y + 24,
                  active                ? "LANCAR"
                  : g.freeze            ? "EM PREPARACAO"
                  : s.energy > g.energy ? "SEM ENERGIA"
                                        : "SEM EFEITO",
                  active ? Gold : Fog);
    }
    label(24, 270, "ENERGIA", White);
    number(80, 270, g.energy, Ice);
    label(153, 270, "TOQUE EM UM FEITICO APRENDIDO PARA USAR", Fog);
}
static void quickBar(bool stable) {
    auto &g = state.gear;
    auto &p = state.actor[0];
    if (p.offhand >= 0) {
        panel(110, 59, 101, 20);
        label(114, 66, leftOnly(p) ? "MAO ESQUERDA" : itemName(p.offhand), Ice);
        if (!leftOnly(p) && p.offhand < 28)
            number(191, 66, energyGun(p.offhand) ? g.energy : p.offAmmo, energyGun(p.offhand) ? Ice : White);
    }
    if (state.mode == QuickTest)
        return;
    if (quickSpell < 0 || !g.spell[quickSpell].learned) {
        quickSpell = -1;
        for (int i = 0; i < SpellCount; i++)
            if (g.spell[i].learned) {
                quickSpell = i;
                break;
            }
    }
    if (hud.spells.reuse(stable, 416, 511, 60, 125, g.energy, quickSpell,
                         quickSpell >= 0 ? g.spell[quickSpell].wait : 0,
                         quickSpell >= 0 && canCast(g.spell[quickSpell])))
        return;
    panel(416, 60, 88, 31);
    label(426, 66, "FEITICOS", White);
    label(426, 79, "PE", Fog);
    number(452, 79, g.energy, Ice);
    if (quickSpell >= 0) {
        auto &s = g.spell[quickSpell];
        panel(416, 95, 88, 31);
        icon(416, 101, 46 + quickSpell);
        if (s.wait)
            number(472, 106, s.wait, Gold);
        else
            label(466, 106, canCast(s) ? "USAR" : "AGUARDE", canCast(s) ? Ice : Fog);
    }
}
static int spellAction(int x, int y) {
    if (x < 18 || x >= 498 || y < 122 || y >= 254)
        return page;
    int i = (y - 122) / 44 * 2 + (x - 18) / 240;
    auto &g = state.gear;
    auto &s = g.spell[i];
    if (s.learned) {
        quickSpell = i;
        if (canCast(s))
            state.request = CastSpell + i;
        return page = 0;
    }
    if (g.in_zone && s.price && s.price <= state.credits) {
        previousCash = state.credits;
        state.request = BuySpell + i;
        feedbackEnd = updates + 40;
        quickSpell = i;
    }
    return page;
}
} // namespace rv_display
