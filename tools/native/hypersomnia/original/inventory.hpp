#pragma once
#include <string_view>
#include "game/modes/detail/item_purchase_logic.hpp"
#include "game/detail/buy_area_in_range.h"
#include "game/detail/entity_handle_mixins/for_each_slot_and_item.hpp"
#include "game/detail/inventory/wielding_setup.hpp"
#include "game/detail/explosive/like_explosive.h"
#include "game/detail/weapon_like.h"
#include "game/detail/low_ammo_magazine.h"
#include "game/detail/gun/ammo_logic.h"
#include "view/game_gui_input_settings.h"
#include <optional>
#include "belt.hpp"

// Interface minima para a rotina de game_gui_system. Os IDs ficam no
// servico. O painel recebe apenas a correspondencia com a mochila.
struct PcHotbar {
    static constexpr unsigned num_numbered_hotbar_buttons = HotCount;
    static constexpr unsigned bomb_hotbar_button_index = HotCount;
    struct Button {
        entity_id assigned;
#include "generated/assigned.inc"
    };
    Button hotbar_buttons[HotCount + 1];
#include "generated/wield.inc"
    wielding_setup last_setup = wielding_setup::bare_hands();
    bool was_last_setup_set = false;
    int currently_held_hotbar_button_index = -1;
    std::optional<wielding_setup> queued;
    PcHotbar &get_character_gui() { return *this; }
    void queue_wielding(const entity_id &, const wielding_setup &setup) { queued = setup; }
    // Resolva o mesmo ID no Cosmos antes de consultar a reserva. Assim o
    // compilador gera uma unica copia da logica de recarga para todas as classes.
    template <class I>
    static bool is_ammo_depleted(const I &item, const const_entity_handle owner) {
        return ::is_ammo_depleted(owner.get_cosmos()[item.get_id()], owner);
    }
    template <class... Args> static void HOT_LOG(const Args &...) {}
    template <class... Args> static void HOT_LOG_NVPS(const Args &...) {}
#include "generated/last_setup.inc"
    void previous(const const_entity_handle gui_entity) {
        const game_gui_input_settings input{};
        auto &gui = *this;
#include "generated/last_action.inc"
    }
    void clearHistory() {
        last_setup = wielding_setup::bare_hands();
        was_last_setup_set = false;
        currently_held_hotbar_button_index = -1;
        queued.reset();
    }
    unsigned size = 0;
    void rebuild(const const_entity_handle subject) {
        auto &hotbar = hotbar_buttons;
        using character_gui = PcHotbar;
        const auto &cosm = subject.get_cosmos();
        auto clear_all = [&]() {
            for (auto &slot : hotbar)
                slot.assigned = {};
        };
#include "generated/hotbar.inc"
        size = next_slot;
    }
    void compact(const entity_id *carried, EquipmentView &g, bool extended) {
        auto &hotbar = hotbar_buttons;
        for (auto &spell : g.spell)
            spell.reserved = 0;
        unsigned used = 0;
        for (unsigned i = 0; i < size; ++i) {
            unsigned slot = 0;
            while (slot < g.count && carried[slot] != hotbar[i].assigned)
                ++slot;
            if (slot == g.count)
                continue;
            if (!extended)
                hotbar[used] = hotbar[i];
            g.spell[used / 2].reserved |= uint8_t(slot << (4 * (used % 2)));
            ++used;
        }
        if (!extended)
            size = used;
        g.spell[5].reserved = uint8_t(0xa0 | used);
    }
};

