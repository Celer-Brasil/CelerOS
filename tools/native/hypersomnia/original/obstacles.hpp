#pragma once
#include "bridge.hpp"

using WallId = test_plain_sprited_bodies;
static constexpr WallId stockWalls[] = {WallId::CRATE,
                                        WallId::HARD_WOODEN_WALL,
                                        WallId::AQUARIUM_GLASS,
                                        WallId::AQUARIUM_GLASS_START,
                                        WallId::LAB_WALL,
                                        WallId::LAB_WALL_SMOOTH_END,
                                        WallId::LAB_WALL_CORNER_CUT,
                                        WallId::LAB_WALL_CORNER_SQUARE,
                                        WallId::SNACKBAR,
                                        WallId::BOX_COLLIDER_METAL};
static bool valid_obstacles(const Level &l) {
    if (l.magic != LevelMagic || l.profiles > MaxProfiles || l.count > MaxBodies)
        return false;
    for (int i = 0; i < l.profiles; i++) {
        auto &p = l.profile[i];
        if (!p.w || !p.h || p.kind > std::size(stockWalls) || p.material > 3 || p.points > 32 ||
            p.indices > 128 || p.texture >= MaxTextures || (p.kind && bool(p.is_static) != (p.kind != 1)))
            return false;
        for (int j = 0; j < p.indices; j++)
            if (p.partition[j] >= p.points)
                return false;
    }
    int n = 0;
    for (int i = 0; i < l.count; i++) {
        auto &b = l.walls[i];
        if (b.profile >= l.profiles || !b.w || !b.h || !std::isfinite(b.x) || !std::isfinite(b.y) ||
            !std::isfinite(b.angle))
            return false;
        if (!l.profile[b.profile].is_static && ++n > MaxMovers)
            return false;
    }
    return true;
}

// As entidades sao recriadas a partir da copia limpa em cada rodada.
// O identificador original e o indice no mapa permanecem estaveis.
struct MobileSet {
    unsigned count = 0;
    entity_id ids[MaxMovers];
    uint16_t index[MaxMovers];
    void add(int i, entity_id id) {
        index[count] = i;
        ids[count++] = id;
    }
    void read(const cosmos &world, Frame &out) const {
        out.moving = 0;
        for (unsigned i = 0; i < count; i++) {
            if (auto h = world[ids[i]]) {
                auto tr = h.get_logic_transform();
                auto d = vec2::from_degrees(tr.rotation);
                out.bodies[out.moving++] = {short(tr.pos.x), short(tr.pos.y), short(d.x * 1024),
                                            short(d.y * 1024), index[i]};
            }
        }
    }
};
real32 get_material_penetrability(test_scene_physical_material_id);

static void setup_obstacles(populate_flavours_input in, all_logical_assets &assets, const Level &level,
                            WallId *types) {
    test_flavours::populate_crate_flavours(in);
    auto &pool = in.flavours.get_for<plain_sprited_body>();
    static_assert(unsigned(test_scene_image_id::COUNT) + MaxProfiles <= MAX_IMAGES_IN_INTERCOSM);
    for (unsigned i = 0; i < level.profiles; i++) {
        const auto &physical = level.profile[i];
        auto image = to_image_id(test_scene_image_id(unsigned(test_scene_image_id::COUNT) + i));
        if (physical.kind) {
            types[i] = stockWalls[physical.kind - 1];
            image = pool[to_raw_flavour_id(types[i])].get<invariants::sprite>().image_id;
        } else {
            auto slot = pool.allocate();
            types[i] = WallId(slot.key.indirection_index);
            auto &meta = slot.object;
            if (physical.is_static)
                test_flavours::add_standard_static_body(meta);
            else
                test_flavours::add_standard_dynamic_body(meta);
            meta.get<invariants::sprite>().set(image, vec2i(physical.w, physical.h), white);
            meta.get<invariants::render>().layer = render_layer::SOLID_OBSTACLES;
            auto &body = meta.get<invariants::rigid_body>();
            body.damping.linear = physical.linear_damping;
            body.damping.angular = physical.angular_damping;
            auto *fixtures = &meta.get<invariants::fixtures>();
            using M = test_scene_physical_material_id;
            constexpr M materials[] = {M::METAL, M::WOOD, M::GLASS, M::VENT};
            const auto material = materials[physical.material];
            fixtures->material = to_physical_material_id(material);
            fixtures->penetrability = get_material_penetrability(material);
            fixtures->max_ricochet_angle = material == M::GLASS ? 40 : material == M::WOOD ? 10 : 20;
#include "generated/fixtures.inc"
        }
        auto &shape = assets.get_offsets(image).non_standard_shape;
        for (int j = 0; j < physical.points; j++)
            shape.source_polygon.push_back(vec2(physical.vertices[j][0], physical.vertices[j][1]));
        for (int j = 0; j < physical.indices; j++)
            shape.convex_partition.push_back(physical.partition[j]);
    }
}
