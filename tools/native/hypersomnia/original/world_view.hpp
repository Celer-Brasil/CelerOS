#pragma once
#include "game/detail/calc_trace_scaling.h"
#include "game/detail/inventory/item_falling.h"
#include "game/detail/use_interaction_logic.h"

// Fracao do pavio em 1..255. Zero distingue uma granada ainda segura.
static uint8_t fuse_level(const_entity_handle h) {
    if (auto fuse = h.find<components::hand_fuse>(); fuse && fuse->armed() && fuse->fuse_delay_ms > 0) {
        auto ratio =
            h.get_cosmos().get_clock().get_ratio_of_remaining_time(fuse->fuse_delay_ms, fuse->when_armed);
        return uint8_t(std::clamp(int(ratio * 255 + .5f), 1, 255));
    }
    return 0;
}

static int loose_index(const_entity_handle h) {
    int id = h.get_flavour_id().raw.indirection_index;
    if (h.find<invariants::gun>())
        return id;
    if (h.find<invariants::melee>())
        return 28 + id;
    if (h.find<invariants::hand_fuse>())
        return is_like_plantable_bomb(h) ? -1 : 36 + id;
    if (h.find<invariants::tool>())
        return 40 + id;
    auto &categories = h.get<invariants::item>().categories_for_slot_compatibility;
    if (categories.test(item_category::MAGAZINE) || categories.test(item_category::SHOT_CHARGE) ||
        categories.test(item_category::ROCKET))
        return AmmoId;
    return -1;
}

static void read_world(const cosmos &world, Frame &frame, entity_id viewer) {
    frame.looseCount = frame.heldFuse = 0;
    frame.pickup = -1;
    if (!frame.actors)
        return;
    auto player = world[viewer];
    if (player && frame.actor[0].weapon >= 36 && frame.actor[0].weapon < 40)
        if (auto hand = player.get_if_any_item_in_hand_no(0))
            frame.heldFuse = fuse_level(hand);
    // So executa a consulta original quando existe um objeto proximo.
    entity_id selected;
    bool queried = false;
    auto now = world.get_total_seconds_passed();
    auto collect = [&](const_entity_handle h) {
        const auto pos = h.get_logic_transform();
        const auto dx = pos.pos.x - frame.actor[0].x, dy = pos.pos.y - frame.actor[0].y;
        if (std::abs(dx) > 2200 || std::abs(dy) > 1350)
            return;
        int id = loose_index(h);
        if (id < 0 || id > AmmoId)
            return;
        if (!queried && frame.mode == Defusal && player && frame.actor[0].hp > 0 &&
            dx * dx + dy * dy < 200.f * 200.f) {
            queried = true;
            if (auto possible = query_use_interaction(player)) {
                if (auto pick = std::get_if<item_pickup>(&*possible))
                    selected = pick->item;
            }
        }
        bool focus = selected.is_set() && h.get_id() == selected;
        uint8_t fuse = fuse_level(h);
        int slot = frame.looseCount;
        if (slot == MaxLoose) {
            // Prioriza o alvo do jogador e explosivos acesos numa pilha grande.
            if (!focus && !fuse)
                return;
            while (--slot >= 0 && (frame.loose[slot].fuse || slot == frame.pickup)) {
            }
            if (slot < 0)
                return;
        } else
            ++frame.looseCount;
        if (focus)
            frame.pickup = slot;
        auto dir = vec2::from_degrees(pos.rotation);
        auto size = vec2(h.get<invariants::sprite>().size) * calc_ground_item_scale(h, now);
        // As miniaturas de 48 x 18 mantem a proporcao da imagem da arma.
        float scale = std::max(size.x / 48.f, size.y / 18.f) * .25f;
        float height = calc_item_fall_height(h, now, DROPPED_ITEM_FALL_HEIGHT);
        frame.loose[slot] = {short(pos.pos.x),
                             short(pos.pos.y),
                             int8_t(dir.x * 127),
                             int8_t(dir.y * 127),
                             uint8_t(id),
                             uint8_t(std::clamp(int(scale * 64 + .5f), 10, 96)),
                             uint8_t(std::clamp(int(height * 3 + .5f), 0, 40)),
                             fuse};
    };
    world.for_each_having<components::item>([&](const auto h) {
        if (!h.get_current_slot().alive())
            collect(h);
    });
    world.for_each_having<components::missile>([&](auto h) {
        if (frame.missiles >= Shots)
            return;
        auto tr = h.get_logic_transform();
        vec2 size(h.template get<invariants::sprite>().size);
        if constexpr (decltype(h)::template has<invariants::trace>()) {
            if (auto trace = calc_trace_scaling(h, 1.f)) {
                size *= trace->size_mult;
                tr.pos -= (size * trace->center_offset_mult).rotate(tr.rotation);
            }
        }
        auto dir = vec2::from_degrees(tr.rotation);
        auto half = dir * (std::max(4.f, size.x) * .5f);
        auto a = tr.pos - half, b = tr.pos + half;
        auto c = h.template get<invariants::missile>().trace_particles.modifier.color;
        auto tint = uint16_t((c.r >> 3) << 11 | (c.g >> 2) << 5 | (c.b >> 3));
        frame.shots[frame.missiles++] = {short(a.x), short(a.y),
                                         short(b.x), short(b.y),
                                         tint,       uint8_t(std::clamp(int(size.y * .25f + .5f), 1, 4))};
    });
}
