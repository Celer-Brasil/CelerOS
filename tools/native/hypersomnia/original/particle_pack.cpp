#include <cstdio>
#include "particle_descriptions.inc"
int main() {
    static constexpr unsigned blink[][2] = {
#include "blink.inc"
    };
    loaded_image_caches_map caches;
    static constexpr uint16_t sizes[][2] = {
#include "generated/dimensions.inc"
    };
    for (unsigned i = 0; i < std::size(sizes); i++) {
        image_cache c;
        c.original_image_size = {sizes[i][0], sizes[i][1]};
        caches.try_emplace(to_image_id(test_scene_image_id(i)), c);
    }
    plain_animations_pool anims;
    for (unsigned i = 0; i <= unsigned(test_scene_plain_animation_id::CAST_BLINK); i++)
        anims.allocate();
    auto &anim = anims[to_animation_id(test_scene_plain_animation_id::CAST_BLINK)];
    for (unsigned i = 0; i < std::size(blink); i++) {
        auto id = to_image_id(test_scene_image_id::CAST_BLINK_1);
        id.indirection_index = std::size(sizes) + i;
        image_cache c;
        c.original_image_size = {blink[i][0], blink[i][1]};
        caches.try_emplace(id, c);
        anim.frames.push_back({id, 50.f});
    }
    particle_effects_map effects;
    load_test_scene_particle_effects(caches, anims, effects);
    using Fx = test_scene_particle_effect_id;
    using Clip = test_scene_plain_animation_id;
    constexpr Clip clips[] = {Clip::SMALL_BUBBLE_LB, Clip::SMALL_BUBBLE_LT, Clip::SMALL_BUBBLE_RB,
                              Clip::SMALL_BUBBLE_RT, Clip::MEDIUM_BUBBLE,   Clip::BIG_BUBBLE,
                              Clip::CAST_BLINK};
    printf("constexpr unsigned Pump=%u, Flower=%u, Fish=%u;\n", unsigned(Fx::AQUARIUM_BUBBLES),
           unsigned(Fx::FLOWER_BUBBLES), unsigned(Fx::FISH_BUBBLE));
    std::vector<unsigned> offsets;
    unsigned start = 0;
    puts("constexpr Emission emissions[]={");
    for (unsigned i = 0; i < unsigned(Fx::COUNT); i++) {
        auto &fx = effects[to_particle_effect_id(Fx(i))];
        offsets.push_back(offsets.empty()
                              ? 0
                              : offsets.back() + effects[to_particle_effect_id(Fx(i - 1))].emissions.size());
        for (const auto &e : fx.emissions) {
            unsigned count =
                e.get_definitions<general_particle>().size() + e.get_definitions<animated_particle>().size();
            unsigned flags = e.scale_damping_to_velocity | e.ignore_effect_modifier << 1 |
                             e.ignore_emitter_rotation << 2 | e.is_bullet_trail << 3;
            printf("{%u,%u,%u,%u,", start, count, unsigned(e.target_layer), flags);
            start += count;
            for (auto b : {e.num_of_particles_to_spawn_initially, e.particles_per_sec, e.stream_lifetime_ms,
                           e.base_speed, e.particle_lifetime_ms, e.spread_degrees, e.angular_offset,
                           e.size_multiplier, e.randomize_spawn_point_within_circle_of_inner_radius,
                           e.randomize_spawn_point_within_circle_of_outer_radius})
                printf("{%.9eF,%.9eF},", b.first, b.second);
            printf("%.9eF,%.9eF,%.9eF},\n", e.local_spawn_offset.x, e.local_spawn_offset.y,
                   e.stream_delay_ms);
        }
    }
    puts("};\nconstexpr unsigned short offsets[]={");
    for (auto idx : offsets)
        printf("%u,", idx);
    puts("sizeof(emissions)/sizeof(*emissions)};\nconstexpr Pattern patterns[]={");
    auto put = [](rgba c, int w, int h, float drag, float shrink, unsigned clip, float rate, unsigned shape) {
        printf("{%u,%u,%u,%u,%u,%u,%u,%.9eF,%.9eF},\n",
               unsigned((c.r >> 3) << 11 | (c.g >> 2) << 5 | (c.b >> 3)), unsigned(c.a), unsigned(w),
               unsigned(h), clip, shape, unsigned(shrink), drag, rate);
    };
    for (unsigned i = 0; i < unsigned(Fx::COUNT); i++) {
        auto &fx = effects[to_particle_effect_id(Fx(i))];
        for (const auto &e : fx.emissions) {
            for (auto &p : e.get_definitions<general_particle>()) {
                auto id = p.image_id.indirection_index;
                auto first = unsigned(test_scene_image_id::SMOKE_1);
                unsigned smoke = id >= first && id < first + 6;
                put(p.color, p.size.x, p.size.y, p.linear_damping, p.shrink_when_ms_remaining, 0, 1, smoke);
            }
            for (auto &p : e.get_definitions<animated_particle>()) {
                unsigned n = 0;
                for (unsigned j = 0; j < std::size(clips); j++)
                    if (p.animation.id == to_animation_id(clips[j]))
                        n = j + 1;
                put(p.color, 1, 1, p.linear_damping, 0, n, p.animation.speed_factor, 0);
            }
        }
    }
    puts("};");
}
