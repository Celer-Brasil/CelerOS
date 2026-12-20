#pragma once
namespace rv_display {
// Comandos de inventario independentes da posicao dos botoes da tela.
// O pedido continua sujeito as regras e ao inventario atual do Cosmos.
static int previousWeapon = -1;
static bool shortcut(unsigned which) {
    if (paused || page || state.summary || !state.actors || state.actor[0].hp <= 0)
        return false;
    auto &g = state.gear;
    if (which == 10 && hasRecall) {
        state.request = belt::Previous;
        return true;
    }
    if (which >= PairHot && which < PairHot + HotCount * HotCount) {
        int a = (which - PairHot) / HotCount, b = (which - PairHot) % HotCount;
        if (barSlot(a) < 0)
            return false;
        if (barSlot(b) < 0)
            b = a;
        if (a == b && !stacked(a))
            return false;
        state.request = PairHot + a * HotCount + b;
        return true;
    }
    int count = barCount();
    if (count >= 0 && (which < HotCount || which == 18 || which == 19)) {
        if (!count)
            return false;
        int key = int(which);
        if (which == 18 || which == 19) {
            int current = hasBelt ? state.bar.primary : hotKey(g.equipped);
            key = which == 18 ? (current + 1) % count : (std::max(0, current) + count - 1) % count;
        }
        int slot = barSlot(key);
        if (hasRecall && slot >= 0 && which < HotCount) {
            // Ao repetir o numero, o PC inverte a mao da arma, exceto para granadas.
            if (key == state.bar.primary && state.actor[0].offhand < 0 && barItem(key) >= 36)
                return false;
            state.request = belt::Activate + key;
            return true;
        }
        if (slot < 0 || (hasBelt ? key == state.bar.primary && state.actor[0].offhand < 0
                                 : slot == g.equipped && g.secondary < 0))
            return false;
        state.request = hasBelt ? belt::Select + key : SelectFirst + slot;
        return true;
    }
    if (which >= 12 && which < 12 + SpellCount) {
        int spell = which - 12;
        if (state.mode || !canCast(g.spell[spell]))
            return false;
        quickSpell = spell;
        state.request = CastSpell + spell;
        return true;
    }
    if (which == 11) {
        state.request = EmptyHands;
        return true;
    }
    if (which > 19)
        return false;
    for (int i = 0; i < g.count; i++) {
        int slot = i;
        if (which == 18 || which == 19) {
            int origin = g.equipped >= 0 ? g.equipped : (which == 18 ? -1 : 0);
            slot = (g.count + origin + (which == 18 ? i + 1 : -i - 1)) % g.count;
        }
        int item = g.item[slot];
        if (item >= 40 && item <= 43)
            continue;
        if (which < 10 && unsigned(slot) != which)
            continue;
        if (which == 10 && item != previousWeapon)
            continue;
        if (slot == g.equipped)
            continue;
        state.request = SelectFirst + slot;
        return true;
    }
    return false;
}
// Os seis bits sao os intents ja processados por Runtime::controls.
// O motor escolhe a lamina, controla o pavio e restaura a arma nas maos.
static int preferredGrenade;
struct ThrowOptions {
    int grenades[4]{}, blades = 0, types = 0;
    ThrowOptions() {
        const auto &g = state.gear;
        for (int i = 0; i < g.count; ++i) {
            int id = g.item[i];
            if (id >= 36 && id < 40) {
                if (++grenades[id - 36] == 1)
                    ++types;
            } else if (id >= 28 && id < 36)
                ++blades;
        }
    }
    int find(int start) const {
        for (int i = 0; i < 4; ++i)
            if (grenades[(start + i) % 4])
                return (start + i) % 4;
        return -1;
    }
};
static unsigned throwTouch(int x, int y) {
    if (gunGame() || paused || page || showScores || state.summary || !state.actors ||
        state.actor[0].hp <= 0 || x < 112 || x >= 176 || y < 80 || y >= 132)
        return 0;
    ThrowOptions available;
    int type = available.find(preferredGrenade);
    if (y < 106 && available.types > 1 && x >= 153) {
        preferredGrenade = available.find(type + 1);
        return 0;
    }
    if (state.gear.freeze || state.heldFuse)
        return 0;
    if (y < 106)
        return type >= 0 ? 1u << (14 + type) : 0;
    if (!available.blades)
        return 0;
    return 1u << (available.blades > 1 && x >= 153 ? 19 : 18);
}
static void throwButtons(bool stable) {
    if (gunGame() || state.actor[0].hp <= 0) {
        hud.throws.valid = false;
        return;
    }
    const ThrowOptions available;
    const int type = available.find(preferredGrenade);
    const int count = type >= 0 ? available.grenades[type] : 0;
    const bool blocked = state.gear.freeze || state.heldFuse;
    if (hud.throws.reuse(stable, 112, 175, 80, 131, type, count, available.types, available.blades, blocked,
                         state.keys & 0xfc000))
        return;
    constexpr const char *names[] = {"FORCE", "PED", "INTERF", "FLASH"};
    for (int i = 0; i < 2; ++i) {
        const int y = 81 + i * 26, n = i ? available.blades : count;
        const bool split = i ? n > 1 : available.types > 1;
        const bool active = state.keys & (i ? 0xc0000 : 0x3c000);
        panel(112, y, split ? 40 : 64, 24);
        const int x = split ? 114 : 117;
        label(x, y + 4, "LANCAR", n && !blocked ? Ice : Fog);
        label(x, y + 14,
              i       ? "LAMINA"
              : count ? names[type]
                      : "GRANADA",
              active          ? Gold
              : n && !blocked ? White
                              : Fog);
        if (split) {
            panel(154, y, 22, 24);
            if (i)
                label(159, y + 9, "X2", blocked ? Fog : Gold);
            else {
                line(162, y + 7, 167, y + 12, Ice);
                line(167, y + 12, 162, y + 17, Ice);
            }
        } else if (n)
            number(161, y + 9, n, Gold);
    }
}
static void movementButtons() {
    panel(112, 183, 76, 23);
    label(120, 191, state.silent ? "SILENCIOSO" : "SILENCIO", state.silent ? Ice : White);
    panel(112, 210, 76, 24);
    label(128, 217, "IMPULSO", state.gear.freeze || state.dashMs || !state.stamina ? Fog : Gold);
    int length = std::min(100, int(state.stamina)) * 68 / 100;
    rect(116, 229, 68, 2, Black);
    rect(116, 229, length, 2, state.dashMs ? Fog : Ice);
}
} // namespace rv_display
