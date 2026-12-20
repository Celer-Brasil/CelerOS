#pragma once
#include "inventory_page.hpp"
namespace rv_display {
static int page, quickSpell;
// Amplifier Arm e Blunaz consomem eletricidade pessoal no gun_system.
static bool energyGun(int id) { return id == 10 || id == 13; }
static bool secondMode;
// -2 equipa, -1 aguarda a origem, 0..9 aguardam o destino.
static int arranging = -2;
static int barCount() {
    const int count = state.gear.hotCount();
    return hasBelt && count >= 0 ? std::min(int(state.bar.count), int(HotCount)) : count;
}
static int barSlot(int key) {
    if (key < 0 || key >= barCount())
        return -1;
    return hasBelt ? state.bar.buttons[key].slot : state.gear.hotSlot(key);
}
static int barItem(int key) {
    int slot = barSlot(key);
    return slot < 0 ? -1 : hasBelt ? state.bar.buttons[key].item : state.gear.item[slot];
}
static bool stacked(int key) { return hasBelt && barSlot(key) >= 0 && state.bar.buttons[key].copies > 1; }
// A ordem fisica da mochila pode mudar entre dois quadros do mesmo gesto.
struct BagDrag {
    int page, x, y, source, target, deaths;
    unsigned round;
    bool warmup, moving;
    EquipmentView gear;
    belt::Bar bar;
};
static BagDrag drag;
static bool canDrag() {
    return (page == 5 || page == 6) && arranging == -2 && !secondMode && !paused && !state.summary &&
           state.actors && state.actor[0].hp > 0 && state.gear.count <= MaxCarry && barCount() >= 2;
}
static void checkDrag() {
    if (!drag.page)
        return;
    auto &g = state.gear;
    auto &old = drag.gear;
    if (!canDrag() || page != drag.page || drag.round != state.round || drag.warmup != !!state.warmup ||
        drag.deaths != state.actor[0].deaths || g.count != old.count || g.hotCount() != old.hotCount() ||
        __builtin_memcmp(g.item, old.item, g.count) ||
        (hasBelt && __builtin_memcmp(&drag.bar, &state.bar, sizeof drag.bar))) {
        drag.page = 0;
        return;
    }
    for (int i = 0; i < g.hotCount(); ++i)
        if (g.hotSlot(i) != old.hotSlot(i))
            drag.page = 0;
}
static int hotKey(int slot, int id = -1) {
    auto &g = state.gear;
    if (slot >= 0 && slot < g.count)
        id = g.item[slot];
    for (int key = 0; key < barCount(); ++key) {
        int pos = barSlot(key);
        if (pos < 0)
            continue;
        if (slot == pos)
            return key;
        int item = barItem(key);
        if (item >= 28 && item < 40 && id == item)
            return key;
    }
    return -1;
}
static unsigned pending, feedbackEnd;
static int previousCash;
// No painel direto a imagem da loja continua valida enquanto seus dados
// nao mudam. O relogio de simulacao e a leitura do toque continuam normais.
struct ShopSnapshot {
    int page, credits, fps, hp, ammo, weapon, round, left, right, feedback, team, second, level, x, y, cursor,
        order, mode, warmup, result, source, target;
    unsigned char gear[sizeof(EquipmentView) + sizeof(belt::Bar)];
};
static ShopSnapshot previous;
static backpack::Page bagItems;
static bool detailedBag;
static unsigned bagStep;
static bool inBag() { return page == 5 || page == 6; }
static unsigned bagCount() { return detailedBag ? bagItems.total : state.gear.count; }
// A consulta usa o servico apenas entre passos. O desenho paralelo le a
// ultima pagina completa, correspondente ao quadro que esta na tela.
static int openBag(unsigned offset) {
    backpack::Page next{};
    next.offset = offset;
    auto read = [&]() {
        return hasCamera && ext.call(ext.io.ctx, backpack::Read, &next) == backpack::Version;
    };
    bool ok = read();
    if (ok && offset && offset >= next.total) {
        next.offset = 0;
        ok = read();
    }
    if (!ok) {
        next = {};
        next.offset = offset && state.gear.count > 12 ? 12 : 0;
    }
    if (detailedBag != ok || __builtin_memcmp(&bagItems, &next, sizeof next)) {
        if (bagItems.offset != next.offset)
            drag.page = 0;
        previous.page = 0;
    }
    detailedBag = ok;
    bagItems = next;
    bagStep = updates;
    return page = next.offset ? 6 : 5;
}
static void updateBag() {
    if (inBag() && bagStep != updates && state.actors && state.actor[0].hp > 0 && !state.summary)
        openBag(bagItems.offset);
}
static int turnBag(bool forward) {
    const unsigned total = bagCount();
    if (total <= backpack::Cells)
        return page;
    unsigned offset = bagItems.offset;
    if (forward)
        offset = offset + backpack::Cells < total ? offset + backpack::Cells : 0;
    else
        offset = offset ? offset - backpack::Cells : (total - 1) / backpack::Cells * backpack::Cells;
    return openBag(offset);
}
static bool unchanged(CelerScreen &out) {
    bool visible = ready && page && !paused && !state.summary && state.actor[0].hp > 0;
    if (!visible || !(out.flags & 1) || !out.px) {
        previous.page = 0;
        return false;
    }
    auto &p = state.actor[0];
    ShopSnapshot current{page,
                         state.credits,
                         fps,
                         p.hp,
                         p.ammo,
                         p.weapon,
                         int(state.round),
                         int(state.score[0]),
                         int(state.score[1]),
                         feedbackEnd > updates ? (state.credits < previousCash ? 2 : 1) : 0,
                         p.team,
                         secondMode,
                         p.level,
                         p.x / 4,
                         p.y / 4,
                         pointer,
                         arranging,
                         int(state.mode),
                         int(!!state.warmup),
                         int(state.result),
                         drag.page && drag.moving ? drag.source : -1,
                         drag.page && drag.moving ? drag.target : -1,
                         {}};
    __builtin_memcpy(current.gear, &state.gear, sizeof state.gear);
    __builtin_memcpy(current.gear + sizeof state.gear, &state.bar, sizeof state.bar);
    bool same = !(out.flags & 2) && panelCache.px == out.px && panelCache.stride == out.stride &&
                !__builtin_memcmp(&current, &previous,
                                  __builtin_offsetof(ShopSnapshot, gear) + sizeof current.gear) &&
                sameSight(); // A luz nas margens do inventario muda mesmo com a camera parada.
    previous = current;
    return same;
}

// A unica arma pode estar na mao esquerda. O painel nao deve indicar
// maos livres nem mudar a mao que recebe o comando de disparo.
static bool leftOnly(const ActorView &a) { return a.weapon < 0 && a.offhand >= 0; }
static int shownWeapon(const ActorView &a) { return leftOnly(a) ? a.offhand : a.weapon; }
static int shownAmmo(const ActorView &a) { return leftOnly(a) ? a.offAmmo : a.ammo; }
static const char *itemName(int i) {
    if (i < 0 || i > BombId)
        return "MAOS LIVRES";
    switch (i) {
    case 29:
        return "RAPIER";
    case 38:
        return "INTERFERENCE";
    case 40:
    case 41:
        return "MOCHILA";
    case 42:
        return "KIT DESARME";
    case 43:
        return "ARMADURA";
    case AmmoId:
        return "MUNICAO";
    case BombId:
        return "BOMBA";
    default:
        return guns[i];
    }
}
static void cash(int x, int y, int value, Ink color) {
    char buf[6] = {};
    int n = 5;
    value = std::clamp(value, 0, 99999);
    do {
        buf[--n] = char('0' + value % 10);
        value /= 10;
    } while (value);
    label(x, y, buf + n, color);
}
static int gridCell(int x, int y) {
    if (x < 18 || x >= 498 || y < 122 || y >= 262)
        return -1;
    return (x - 18) / 160 + (y - 122) / 35 * 3;
}
static int bagKey(int x, int y) {
    int i = gridCell(x, y);
    return i < 0 || unsigned(i) + bagItems.offset >= bagCount()
               ? -1
               : hotKey(i + int(bagItems.offset), detailedBag ? bagItems.rows[i].item : -1);
}
static bool beginDrag(int x, int y) {
    if (!canDrag())
        return false;
    int source = bagKey(x, y);
    if (source < 0)
        return false;
    drag = {page,           x,     y,          source,   -1, state.actor[0].deaths, state.round,
            !!state.warmup, false, state.gear, state.bar};
    return true;
}
static void moveDrag(int x, int y) {
    if (!drag.page)
        return;
    int dx = x - drag.x, dy = y - drag.y;
    if (!drag.moving && dx * dx + dy * dy < 64)
        return;
    drag.moving = true;
    int key = bagKey(x, y);
    if (x >= 18 && x < 498 && y >= 264 && y < 289)
        key = (x - 18) / 48;
    drag.target = key != drag.source && barSlot(key) >= 0 ? key : -1;
}
static int inventoryIndex(int slot) {
    if (inBag()) {
        if (detailedBag)
            return bagItems.offset + slot < bagItems.total ? bagItems.rows[slot].item : -1;
        slot += bagItems.offset;
        return slot < state.gear.count ? state.gear.item[slot] : -1;
    }
    if (page == 1)
        return slot;
    if (page == 2)
        return 12 + slot;
    if (page == 3)
        return 24 + slot;
    if (page == 4 && slot < 9)
        return 36 + slot;
    return -1;
}
static void equipmentBar(bool stable) {
    auto &g = state.gear;
    if (!state.mode && !hud.store.reuse(stable, 0, 111, 119, 145, !!state.warmup, !!g.freeze, g.time,
                                        g.in_zone, state.credits)) {
        panel(8, 119, 96, 27);
        if (state.warmup || (g.freeze && !g.time))
            label(15, 129, "LOJA FECHADA", Fog);
        else {
            label(15, 129, "LOJA", g.in_zone ? Gold : Fog);
            cash(50, 129, state.credits, White);
        }
        if (g.time > 0)
            number(87, 129, g.time, Ice);
    }
    if (state.carrier == 0) {
        panel(8, 150, 96, 19);
        label(15, 156, "COM A BOMBA", Gold);
    }
    if (g.freeze > 0) {
        panel(177, 79, 158, 19);
        label(192, 85, "INICIO EM", Ice);
        number(256, 85, g.freeze, White);
        label(284, 85, "S", White);
    }
}
static void icon(int x, int y, int id) {
    prepare(x, y, 48, 18);
    for (int j = 0; j < 18; j++)
        for (int i = 0; i < 48; i++)
            if (auto c = icons[id][j][i])
                frame[y + j][x + i] = c;
}
} // namespace rv_display
#include "abilities.hpp"
#include "progression.hpp"
namespace rv_display {
static void shop() {
    auto &g = state.gear;
    bool bag = inBag();
    bool moving = bag && drag.page && drag.moving;
    rect(12, 59, 488, 235, Black);
    label(23, 70, bag ? "INVENTARIO" : page == 7 ? "FEITICOS" : "LOJA", White, 2);
    if (bag && bagCount() > backpack::Cells) {
        rect(157, 65, 46, 23, Steel);
        label(168, 73, "ANT", Ice);
        number(211, 73, 1 + bagItems.offset / backpack::Cells, White);
        label(232, 73, "DE", Fog);
        number(250, 73, (bagCount() + 11) / backpack::Cells, White);
        rect(276, 65, 48, 23, Steel);
        label(287, 73, "PROX", Ice);
    } else if (state.mode) {
        label(163, 73, state.mode == QuickTest ? "TESTE" : "GUN GAME", Ice);
    } else {
        label(163, 73, "SALDO", Fog);
        cash(202, 73, state.credits, Gold);
        if (!bag && feedbackEnd > updates)
            label(264, 73, state.credits < previousCash ? "COMPRA OK" : "RECUSADA",
                  state.credits < previousCash ? Ice : Red);
        else if (!bag) {
            if (state.warmup || (g.freeze && !g.time))
                label(264, 73, "AGUARDE INICIO", Fog);
            else if (!g.time)
                label(264, 73, "TEMPO ESGOTADO", Red);
            else if (!g.in_zone)
                label(264, 73, "FORA DA ZONA", Red);
            else {
                label(264, 73, "COMPRA", Ice);
                number(313, 73, g.time, White);
                label(333, 73, "S", Ice);
            }
        }
    }
    if (state.mode && !moving)
        label(22, 102,
              state.mode == QuickTest ? "TOQUE NO ITEM PARA EQUIPAR" : "TOQUE NA ARMA OU LAMINA PARA EQUIPAR",
              Fog);
    if (bag && detailedBag && bagCount() <= backpack::Cells) {
        number(254, 73, bagCount(), Ice);
        label(272, 73, bagCount() == 1 ? "ITEM" : "ITENS", Fog);
    }
    if (bag && barCount() >= 2) {
        rect(332, 65, 82, 23, arranging == -2 ? Steel : Gold);
        label(349, 73, arranging == -2 ? "ORDENAR" : "CANCELAR", arranging == -2 ? Ice : Black);
    }
    label(444, 73, "FECHAR", Red);
    if (moving) {
        int id = barItem(drag.source);
        rect(18, 94, 476, 23, Steel);
        icon(24, 96, id);
        label(80, 102, itemName(id), White);
        label(210, 102, "ATALHO", Fog);
        number(258, 102, (drag.source + 1) % 10, Gold);
        if (drag.target >= 0) {
            label(290, 102, "SOLTE PARA TROCAR COM", White);
            number(430, 102, (drag.target + 1) % 10, Ice);
        } else
            label(290, 102, "SOLTE PARA CANCELAR", Fog);
    } else if (!state.mode) {
        const char *tabs[] = {"ARMAS 1", "ARMAS 2", "ARMAS 3", "EQUIPAMENTO", "FEITICOS", "MOCHILA"};
        int active = bag ? 5 : page == 7 ? 4 : page - 1;
        for (int i = 0; i < 6; i++) {
            rect(18 + i * 80, 94, 76, 23, i == active ? Gold : Steel);
            label(23 + i * 80, 102, tabs[i], i == active ? Black : White);
        }
    }
    if (page == 7) {
        spellPanel();
        return;
    }
    for (int i = 0; i < 12; i++) {
        int id = inventoryIndex(i);
        if (id < 0)
            continue;
        int x = 18 + 160 * (i % 3), y = 122 + 35 * (i / 3);
        int cost = bag ? 0 : g.price[id];
        int slot = int(bagItems.offset) + i;
        auto *row = bag && detailedBag ? &bagItems.rows[i] : nullptr;
        bool held = bag && (row ? row->flags & backpack::First : slot == g.equipped);
        bool other = bag && (row ? row->flags & backpack::Second : slot == g.secondary);
        int key = bag ? hotKey(slot, id) : -1;
        if (moving) {
            held = key == drag.source;
            other = key >= 0 && key == drag.target;
        } else if (bag && arranging != -2) {
            held = key >= 0 && key == arranging;
            other = false;
        }
        bool enabled = bag || (cost > 0 && cost <= state.credits && g.in_zone);
        rect(x, y, 155, 31, held ? Gold : other ? Ice : enabled ? Steel : 0x1084);
        icon(x + 2, y + 6, id);
        if (row && id == AmmoId) {
            label(x + 55, y + 6, row->name, White);
            const bool mag = row->flags & backpack::Magazine;
            const auto ink = row->flags & backpack::Low ? Red : Ice;
            label(x + 55, y + 18, mag ? "CARREGADOR" : "RESERVA", ink);
            number(x + 126, y + 18, row->charges, ink);
            continue;
        }
        label(x + 55, y + 6, itemName(id), held || other ? Black : enabled ? White : Fog);
        if (row && id < 28 && !moving && arranging == -2) {
            if (energyGun(id))
                label(x + 119, y + 18, "PE", held || other ? Black : Ice);
            else
                number(x + 117, y + 18, row->charges, held || other ? Black : Gold);
        }
        if (key >= 0) {
            rect(x + 137, y + 16, 14, 12, held || other ? Black : Ice);
            number(x + 141, y + 18, (key + 1) % 10, held || other ? White : Black);
        }
        if (bag)
            label(x + 55, y + 18,
                  moving && other             ? "DESTINO"
                  : moving || arranging != -2 ? (held       ? "ORIGEM"
                                                 : key >= 0 ? "ATALHO"
                                                            : "FIXO")
                  : held                      ? "PRINCIPAL"
                  : other                     ? "SECUNDARIA"
                  : id >= 40 && id <= 43      ? "EQUIPADO"
                                              : "USAR",
                  held || other ? Black : Ice);
        else if (cost)
            cash(x + 55, y + 18, cost, enabled ? Gold : Fog);
        else
            label(x + 55, y + 18, "INDISPONIVEL", Fog);
    }
    if (moving) {
        for (int k = 0; k < int(HotCount); ++k) {
            int x = 18 + 48 * k;
            bool active = k == drag.source || k == drag.target;
            rect(x, 264, 44, 25, k == drag.source ? Gold : k == drag.target ? Ice : Steel);
            if (barSlot(k) >= 0)
                number(x + 19, 273, (k + 1) % 10, active ? Black : White);
        }
    } else if (bag && arranging != -2) {
        label(23, 273, arranging < 0 ? "ESCOLHA O PRIMEIRO ATALHO" : "ESCOLHA OUTRO ATALHO PARA TROCAR",
              Gold);
    } else if (bag) {
        const char *buttons[] = {"MAOS LIVRES", secondMode ? "ESCOLHA ITEM" : "SEGUNDA MAO", "INVERTER",
                                 "SOLTAR", "ARREMESSAR"};
        for (int i = 0; i < (gunGame() ? 3 : 5); i++) {
            bool active = i == 1 && secondMode;
            rect(18 + 96 * i, 264, 92, 25, active ? Gold : Steel);
            label(27 + 96 * i, 273, buttons[i], active ? Black : i == 3 ? Red : White);
        }
    } else
        label(23, 273, "TOQUE NO ITEM PARA COMPRAR", Fog);
}
// A mesma grade identifica os itens do desenho e do toque.
static int action(int x, int y) {
    drag.page = 0;
    if (paused || state.summary || !state.actors || state.actor[0].hp <= 0)
        return page = 0;
    if (!page) {
        secondMode = false;
        arranging = -2;
        if (state.mode) {
            if (y >= 264 && x >= 108 && x < 225)
                return openBag(0);
            if (y >= 264 && x >= 225 && x < 314) {
                int slot = alternative();
                if (slot >= 0)
                    state.request = SelectFirst + slot;
            }
            if (gunGame() && y >= 264 && x >= 322 && x < 408 && state.actor[0].weapon >= 28 &&
                state.actor[0].level < state.lastLevel)
                pending = 2048;
            return 0;
        }
        if (x >= 414 && y >= 60 && y < 93)
            return page = 7;
        if (x >= 414 && y >= 93 && y < 128 && quickSpell >= 0) {
            if (canCast(state.gear.spell[quickSpell]))
                state.request = CastSpell + quickSpell;
            return 0;
        }
        if (x < 110 && y >= 116 && y < 150)
            page = 1;
        if (x >= 108 && x < 225 && y >= 264)
            return openBag(0);
        return page;
    }
    if (x >= 419 && y < 94)
        return page = 0;
    if (inBag() && y >= 60 && y < 94 && x >= 153 && x < 330 && (x < 207 || x >= 272))
        return turnBag(x >= 272);
    if ((page == 5 || page == 6) && y >= 60 && y < 94 && x >= 330 && x < 419) {
        if (barCount() >= 2 || arranging != -2) {
            arranging = arranging == -2 ? -1 : -2;
            secondMode = false;
        }
        return page;
    }
    if (!state.mode && y >= 94 && y < 120 && x >= 18 && x < 498) {
        int next = 1 + (x - 18) / 80;
        if (next != 6)
            arranging = -2;
        if (next == 5)
            return page = 7;
        if (next == 6)
            return inBag() ? turnBag(true) : openBag(0);
        return page = next;
    }
    if (page == 7)
        return spellAction(x, y);
    if (page >= 5 && y >= 262 && x >= 18 && x < 498) {
        if (arranging != -2)
            return page;
        int choice = (x - 18) / 96;
        if (gunGame() && choice > 2)
            return page;
        if (choice == 0)
            state.request = EmptyHands;
        if (choice == 1) {
            secondMode = !secondMode;
            return page;
        }
        if (choice == 2)
            state.request = SwapHands;
        if (choice == 3 || choice == 4)
            pending = choice == 3 ? 512 : 2048;
        return page = 0;
    }
    int i = gridCell(x, y);
    if (i < 0)
        return page;
    int id = inventoryIndex(i);
    if (id < 0)
        return page;
    if (page >= 5) {
        if (id >= 40 && id <= AmmoId)
            return page;
        int slot = i + int(bagItems.offset);
        if (arranging != -2) {
            int key = hotKey(slot, id);
            if (key < 0)
                return page;
            if (arranging == key)
                arranging = -1;
            else if (arranging < 0)
                arranging = key;
            else {
                state.request = SwapHot + arranging * HotCount + key;
                arranging = -2;
            }
            return page;
        }
        if (secondMode &&
            (state.actor[0].weapon < 0 ||
             (detailedBag ? bagItems.rows[i].flags & backpack::First : state.gear.equipped == slot)))
            return page;
        state.request = detailedBag ? (secondMode ? backpack::Secondary : backpack::Primary) + i
                                    : (secondMode ? SelectSecond : SelectFirst) + slot;
        return page = 0;
    }
    auto &g = state.gear;
    if (g.in_zone && g.price[id] > 0 && g.price[id] <= state.credits) {
        previousCash = state.credits;
        state.request = id + 1;
        feedbackEnd = updates + 40;
    }
    return page;
}
static int endDrag(bool cancel) {
    checkDrag();
    bool accept = drag.page && !cancel;
    drag.page = 0;
    if (accept) {
        if (!drag.moving)
            return action(drag.x, drag.y);
        if (drag.target >= 0)
            state.request = SwapHot + drag.source * HotCount + drag.target;
    }
    return page;
}
} // namespace rv_display
