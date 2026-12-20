#pragma once
#include "test_scenes/ingredients/ingredients.h"
#include "test_scenes/test_scenes_content.h"
#include "test_scenes/create_test_scene_entity.h"
#include "game/cosmos/change_common_significant.hpp"
#include "bridge.hpp"
#include "melee.hpp"
#include "game/detail/navmesh_generation.hpp"
#include "game/inferred_caches/organism_cache.hpp"

#include "obstacles.hpp"
#include "markers.hpp"
#include "aquarium.hpp"
static void load_map(cosmos &world, const Level &level, MobileSet &moving, bool water = false) {
    constexpr auto marker = test_point_markers::TEST_TEAM_SPAWN;
    const auto extra = editor_markers::lookup(level);
    const bool gunGame = level.mode == GunFree || level.mode == GunTeams;
    test_point_markers patrol{}, push{}, solo{};
    WallId types[MaxProfiles]{};
    world.change_common_significant([&](auto &data) {
        auto &assets = data.logical_assets;
        melee_data::init(assets);
        load_test_scene_recoil_players(assets.recoils);
        load_test_scene_physical_materials(assets.physical_materials);
        load_test_scene_sentience_properties(data);
        // Somente os aquarios tem decoracoes com movimento.
        data.assets = common_assets{};
        loaded_image_caches_map caches;
        static constexpr uint16_t sizes[][2] = {
#include "generated/dimensions.inc"
        };
        static_assert(std::size(sizes) == unsigned(test_scene_image_id::COUNT));
        static_assert(std::size(sizes) <= MAX_IMAGES_IN_INTERCOSM);
        for (unsigned i = 0; i < std::size(sizes); i++) {
            image_cache c;
            c.original_image_size = {sizes[i][0], sizes[i][1]};
            caches.try_emplace(to_image_id(test_scene_image_id(i)), c);
        }
        populate_flavours_input in{caches, assets.plain_animations, data.flavours};
        test_flavours::populate_character_flavours(in);
        test_flavours::populate_gun_flavours(in);
        test_flavours::populate_backpack_flavours(in);
        test_flavours::populate_other_flavours(in);
        test_flavours::populate_grenade_flavours(in);
        test_flavours::populate_melee_flavours(in);
        if (water)
            aquarium::populate(in, assets);
        data.bot_waypoints.mode = extra ? extra->mode : bot_waypoints_mode::RANDOM_EVERY_ROUND;
        invariants::point_marker spawn;
        spawn.type = point_marker_type::TEAM_SPAWN;
        get_test_flavour(data.flavours, marker).set(spawn);
        auto create = [&](point_marker_type type) {
            spawn.type = type;
            auto slot = data.flavours.template get_for<point_marker>().allocate();
            slot.object.set(spawn);
            return test_point_markers(slot.key.indirection_index);
        };
        patrol = create(point_marker_type::BOT_WAYPOINT_PATROL);
        push = create(point_marker_type::BOT_WAYPOINT_PUSH);
        if (extra && gunGame)
            solo = create(point_marker_type::FFA_SPAWN);
        setup_obstacles(in, assets, level, types);
        return changer_callback_result::DONT_REFRESH;
    });
    auto faction = [](int t) { return t ? faction_type::METROPOLIS : faction_type::RESISTANCE; };
    for (int i = 0; i < level.nstarts; i++) {
        auto &p = level.starts[extra ? level.nstarts - 1 - i : i];
        create_test_scene_entity(world, marker, transformr(vec2(p.x, p.y), float(p.r)))
            .set_associated_faction(faction(p.team));
    }
    if (extra) {
        // Gun Game usa os pontos livres tambem para gerar patrulhas em equipes.
        if (gunGame)
            for (unsigned i = 0; i < extra->solo; ++i) {
                const auto &p = extra->spawns[i];
                create_test_scene_entity(world, solo, transformr(vec2(p.x, p.y), float(p.rotation)));
            }
        for (unsigned i = 0; i < extra->points; ++i) {
            const auto &p = extra->waypoints[i];
            auto entity = create_test_scene_entity(world, p.push ? push : patrol,
                                                   transformr(vec2(p.x, p.y), p.rotation));
            auto &m = entity.get<components::marker>();
            m.faction = p.faction ? faction(p.faction - 1) : faction_type::ANY;
            m.letter = marker_letter_type(p.letter);
            m.camp = p.camp;
            m.camp_look_far = p.far;
            m.camp_secs_min = p.low;
            m.camp_secs_max = p.high;
        }
    }
    for (int i = 0; i < level.nareas; i++) {
        auto &s = level.areas[i];
        auto h = create_test_scene_entity(
            world, s.letter < 0 ? test_area_markers::BUY_AREA : test_area_markers::BOMBSITE_A,
            vec2(s.x, s.y));
        h.set_logical_size(vec2(s.w, s.h));
        h.set_associated_faction(faction(s.team));
        if (s.letter >= 0)
            h.get<components::marker>().letter = marker_letter_type(s.letter);
    }
    for (int i = 0; i < level.count; i++) {
        auto &b = level.walls[i];
        auto h = create_test_scene_entity(world, types[b.profile], transformr(vec2(b.x, b.y), b.angle));
        if (b.flip)
            h.do_flip({bool(b.flip & 1), bool(b.flip & 2)});
        h.set_logical_size(vec2(b.w, b.h));
        if (!level.profile[b.profile].is_static)
            moving.add(i, h.get_id());
    }
    if (water)
        aquarium::add(world, level);
    world.change_common_significant([&](auto &data) {
        auto &island = data.navmesh.islands.emplace_back();
        island.bound = ltrbi(0, 0, (level.width + 63) & ~63, (level.height + 63) & ~63);
        island.cell_size = 64;
        rebuild_navmesh_island_occupied(island, world);
        return changer_callback_result::DONT_REFRESH;
    });
}
