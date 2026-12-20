// Confere os corpos que o Box2D criou. As contagens do conversor sozinhas
// nao garantem que a mascara ou a forma chegaram ao mundo fisico.
#include "game/modes/arena_mode.hpp"
#include "game/cosmos/solvers/standard_solver.h"
#include "setup.hpp"
#include "sight.hpp"
#include "sight_mask.hpp"
#include "routes.hpp"
#include "game/detail/pathfinding/pathfinding.h"
#include "game/modes/mode_helpers.h"
#include "game/cosmos/just_create_entity_functional.h"
#include "game/modes/detail/create_random_waypoints.hpp"
#include "lz4/lz4.h"
#include <cstdio>
#include <fstream>
#undef NDEBUG
#include <cassert>

static Atlas atlas;
extern "C" unsigned hyper_call(void *, int, void *);
static void checkMarkers(Level l, int map) {
    constexpr unsigned spawns[] = {27, 37, 99};
    constexpr unsigned points[] = {0, 0, 11};
    assert(!editor_markers::lookup(l));
    l.mode = GunFree;
    ++l.starts[0].x;
    assert(!editor_markers::lookup(l));
    --l.starts[0].x;
    const auto *defs = editor_markers::lookup(l);
    assert(defs && defs->solo == spawns[map] && defs->points == points[map]);
    for (auto mode : {GunFree, GunTeams, PcDefusal}) {
        l.mode = mode;
        l.quota = MaxBots;
        l.team = mode == GunTeams;
        auto world = std::make_unique<cosmos>();
        world->set_clock_timing(Hz, 1, 1);
        MobileSet moving;
        load_map(*world, l, moving);
        const bool gun = mode != PcDefusal;
        unsigned solo = gun ? defs->solo : 0;
        assert(get_num_faction_spawns(*world, faction_type::ANY) == solo);
        auto input = gather_random_waypoints_input(*world, gun, {});
        assert(input.resistance_spawns.size() + input.metropolis_spawns.size() == l.nstarts + solo);
        assert(input.existing.size() == points[map]);
        assert(world->get_common_significant().bot_waypoints.mode ==
               (map == 2 ? bot_waypoints_mode::YOURS_AND_GENERATED : bot_waypoints_mode::RANDOM_EVERY_ROUND));
        unsigned far = 0, resistance = 0, patrols = 0;
        world->for_each_having<invariants::point_marker>([&](auto h) {
            if (h.template get<invariants::point_marker>().type != point_marker_type::BOT_WAYPOINT_PATROL)
                return;
            auto &marker = h.template get<components::marker>();
            ++patrols;
            far += marker.camp_look_far;
            resistance += marker.faction == faction_type::RESISTANCE;
            assert(!marker.camp && marker.camp_secs_min == 2 && marker.camp_secs_max == 10);
        });
        assert(patrols == points[map] && far == (map == 2 ? 4u : 0u) && resistance == (map == 2 ? 1u : 0u));
        world.reset();
        // O primeiro passo inclui a integracao do Box2D. Compare com a origem do editor.
        Frame f{};
        assert(hyper_call(&l, 1, &l) && hyper_call(&l, 2, &f) && f.actors == MaxBots);
        for (unsigned i = 0; i < f.actors; ++i) {
            auto &p = f.actor[i];
            auto near = [&](auto &s) { return std::abs(s.x - p.x) <= 4 && std::abs(s.y - p.y) <= 4; };
            if (mode == GunFree)
                assert(std::any_of(defs->spawns, defs->spawns + solo, near));
            else
                assert(std::any_of(l.starts, l.starts + l.nstarts,
                                   [&](auto &s) { return s.team == p.team && near(s); }));
        }
        printf("Marcadores mapa=%d modo=%d solo=%u patrulhas=%u jogador=(%d,%d) OK\n", map, mode, solo,
               patrols, f.actor[0].x, f.actor[0].y);
        hyper_call(&l, -1, nullptr);
    }
}
static void checkVision(Level level, int kind) {
    int profile = 0;
    while (profile < level.profiles && level.profile[profile].kind != kind)
        ++profile;
    assert(profile < level.profiles);
    level.count = 1;
    level.walls[0] = {1224, 600, 0, 32, 320, uint8_t(profile), 0};
    auto owner = std::make_unique<cosmos>();
    auto &world = *owner;
    world.set_clock_timing(Hz, 1, 1);
    MobileSet moving;
    load_map(world, level, moving);
    SightQuery query(level);
    Sight out{};
    SightMask mask;
    fog_of_war_settings fog;
    transformr eye(vec2(1024, 600), 0);
    auto look = [&](vec2 dir) {
        query.solve(world, {}, eye, dir, fog, out);
        assert(out.active && out.count && !out.overflow);
        mask.build(out);
    };
    look({1, 0});
    printf("Visao material=%d setores=%d frente=%d atras=%d acima=%d esquerda=%d\n", kind, out.count,
           mask.seen(280, 150), mask.seen(350, 150), mask.seen(350, 35), mask.seen(200, 150));
    assert(mask.seen(280, 150) && !mask.seen(200, 150));
    assert(!mask.seen(260, 50) && mask.seen(280, 50));
    assert(mask.seen(350, 150) == (kind == 3));
    assert(mask.seen(350, 35));
    assert(mask.intersects(350, 150, 10) == (kind == 3));
    assert(!mask.seen(-1, 5) && !mask.seen(20, ViewH));
    look({-1, 0});
    assert(mask.seen(200, 150) && !mask.seen(280, 150));
    look({0, -1});
    assert(mask.seen(256, 30) && !mask.seen(256, 260));
    fog.angle = 360;
    query.solve(world, {}, eye, vec2(1, 0), fog, out);
    assert(!out.active && !out.count);
}
static void checkRoutes() {
    pathfinding_context ctx;
    cosmos_navmesh_island island;
    island.cell_size = 64;
    auto resize = [&](int n) {
        island.bound = ltrbi(0, 0, n * 64, n * 64);
        island.resize_to_bounds();
    };
    auto check = [&](ArenaRoutes &routes, vec2u from, vec2u to) {
        auto solve = [&] {
            return find_path_within_island(island, cell_to_world(island, from), cell_to_world(island, to),
                                           std::nullopt, nullptr, &ctx);
        };
        assert(!ArenaRoutes::active);
        auto reference = solve();
        ArenaRoutes::active = &routes;
        assert(solve() == reference);
        assert(solve() == reference);
        ArenaRoutes::active = nullptr;
        return reference;
    };
    // Todas as grades 3x3 e todos os pares ordenados. Inclui os cantos bloqueados,
    // destinos isolados e pontas dentro de paredes, sempre reutilizando o contexto.
    resize(3);
    for (int walls = 0; walls < 512; ++walls) {
        ArenaRoutes routes;
        for (int i = 0; i < 9; ++i)
            island.occupied[i] = (walls >> i) & 1;
        for (unsigned i = 0; i < 9; ++i)
            for (unsigned j = 0; j < 9; ++j) {
                auto path = check(routes, {i % 3, i / 3}, {j % 3, j / 3});
                if (walls == 10 && i == 0 && j == 4)
                    assert(!path);
            }
    }
    // Indice 65535 no ultimo canto. O eixo de 257 celulas exige a busca normal.
    for (unsigned n : {256u, 257u}) {
        ArenaRoutes routes;
        resize(n);
        auto path = check(routes, {n - 1, n - 1}, {0, 0});
        assert(path && path->size() == n);
        if (n > 256)
            assert(routes.grid.exits.empty());
    }
    printf("Rotas OK, 41472 pares em 512 grades e limites de 256 e 257 celulas\n");
}
int main(int argc, char **argv) {
    assert(argc == 2);
    checkRoutes();
    int map = 0;
    for (auto name : {"fy_minilab", "de_silo", "de_cyberaqua"}) {
        std::ifstream file(std::string(argv[1]) + "/v08_" + name + ".hc", std::ios::binary);
        std::vector<char> data((std::istreambuf_iterator<char>(file)), {});
        assert(LZ4_decompress_safe(data.data(), (char *)&atlas, data.size(), sizeof atlas) == sizeof atlas);
        auto &l = atlas.level;
        assert(valid_obstacles(l));
        checkMarkers(l, map);
        auto old = l.walls[0].profile;
        l.walls[0].profile = l.profiles;
        assert(!valid_obstacles(l));
        l.walls[0].profile = old;
        auto owner = std::make_unique<cosmos>();
        auto &world = *owner;
        world.set_clock_timing(Hz, 1, 1);
        MobileSet moving;
        load_map(world, l, moving);
        int count = 0, dynamic = 0, custom = 0, multi = 0, transparent = 0, glass = 0, wood = 0, vent = 0;
        int corners = 0;
        const auto &box = world.get_solvable_inferred().physics.get_b2world();
        for (auto *b = box.GetBodyList(); b; b = b->GetNext()) {
            auto h = world[b->GetUserData()];
            auto fixtures = h.find<invariants::fixtures>();
            if (!fixtures)
                continue;
            ++count;
            dynamic += b->GetType() == b2_dynamicBody;
            wood += fixtures->material == to_physical_material_id(test_scene_physical_material_id::WOOD);
            vent += fixtures->material == to_physical_material_id(test_scene_physical_material_id::VENT);
            auto *first = b->GetFixtureList();
            assert(first);
            auto &filter = first->GetFilterData();
            transparent += !(filter.maskBits & (1 << int(filter_category::FLYING_BULLET)));
            glass += bool(filter.categoryBits & (1 << int(filter_category::GLASS_OBSTACLE)));
            const auto &shape = world.get_logical_assets().get_offsets(h.get_image_id()).non_standard_shape;
            if (!shape.empty()) {
                ++custom;
                assert(first->GetShape()->GetType() == b2Shape::e_polygon);
                if (!shape.convex_partition.empty()) {
                    assert(first->GetNext());
                    ++multi;
                } else {
                    auto *poly = static_cast<const b2PolygonShape *>(first->GetShape());
                    assert(poly->m_count > 3);
                    if (h.get_flavour_id().raw.indirection_index == unsigned(WallId::LAB_WALL_CORNER_CUT)) {
                        // O recorte do arquivo fica no canto inferior esquerdo.
                        // Confere tambem o espelhamento de cada instancia no mundo.
                        auto flip = h.calc_flip_flags();
                        const auto size = h.get_logical_size();
                        float x = world.get_si().get_meters(size.x * .35f);
                        float y = world.get_si().get_meters(size.y * .35f);
                        if (flip && flip->horizontally)
                            x = -x;
                        if (flip && flip->vertically)
                            y = -y;
                        b2Transform local;
                        local.SetIdentity();
                        assert(poly->m_count == 5);
                        assert(!poly->TestPoint(local, b2Vec2(-x, y)));
                        assert(poly->TestPoint(local, b2Vec2(x, -y)));
                        ++corners;
                    }
                }
            }
        }
        printf("Box2D %s total=%d moveis=%d formas=%d compostas=%d atravessaveis=%d transparentes=%d "
               "madeira=%d ventilacao=%d\n",
               name, count, dynamic, custom, multi, transparent, glass, wood, vent);
        constexpr int bodies[] = {77, 89, 306}, movers[] = {19, 8, 38}, polygons[] = {23, 0, 85};
        assert(count == bodies[map] && count == l.count);
        assert(dynamic == movers[map] && moving.count == unsigned(dynamic));
        assert(custom == polygons[map]);
        constexpr int cut[] = {14, 0, 72};
        assert(corners == cut[map]);
        if (map == 0)
            assert(glass == 6 && wood >= 19 && vent == 1);
        if (map == 1)
            assert(transparent == 12 && glass == 8);
        if (map == 2)
            assert(multi > 0 && glass >= 8 && wood >= 6 && vent >= 42);
        if (!map) {
            checkVision(l, 5);
            checkVision(l, 3);
        }
        ++map;
    }
}
