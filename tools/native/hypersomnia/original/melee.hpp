#pragma once
#include "test_scenes/test_scene_animations.h"
#include "augs/misc/pool/pool_allocate.h"
#include "game/components/melee_fighter_component.h"

namespace melee_data {
using T = test_scene_plain_animation_id;
using I = test_scene_image_id;
constexpr unsigned first = unsigned(I::COUNT);
static_assert(first + 40 <= MAX_IMAGES_IN_INTERCOSM);
struct Anchor {
    int16_t xy[2];
    float angle;
    operator transformi() const { return {{xy[0], xy[1]}, angle}; }
};
struct Grip {
    Anchor hand, second, head, shoulder;
};
struct Blade {
    I image;
    Anchor hand;
    unsigned count, partition;
    float polygon[32][2];
    uint8_t parts[128];
};
#include "generated/melee.inc"

static void init(all_logical_assets &assets) {
    for (const auto &blade : blades) {
        auto &o = assets.get_offsets(to_image_id(blade.image));
        o.item.hand_anchor = blade.hand;
        auto &s = o.non_standard_shape;
        for (unsigned i = 0; i < blade.count; i++)
            s.source_polygon.push_back({blade.polygon[i][0], blade.polygon[i][1]});
        for (unsigned i = 0; i < blade.partition; i++)
            s.convex_partition.push_back(blade.parts[i]);
    }
    auto &defs = assets.plain_animations;
    // Preserva os IDs do PC e libera os que nao fazem parte deste banco.
    constexpr int count = int(T::RESISTANCE_TORSO_KNIFE_SECD_RETURN) + 1;
    defs.reserve(count);
    for (int i = 0; i < count; ++i)
        defs.allocate();
    for (int i = 0; i < count; ++i) {
        if ((i < int(T::METROPOLIS_TORSO_KNIFE_WALK) || i > int(T::METROPOLIS_TORSO_KNIFE_SECD_RETURN)) &&
            i < int(T::RESISTANCE_TORSO_KNIFE_WALK))
            defs.free(to_animation_id(T(i)));
    }
    for (unsigned i = 0; i < std::size(grips); i++) {
        auto &t = assets.get_offsets(to_image_id(I(first + i))).torso;
        t.primary_hand = grips[i].hand;
        t.secondary_hand = grips[i].second;
        t.head = grips[i].head;
        t.shoulder = grips[i].shoulder;
    }
    // Duracoes e sequencia de test_scene_animations.cpp. O ataque secundario
    // retorna pelos mesmos quadros na ordem inversa.
    for (int team = 0; team < 2; ++team) {
        auto add = [&](T anim, int start, int n, int ms, int step = 1) {
            auto &frames = defs[to_animation_id(anim)].frames;
            for (int j = 0; j < n; j++)
                frames.push_back({to_image_id(I(first + 20 * team + start + step * j)), float(ms)});
        };
        const auto walk = team ? T::METROPOLIS_TORSO_KNIFE_WALK : T::RESISTANCE_TORSO_KNIFE_WALK;
        const auto back =
            team ? T::METROPOLIS_TORSO_KNIFE_PRIM_RETURN : T::RESISTANCE_TORSO_KNIFE_PRIM_RETURN;
        add(walk, 0, 5, 30);
        add(team ? T::METROPOLIS_TORSO_KNIFE_PRIM : T::RESISTANCE_TORSO_KNIFE_PRIM, 5, 6, 20);
        add(back, 11, 1, 20);
        add(back, 12, 1, 30);
        add(back, 13, 1, 40);
        add(team ? T::METROPOLIS_TORSO_KNIFE_SECD : T::RESISTANCE_TORSO_KNIFE_SECD, 14, 6, 20);
        add(team ? T::METROPOLIS_TORSO_KNIFE_SECD_RETURN : T::RESISTANCE_TORSO_KNIFE_SECD_RETURN, 19, 6, 20,
            -1);
    }
}

static int pose(const components::melee_fighter &f) {
    bool back = f.now_returning();
    if (!back && f.state != melee_fighter_state::IN_ACTION)
        return -1;
    int n = f.anim_state.frame_num;
    if (f.action == weapon_action_type::SECONDARY)
        return back ? 19 - n : 14 + n;
    return (back ? 11 : 5) + n;
}
} // namespace melee_data
