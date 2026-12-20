#pragma once
#include "aquarium_frame.hpp"
#include "test_scenes/test_sorting_orders.h"
#include "augs/misc/randomization.h"

namespace aquarium {
using F = test_dynamic_decorations;
struct Animation {
    int count, ms, length;
    test_scene_image_id first;
};
constexpr Animation clips[] = {
#include "generated/fish_frames.inc"
};
static_assert(unsigned(F::YELLOW_FISH) == 0 && unsigned(F::RAINBOW_DRAGON_FISH) == 5);
static unsigned clipIndex(unsigned i) { return i == 5 ? 4 : i; }

static void populate(populate_flavours_input in, all_logical_assets &assets) {
    auto flavour_with_sprite = in.flavour_with_sprite_maker();
#include "generated/fish_flavours.inc"
    invariants::area_marker zone;
    zone.type = area_marker_type::ORGANISM_AREA;
    components::marker details;
    details.faction = faction_type::SPECTATOR;
    auto &area = get_test_flavour(in.flavours, test_area_markers::ORGANISM_AREA);
    area.set(zone);
    area.set(details);
    // O solver usa o tempo e o numero do quadro. O painel resolve a imagem.
    for (unsigned i = 0; i < std::size(clips); ++i) {
        auto &c = clips[i];
        auto allocation = assets.plain_animations.allocate();
        for (int j = 0; j < c.count; ++j)
            allocation.object.frames.push_back({to_image_id(c.first), float(c.ms)});
        get_test_flavour(in.flavours, F(i)).get<invariants::animation>().id = allocation.key;
        if (i == unsigned(F::DRAGON_FISH))
            get_test_flavour(in.flavours, F::RAINBOW_DRAGON_FISH).get<invariants::animation>().id =
                allocation.key;
    }
}
static void add(cosmos &world, const Level &level) {
    auto marker = [&](int x, int y, int w, int h) {
        auto area = create_test_scene_entity(world, test_area_markers::ORGANISM_AREA, vec2(x, y));
        area.set_logical_size(vec2(w, h));
        return area.get_id();
    };
    auto spawn = [&](auto area, F kind, transformr pose) {
        create_test_scene_entity(world, kind, [&](const auto h, auto &&...) {
            h.template get<components::movement_path>().origin = area;
            h.set_logic_transform(pose);
        });
    };
    auto school = [&](int x, int y, int rotation, int w, int h, unsigned seed,
                      std::array<unsigned, 6> counts) {
        auto area = marker(x, y, w, h);
        const int w2 = w / 2, h2 = h / 2;
        auto get_resource_size = [](F kind) {
            int n = clips[clipIndex(unsigned(kind))].length;
            return vec2i(n, n);
        };
        auto create_child = [&](F kind, transformr pose) {
            if (rotation)
                pose.pos = -pose.pos;
            pose.pos += vec2(x, y);
            pose.rotation += rotation;
            spawn(area, kind, pose);
            return true;
        };
#include "generated/fish_spawn.inc"
        for (unsigned i = 0; i < counts.size(); ++i) {
            auto rng = randomization(seed + i);
            spawn_multiple_of(rng, F(i), counts[i], [](bool) {});
        }
    };
#include "generated/fish_areas.inc"
}
static void read(const cosmos &world, School &out) {
    out.count = 0;
    world.for_each_having<components::movement_path>([&](const auto &h) {
        const unsigned kind = h.get_flavour_id().raw.indirection_index;
        if (kind > 5 || out.count == std::size(out.fish))
            return;
        const auto pose = h.get_logic_transform();
        const auto dir = pose.get_direction();
        const auto image = h.template get<components::animation>().state.frame_num;
        out.fish[out.count++] = {int16_t(pose.pos.x), int16_t(pose.pos.y),
                                 int8_t(dir.x * 127), int8_t(dir.y * 127),
                                 uint8_t(kind),       uint8_t(image % clips[clipIndex(kind)].count)};
    });
}
} // namespace aquarium