// Os indices do painel nunca sao usados como IDs de entidade. A sessao
// conserva a identidade do objeto selecionado ate o comando do proximo passo.
struct Equipment {
    PcHotbar bar;
    item_flavour_id items[StockCount];
    entity_id carried[MaxCarry];
    entity_id shown[backpack::Cells], shownOwner;
    int prices[StockCount]{};
    int team = -1;
    unsigned count = 0;
    static_assert(spell_id::max_index_v == SpellCount);
    Equipment() {
        static_assert(int(test_shootable_weapons::COUNT) == 28 && int(test_melee_weapons::COUNT) == 8);
        static_assert(int(test_hand_explosives::COUNT) == 5 && int(test_tool_items::COUNT) == 4);
        for (int i = 0; i < 28; i++)
            items[i] = to_entity_flavour_id(test_shootable_weapons(i));
        for (int i = 0; i < 8; i++)
            items[i + 28] = to_entity_flavour_id(test_melee_weapons(i));
        for (int i = 0; i < 4; i++)
            items[i + 36] = to_entity_flavour_id(test_hand_explosives(i));
        for (int i = 0; i < 4; i++)
            items[i + 40] = to_entity_flavour_id(test_tool_items(i));
    }
    template <class I> int catalog(const I &item) const {
        if (is_like_plantable_bomb(item))
            return BombId;
        if (is_weapon_like(item) || item.template find<invariants::tool>()) {
            for (int i = 0; i < AmmoId; ++i)
                if (item.get_flavour_id() == items[i])
                    return i;
        }
        return -1;
    }
    // Mesma ordem do Frame, seguida das reservas. Nao conte de novo o
    // carregador dentro da arma nem cada cartucho de um carregador.
    void describe(const_entity_handle h, backpack::Page &page) {
        const auto offset = page.offset;
        page = {};
        page.offset = offset;
        for (auto &id : shown)
            id = {};
        shownOwner = h.get_id();
        const auto hands = wielding_setup::from_current(h);
        for (bool reserves : {false, true}) {
            h.for_each_contained_item_recursive([&](const auto &item) {
                using R = recursive_callback_result;
                if (reserves && item.template has<invariants::gun>())
                    return R::CONTINUE_DONT_RECURSE;
                int id = reserves ? (is_ammo_like(item) ? AmmoId : -1) : catalog(item);
                if (id < 0)
                    return R::CONTINUE_AND_RECURSE;
                const unsigned pos = page.total++ - offset;
                if (pos < backpack::Cells) {
                    auto &row = page.rows[pos];
                    row.item = id;
                    if (reserves) {
                        const auto &raw = item.get_name();
                        std::string_view name(raw.data(), raw.size());
                        for (std::string_view suffix : {" magazine", " Magazine", " charge", " Charge"})
                            if (name.ends_with(suffix))
                                name.remove_suffix(suffix.size());
                        for (unsigned i = 0; i < name.size() && i < sizeof(row.name) - 1; ++i) {
                            char c = name[i];
                            row.name[i] = c >= 'a' && c <= 'z' ? c - 32 : c;
                        }
                        auto status = calc_magazine_ammo_state(item);
                        if (status != magazine_ammo_state::NOT_A_MAGAZINE) {
                            row.flags = backpack::Magazine;
                            if (status != magazine_ammo_state::NORMAL)
                                row.flags |= backpack::Low;
                            row.charges = count_charges_in_deposit(item);
                        } else
                            row.charges = item.get_charges();
                    } else {
                        if (id < 28)
                            row.charges = calc_ammo_info(item).total_charges;
                        if (hands.hand_selections[0] == item.get_id())
                            row.flags |= backpack::First;
                        if (hands.hand_selections[1] == item.get_id())
                            row.flags |= backpack::Second;
                        if (id < 40 || id == BombId)
                            shown[pos] = item.get_id();
                    }
                }
                return reserves ? R::CONTINUE_DONT_RECURSE : R::CONTINUE_AND_RECURSE;
            });
        }
    }
    template <class H> void command(H h, mode_entropy &input, unsigned id) {
        if (!id)
            return;
        if (id == belt::Previous || (id >= belt::Activate && id < belt::Activate + bar.size)) {
            bar.queued.reset();
            if (id == belt::Previous) {
                bar.previous(h);
            } else {
                // A dupla ja chega por PairHot. Cada toque simples equivale a
                // pressionar e soltar a tecla no mesmo passo do cliente.
                const int key = id - belt::Activate;
                bar.control_hotbar_button(h, key, true);
                bar.control_hotbar_button(h, key, false);
            }
            if (bar.queued)
                input.cosmic[h.get_id()].commands.wield = *bar.queued;
            return;
        }
        if (id >= backpack::Primary && id < backpack::Secondary + backpack::Cells) {
            const bool second = id >= backpack::Secondary;
            const auto selected = shown[id - (second ? backpack::Secondary : backpack::Primary)];
            auto item = h.get_cosmos()[selected];
            if (shownOwner != h.get_id() || !item || item.get_owning_transfer_capability() != h)
                return;
            auto request = second ? wielding_setup::from_current(h) : wielding_setup::bare_hands();
            if (second && (!request.hand_selections[0].is_set() || request.hand_selections[0] == selected))
                return;
            request.hand_selections[second] = selected;
            input.cosmic[h.get_id()].commands.wield = request;
            return;
        }
        if (id >= belt::Select && id < belt::Select + bar.size) {
            auto request = bar.get_setup_from_button_indices(h, id - belt::Select, -1);
            if (request.hand_selections[0].is_set())
                input.cosmic[h.get_id()].commands.wield = request;
            return;
        }
        if (id >= SwapHot && id < PairHot + HotCount * HotCount) {
            bool pair = id >= PairHot;
            unsigned code = id - (pair ? PairHot : SwapHot);
            unsigned a = code / HotCount, b = code % HotCount;
            if (a >= bar.size || b >= bar.size || (!pair && a == b))
                return;
            auto request = bar.get_setup_from_button_indices(h, a, b);
            auto [first, second] = request.hand_selections;
            if (!first.is_set() || !second.is_set() || first == second)
                return;
            auto &commands = input.cosmic[h.get_id()].commands;
            if (pair) {
                commands.wield = request;
            } else {
                commands.swap_hotbar_buttons.a = first;
                commands.swap_hotbar_buttons.b = second;
            }
            return;
        }
        if (id >= BuySpell && id < BuySpell + SpellCount) {
            input.players[mode_player_id::first()] = mode_commands::spell_purchase(id - BuySpell);
            return;
        }
        if (id >= CastSpell && id < CastSpell + SpellCount) {
            input.cosmic[h.get_id()].commands.cast_spell = spell_id(id - CastSpell);
            return;
        }
        if (id == SwapHands || (id >= SelectSecond && id < SelectSecond + count)) {
            auto request = wielding_setup::from_current(h);
            auto &hands = request.hand_selections;
            if (!hands[0].is_set())
                return;
            if (id == SwapHands) {
                if (!hands[1].is_set())
                    return;
                std::swap(hands[0], hands[1]);
            } else {
                auto other = carried[id - SelectSecond];
                if (other == hands[0] || !h.get_cosmos()[other])
                    return;
                hands[1] = other;
            }
            input.cosmic[h.get_id()].commands.wield = request;
            return;
        }
        if (id <= StockCount) {
            if (prices[id - 1] > 0)
                input.players[mode_player_id::first()] = mode_commands::item_purchase(items[id - 1]);
            return;
        }
        if (id == EmptyHands || (id >= SelectFirst && id < SelectFirst + count)) {
            auto request = wielding_setup::bare_hands();
            if (id == EmptyHands) {
                auto current = wielding_setup::from_current(h);
                if (current != request)
                    bar.save_as_last_setup(current);
            }
            if (id != EmptyHands) {
                auto selected = carried[id - SelectFirst];
                if (!h.get_cosmos()[selected])
                    return;
                request.hand_selections[0] = selected;
            }
            input.cosmic[h.get_id()].commands.wield = request;
        }
    }
    template <class H> void read(H h, Frame &frame, const arena_mode_ruleset &rules, belt::Bar *full) {
        auto &g = frame.gear;
        auto &world = h.get_cosmos();
        g.in_zone = g.time > 0 && buy_area_in_range(h);
        auto price = [&](item_flavour_id id) -> int {
            if (!id.is_set() || !::is_alive(world, id) || !factions_compatible(h, id) ||
                !is_sold_in_shop(world, rules.economy.shop_whitelists, id))
                return 0;
            return find_price_of(world, id).value_or(0);
        };
        if (team != int(h.get_official_faction())) {
            team = int(h.get_official_faction());
            for (int i = 0; i < StockCount - 1; i++)
                prices[i] = price(items[i]);
        }
        item_flavour_id ammo;
        for (auto gun : h.get_wielded_guns()) {
            ammo = calc_purchasable_ammo_piece(world[gun]);
            break;
        }
        if (items[AmmoId] != ammo) {
            items[AmmoId] = ammo;
            prices[AmmoId] = price(ammo);
        }
        for (int i = 0; i < StockCount; i++)
            g.price[i] = prices[i];
        auto &mind = h.template get<components::sentience>();
        g.energy = int(mind.template get<personal_electricity_meter_instance>().value);
        const auto clock = world.get_clock();
        float shared = mind.cast_cooldown_for_all_spells.get_remaining_ms(clock);
        for (unsigned i = 0; i < SpellCount; i++) {
            auto &a = g.spell[i];
            spell_id id(i);
            a.learned = mind.is_learnt(id);
            a.price = factions_compatible(h, id) && is_sold_in_shop(rules.economy.shop_whitelists, id)
                          ? find_price_of(world, id).value_or(0)
                          : 0;
            id.dispatch([&](auto spell) {
                using S = decltype(spell);
                auto &meta = std::get<S>(world.get_common_significant().spells);
                a.energy = meta.common.personal_electricity_required;
                auto &instance = std::get<instance_of<S>>(mind.spells);
                float wait = std::max(shared, instance.cast_cooldown.get_remaining_ms(clock));
                a.available = a.learned && mind.is_conscious() &&
                              (i == spell_id::get_index_of<haste>() || !h.is_frozen()) &&
                              instance.are_additional_conditions_for_casting_fulfilled(h);
                a.wait = std::clamp(int(std::ceil(wait * .001f)), 0, 255);
            });
        }
        auto hands = wielding_setup::from_current(h);
        bar.rebuild(h);
        unsigned position = 0;
        uint8_t stacks[12]{};
        g.secondary = -1;
        count = 0;
        g.equipped = -1;
        h.for_each_contained_item_recursive([&](const auto &item) {
            if (!full && count >= MaxCarry)
                return;
            int index = catalog(item);
            if (index < 0)
                return;
            if (full) {
                if (index >= 28 && index < 40 && stacks[index - 28] != 255)
                    ++stacks[index - 28];
                for (unsigned k = 0; k < bar.size; ++k)
                    if (bar.hotbar_buttons[k].assigned == item.get_id()) {
                        full->buttons[k] = {uint16_t(position), uint8_t(index), 1};
                        break;
                    }
                ++position;
            }
            if (count >= MaxCarry)
                return;
            carried[count] = item.get_id();
            if (hands.hand_selections[1] == carried[count])
                g.secondary = count;
            if (hands.hand_selections[0] == carried[count])
                g.equipped = count;
            g.item[count++] = index;
        });
        g.count = count;
        bar.compact(carried, g, full != nullptr);
        if (full) {
            full->primary = full->secondary = -1;
            for (unsigned k = 0; k < bar.size; ++k) {
                auto button = full->buttons[k];
                if (!button.copies)
                    continue;
                const auto entity = bar.hotbar_buttons[k].assigned;
                auto held = [&](entity_id id) {
                    return entity == id || (button.item >= 28 && button.item < 40 && world[id] &&
                                            world[id].get_flavour_id() == world[entity].get_flavour_id());
                };
                const auto n = full->count++;
                if (held(hands.hand_selections[0]))
                    full->primary = n;
                if (held(hands.hand_selections[1]))
                    full->secondary = n;
                if (button.item >= 28 && button.item < 40)
                    button.copies = stacks[button.item - 28];
                if (button.item < 28 && PcHotbar::is_ammo_depleted(world[entity], h))
                    full->depleted |= 1u << n;
                full->buttons[n] = button;
                bar.hotbar_buttons[n] = bar.hotbar_buttons[k];
            }
            bar.size = full->count;
        }
    }
};
