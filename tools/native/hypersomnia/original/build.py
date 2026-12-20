#!/usr/bin/env python3
"""Compilacao direta dos modulos C++20 de Hypersomnia para a S31."""

from pathlib import Path
import os
import sys
import subprocess
import importlib.util
import collision

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("base", HERE.parent / "build.py")
base = importlib.util.module_from_spec(spec)
spec.loader.exec_module(base)
up, src, out = base.UP, base.SRC, base.BUILD / "original"
overlay = out / "overlay"
gen = out / "generated"
run = base.run


def write(p, data):
    p.parent.mkdir(exist_ok=True, parents=True)
    if not p.exists() or p.read_text() != data:
        p.write_text(data)


def generate():
    sub = "cmake/Introspector-generator"
    tool = up / sub
    if not (tool / "src/main.cpp").exists():
        run("git", "-C", up, "sparse-checkout", "add", "/.gitmodules", "/" + sub)
        run("git", "-C", up, "submodule", "update", "--init", "--depth=1", "--", sub)
    expected = subprocess.check_output(["git", "-C", up, "rev-parse", "HEAD:" + sub])
    if expected != subprocess.check_output(["git", "-C", tool, "rev-parse", "HEAD"]):
        raise ValueError("Revisao do gerador divergente")
    run("git", "-C", tool, "diff", "--exit-code", "HEAD")
    # Mesmos grupos de cabecalhos e mesmo modelo do CMakeLists de origem.
    files = [
        src / f
        for f in (
            "hypersomnia_version.h",
            "fp_consistency_tests.h",
            "application/tests_of_traits.cpp",
            "augs/templates/introspect.cpp",
        )
    ]
    for d in (
        "augs",
        "game",
        "view",
        "test_scenes",
        "application",
        "3rdparty/Box2D/Common",
        "3rdparty/Box2D/Dynamics",
    ):
        files.extend((src / d).rglob("*.h"))
    cfg = (
        (src / "introspector_generator_input.cfg.in")
        .read_text()
        .replace("@GENERATED_SOURCES_PATH@", str(gen))
        .replace(
            "@HYPERSOMNIA_HEADERS_WITH_INTROSPECTED_CLASSES_NEWLINE_SEPARATED@",
            "\n".join(str(f) for f in sorted(files) if f.is_file()),
        )
    )
    gen.mkdir(parents=True, exist_ok=True)
    write(out / "input.cfg", cfg)
    exe = out / "generator"
    if not exe.exists() or any(
        f.stat().st_mtime > exe.stat().st_mtime for f in (tool / "src").rglob("*")
    ):
        run("g++", "-std=c++17", "-O1", tool / "src/main.cpp", "-o", exe)
    run(exe, out / "input.cfg")


rand = (
    "randval(0u, static_cast<unsigned>(",
    "randval(uint32_t(0), static_cast<uint32_t>(",
)
limit = ("std::max(1u, ", "std::max<uint32_t>(1u, ")
melee_system = "game/stateless_systems/melee_system.cpp"
pathfinding = "game/detail/pathfinding/pathfinding.cpp"
waypoints = "game/modes/ai/random_waypoints_generator.cpp"
school = "game/stateless_systems/movement_path_system.cpp"
changes = {
    # O passo apenas consulta as animacoes. Evita copiar o banco em cada tick.
    melee_system: [
        (
            "const auto anims = cosm.get_logical_assets().plain_animations;",
            "const auto& anims = cosm.get_logical_assets().plain_animations;",
        )
    ],
    "game/container_sizes.h": [
        ("MAX_IMAGES_IN_INTERCOSM = 5000", "MAX_IMAGES_IN_INTERCOSM = 512")
    ],
    "game/inferred_caches/physics_world_cache.cpp": [
        (
            '#include "physics_world_cache.h"',
            '#include "game/inferred_caches/physics_world_cache.h"',
        )
    ],
    "game/modes/ai/arena_mode_ai.cpp": [limit, rand],
    "game/detail/path_navigation/check_path_deviation.hpp": [
        (
            "std::min(current_idx + DEVIATION_CHECK_RANGE_V",
            "std::min<std::size_t>(current_idx + DEVIATION_CHECK_RANGE_V",
        )
    ],
    "game/modes/ai/tasks/face_heard_approach.hpp": [limit],
    "game/modes/ai/tasks/handle_purchases.hpp": [rand],
    pathfinding: [rand],
    waypoints: [
        limit,
        rand,
        ("randval(0u, 1u << 20)", "randval(uint32_t(0), uint32_t(1) << 20)"),
    ],
    "augs/templates/enum_introspect.h": [
        (
            "std::is_same_v<int32_t, std::underlying_type_t<T>>",
            "sizeof(int32_t) == sizeof(std::underlying_type_t<T>) && std::is_signed_v<std::underlying_type_t<T>>",
        )
    ],
    "game/cosmos/entity_construction.h": [
        ("rng.randval(0u, 100u)", "rng.randval(uint32_t(0), uint32_t(100))")
    ],
    "game/modes/arena_mode.cpp": [
        ("std::max(2u, overridden.value)", "std::max<uint32_t>(2u, overridden.value)"),
        (
            "std::max(2u, in.rules.max_team_score)",
            "std::max<uint32_t>(2u, in.rules.max_team_score)",
        ),
        (
            "std::max(maximal, factions[f].score)",
            "std::max<uint32_t>(maximal, factions[f].score)",
        ),
    ],
    "game/stateless_systems/sentience_system.cpp": [
        (
            '#include "sentience_system.h"',
            '#include "game/stateless_systems/sentience_system.h"',
        ),
        (
            "std::max(1u, static_cast<uint32_t>(std::round(m.regeneration_interval_ms",
            "std::max<uint32_t>(1u, static_cast<uint32_t>(std::round(m.regeneration_interval_ms",
        ),
    ],
}


def prepare():
    base.prepare()
    from content import ensure_assets

    ensure_assets(up, run)
    generate()
    from content import sizes

    from modes import gun_game
    from melee import tables
    import markers
    import aquarium

    aquarium.generate(src, up / "hypersomnia/content", gen, write)
    if os.environ.get("HYPER_NO_SCHOOL_CACHE") != "1":
        changes[school] = aquarium.cache_edits()
    write(gen / "melee.inc", tables(src))
    # Reutiliza o relogio e a conversao de luz do cliente sem a pilha OpenGL.
    effects = (
        src / "view/audiovisual_state/systems/particles_simulation_system.cpp"
    ).read_text()
    start = effects.index("real32 temporary_light::get_attenuation_mult()")
    end = effects.index("void particles_simulation_system::spawn_temporary_lights", start)
    write(gen / "flash.inc", effects[start:end])
    write(gen / "markers.inc", markers.tables(up / "hypersomnia/content"))

    write(gen / "gun_game.hpp", gun_game(src, up / "hypersomnia/content"))
    # A maquina de estados do espectador nao depende do desenho do cliente.
    # Na S31 a pausa deve congelar tambem os tres segundos antes de trocar.
    spectator = (src / "view/mode_gui/arena/arena_spectator_gui.cpp").read_text()
    times = spectator[
        spectator.index("const auto secs_before_") : spectator.index(
            "bool arena_spectator_gui::control"
        )
    ]
    logic = spectator[
        spectator.index("void arena_spectator_gui::hide()") : spectator.index(
            "template void arena_spectator_gui::draw_gui"
        )
    ]
    timer = "when.value().get<std::chrono::seconds>() > secs_before_accepting_inputs_after_death"
    if logic.count(timer) != 1:
        raise ValueError("Temporizador do espectador mudou")
    logic = logic.replace(
        "auto& when = when_local_player_knocked_out;\n\n\t\tif (demo_replay_mode",
        "if (demo_replay_mode",
    )
    logic = logic.replace(
        timer,
        "!mode.conscious_or_can_still_spectate(in, local_player, secs_before_accepting_inputs_after_death)",
    )
    write(gen / "spectator.inc", times + logic)
    write(gen / "dimensions.inc", sizes(src))
    # Reaproveita a selecao e a ordenacao do cliente. A S31 chama uma vez
    # por passo e nao precisa do cache de tempo da interface de desktop.
    gui = src / "view/game_gui"
    system = (gui / "game_gui_system.cpp").read_text()
    character = (gui / "elements/character_gui.h").read_text()
    if "num_numbered_hotbar_buttons = 10;" not in character:
        raise ValueError("Capacidade da barra do cliente mudou")
    start = system.index("void game_gui_system::rebuild_hotbar(")
    start = system.index("auto is_interesting_for_hotbar =", start)
    end = system.index("last_rebuilt_step = current_step;", start)
    write(gen / "hotbar.inc", system[start:end].rstrip() + "\n")
    # A pilha do cliente pode ocupar as duas maos. Preserve a busca por
    # flavour e a escolha da segunda instancia feita pela interface do PC.
    button = (gui / "elements/hotbar_button.cpp").read_text()
    start = button.index("const_entity_handle hotbar_button::get_assigned_entity(")
    end = button.index("\n}", start)
    assigned = (
        button[start : end + 2]
        .replace("hotbar_button::", "")
        .replace(
            "out_stackable_count, int offset)",
            "out_stackable_count = nullptr, int offset = 0)",
        )
    )
    write(gen / "assigned.inc", assigned + "\n")
    character_cpp = (gui / "elements/character_gui.cpp").read_text()
    start = character_cpp.index(
        "wielding_setup character_gui::get_setup_from_button_indices("
    )
    end = character_cpp.index("\n}", start)
    setup = character_cpp[start : end + 2].replace("character_gui::", "")
    setup = setup.replace(
        "const int hotbar_button_index_for_secondary_selection\n",
        "const int hotbar_button_index_for_secondary_selection = -1\n",
    )
    write(gen / "wield.inc", setup + "\n")
    # A escolha do ultimo par e as regras de repetir um atalho pertencem
    # ao cliente. O adaptador apenas entrega a selecao ao solver local.
    start = character_cpp.index(
        "wielding_setup character_gui::make_wielding_setup_for_last_hotbar_selection_setup("
    )
    end = character_cpp.index(
        "\n}", character_cpp.index("void character_gui::save_as_last_setup(", start)
    )
    last = character_cpp[start : end + 2].replace("character_gui::", "")
    start = system.index("void game_gui_system::control_hotbar_button(")
    button_logic = system[start : system.index("\n}", start) + 2].replace(
        "game_gui_system::", ""
    )
    write(gen / "last_setup.inc", last + "\n" + button_logic + "\n")
    start = system.index(
        "auto wielding = gui.make_wielding_setup_for_last_hotbar_selection_setup("
    )
    end = system.index("\n\t\t}", start)
    write(gen / "last_action.inc", system[start:end] + "\n")
    # Usa as mesmas mascaras de colisao do editor, sem compilar sua interface.
    editor = (src / "application/setups/editor/editor_rebuild_resource.hpp").read_text()
    a = editor.index("fixtures->penetrability *= physical.penetrability;")
    end = (
        "fixtures->collision_sound_sensitivity = physical.collision_sound_sensitivity;"
    )
    write(gen / "fixtures.inc", editor[a : editor.index(end, a) + len(end)] + "\n")
    source = (src / "test_scenes/scenes/testbed.cpp").read_text()
    start = source.index("test_mode_ruleset::test_mode_ruleset()")
    arena = source.index("arena_mode_ruleset::arena_mode_ruleset()", start)
    end = source.index("\n}", arena) + 2
    write(
        gen / "rules.cpp",
        '#include "game/modes/arena_mode.h"\n#include "game/modes/test_mode.h"\n'
        '#include "test_scenes/ingredients/ingredients.h"\n' + source[start:end] + "\n",
    )
    # Mantem o laco de vertices e os filtros originais. Somente esta consulta
    # booleana dispensa descobrir qual impacto e o mais proximo.
    los = "game/modes/ai/tasks/line_of_sight.hpp"
    data = (src / los).read_text()
    for marker, replacement in (
        (
            '#include "game/enums/filters.h"',
            '#include "game/enums/filters.h"\n#include "visibility_query.hpp"',
        ),
        (
            "if (!physics.ray_cast_px(si, source_pos, world_px, filter).hit)",
            "if (!visibility.blocked(world_px))",
        ),
    ):
        if data.count(marker) != 1:
            raise ValueError(los + " trecho inesperado " + marker)
        data = data.replace(marker, replacement)
    begin = data.index("{", data.index("bool los_to_any_vertices_of(")) + 1
    write(
        out / "visibility" / los,
        data[:begin]
        + "\n    VertexVisibility visibility(physics, si, source_pos, filter);"
        + data[begin:],
    )
    # O A* original opera apenas na grade. As consultas de fisica e os
    # segmentos de entrada e saida continuam sendo calculados a cada pedido.
    if os.environ.get("HYPER_NO_ROUTES") != "1":
        data = (src / pathfinding).read_text()
        start = data.index(
            "auto heuristic =", data.index(">> find_path_within_island(")
        )
        end = "auto main_path = graph.reconstruct_path(actual_start, actual_target);"
        astar = data[start : data.index(end, start) + len(end)]
        # A BFS das pontas grava cada pai antes de aceitar o candidato.
        # A reconstrucao termina ao alcancar a origem, sem ler o pai dela.
        if (
            data.count("graph.init_all();") != 3
            or data.count("graph.init_parent();") != 1
        ):
            raise ValueError("Conferir inicializacao do grafo de navegacao")
        cached = (
            """
    auto *cache = ArenaRoutes::active;
    if (!island.portals.empty() || source_portal_value || target_portal_index || size.x > 256 || size.y > 256)
        cache = nullptr;
    if (cache && !cache->island)
        cache->island = &island;
    if (cache && cache->island != &island)
        cache = nullptr;
    auto original_search = [&]() -> std::optional<ArenaRoutes::Path> {
        graph.init_all();
"""
            + astar
            + """
        return main_path;
    };
    ArenaRoutes::Path main_path;
    if (cache) {
        const bool hit = cache->read(actual_start, actual_target, main_path);
        const bool reachable = hit || cache->grid.find(graph, actual_start, actual_target, is_walkable,
            [&](vec2u c) { return ::cell_distance_euclidean(c, actual_target); });
        if (reachable && !hit) {
            main_path = graph.reconstruct_path(actual_start, actual_target);
            cache->save(actual_start, actual_target, main_path);
        }
#ifdef HYPER_CHECK_ROUTES
        const auto expected = original_search();
        if (reachable != expected.has_value() || (reachable && *expected != main_path))
            __builtin_trap();
#endif
        if (!reachable)
            return std::nullopt;
    } else {
        auto result = original_search();
        if (!result)
            return std::nullopt;
        main_path = std::move(*result);
    }
"""
        )
        changes[pathfinding].extend(
            [
                ("#include <limits>", '#include <limits>\n#include "routes.hpp"'),
                ("graph.init_all();", ""),
                ("graph.init_parent();", "context.cells_parent.resize(size.area());"),
                (astar, cached),
            ]
        )
    if os.environ.get("HYPER_NO_WAYGRID") != "1":
        # Mantem as filas e o corte do algoritmo de Dial original. Troca
        # apenas a enumeracao dos vizinhos na grade fixa da S31.
        grid = "augs/algorithm/grid_distances.h"
        data = (src / grid).read_text()
        begin = data.index("const auto grid = layout.grid_of(index);")
        end = data.index("});", data.index("for_each_teleport(index,", begin)) + 3
        neighbors = data[begin:end]
        changes[grid] = [
            (
                neighbors,
                """
                if constexpr (requires { is_walkable.visit(index, dist, relax); }) {
                    is_walkable.visit(index, dist, relax);
                } else {
        """
                + neighbors
                + "\n                }",
            )
        ]
        data = (src / waypoints).read_text()
        start = data.index("augs::lower_grid_distances(")
        original = data[start : data.index(");\n\t}", start) + 2]
        start = data.index("std::sort(order.begin()")
        sort = data[start : data.index("});", start) + 3]
        changes[waypoints].extend(
            [
                (
                    '#include "augs/algorithm/grid_distances.h"',
                    '#include "overlay/augs/algorithm/grid_distances.h"\n#include "waypoint_grid.hpp"',
                ),
                (
                    "augs::grids_layout layout;",
                    "augs::grids_layout layout;\n    WaypointGrid links;",
                ),
                (
                    "\n\t}\n\n\tstd::size_t island_of",
                    """
        if (layout.sizes.size() == 1 && layout.total && navmesh.islands[0].portals.empty()) {
            const auto size = layout.sizes[0];
            links.build(size.x, size.y, [&](std::size_t i) { return walkable(i); });
        }
    }

    std::size_t island_of""",
                ),
                (
                    original,
                    """
        if (!links.exits.empty()) {
#ifdef HYPER_CHECK_ROUTES
            auto expected = distances;
            """
                    + original.replace("distances,", "expected,")
                    + """
#endif
            augs::lower_grid_distances(layout, links, nullptr, sources, distances, cutoff);
#ifdef HYPER_CHECK_ROUTES
            if (distances != expected)
                __builtin_trap();
#endif
            return;
        }
        """
                    + original,
                ),
                # A selecao termina assim que preenche as vagas. Nao ordene
                # a cauda descartada. Preserve as chaves e o desempate do PC.
                (
                    sort,
                    """
#ifdef HYPER_CHECK_ROUTES
        auto ordered = order;
        """
                    + sort.replace("order.", "ordered.")
                    + """
#endif
        auto lower_priority = [](const auto& a, const auto& b) {
            return a.first != b.first ? a.first < b.first : a.second > b.second;
        };
        std::make_heap(order.begin(), order.end(), lower_priority);""",
                ),
                ("for (const auto& entry : order) {", "while (!order.empty()) {"),
                (
                    "const auto candidate = entry.second;",
                    """
            std::pop_heap(order.begin(), order.end(), lower_priority);
#ifdef HYPER_CHECK_ROUTES
            if (order.back() != ordered[ordered.size() - order.size()])
                __builtin_trap();
#endif
            const auto candidate = order.back().second;
            order.pop_back();""",
                ),
            ]
        )
    if os.environ.get("HYPER_NO_TREE") != "1":
        changes.update(
            collision.edits(
                src,
                early=os.environ.get("HYPER_NO_EARLY_PAIRS") != "1",
                index=os.environ.get("HYPER_NO_RAY_INDEX") != "1",
            )
        )
    for folder in ("game", "augs/algorithm", "3rdparty/Box2D"):
        for f in (src / folder).rglob("*"):
            if f.suffix in {".h", ".hpp", ".cpp"} and "thread_local " in f.read_text(
                errors="ignore"
            ):
                name = f.relative_to(src).as_posix()
                changes.setdefault(name, []).append(("thread_local ", "static "))
    for name, edits in changes.items():
        data = (src / name).read_text()
        for a, b in edits:
            if a not in data:
                raise ValueError(name + " trecho inesperado " + a)
            data = data.replace(a, b)
        write(overlay / name, data)


def build():
    prepare()
    tool = str(
        sorted(
            (Path.home() / ".espressif/tools/riscv32-esp-elf").glob(
                "*/riscv32-esp-elf/bin/riscv32-esp-elf-g++"
            )
        )[-1]
    )
    prefix = tool[:-3]
    # Mesma ISA e ajuste da CPU usados pelo IDF 6.2 no firmware da Guition.
    arch = "rv32imafcb_zicsr_zifencei_zcb_zcmp_zcmt_xesploop_xespv"
    flags = f"-std=gnu++20 -march={arch} -mtune=esp32s31 -mno-cm-popret -mabi=ilp32f -DHEADLESS=1 -DFORCE_DISABLE_STREFLOP=1 -DFORCE_DISABLE_ENSURE=1 -DNDEBUG -I{overlay} -I{out} -I{src} -I{src}/3rdparty -include {HERE}/platform.hpp -include game/container_sizes.h -Os -ffunction-sections -fdata-sections -Wno-changes-meaning -fmax-errors=6 -msmall-data-limit=0 -fstack-usage"
    host = os.environ.get("HYPER_HOST") == "1"
    dest = out / "host" if host else out
    if host:
        flags = f"-std=gnu++20 -DHEADLESS=1 -DFORCE_DISABLE_STREFLOP=1 -DFORCE_DISABLE_ENSURE=1 -DNDEBUG -I{out} -I{src} -I{src}/3rdparty -O1 -ffunction-sections -fdata-sections -Wno-changes-meaning"
        tool = "g++"
        prefix = ""
    rules = [
        f"cxx = {tool}",
        f"flags = {flags}",
        """rule compile
  command = $cxx $flags $extra -MD -MF $out.d -c $in -o $out
  depfile = $out.d
  deps = gcc
  description = RV32 $in
rule archive
  command = """
        + prefix
        + "ar rcs $out.tmp $in && mv $out.tmp $out",
    ]
    objs = []
    paths = list((src / "game").rglob("*.cpp"))
    paths.sort(
        key=lambda p: (
            p.name
            not in {
                "arena_mode.cpp",
                "cosmos.cpp",
                "gun_system.cpp",
                "standard_solver.cpp",
                "sentience_system.cpp",
                "movement_system.cpp",
                "arena_mode_ai.cpp",
            },
            p,
        )
    )
    paths += sorted((src / "3rdparty/Box2D").rglob("*.cpp"))
    paths += [
        src / ("augs/" + key + ".cpp")
        for key in (
            "math/math",
            "graphics/rgba",
            "string/string_templates",
            "misc/value_meter",
            "misc/randomization",
            "misc/timing/stepped_timing",
            "misc/timing/timer",
            "misc/timing/delta",
        )
    ]
    paths += [
        src / "3rdparty/crc32/crc32.c",
        gen / "enums.cpp",
        HERE / "service.cpp",
        HERE / "platform.cpp",
    ]
    paths += [
        src / "test_scenes/ingredients" / (key + ".cpp")
        for key in ("wsad_player", "guns", "grenades", "melee_weapons", "obstacles")
    ]
    paths += [gen / "rules.cpp", src / "test_scenes/ingredients/backpack.cpp"]
    paths.append(src / "test_scenes/test_scene_flavours.cpp")
    paths += [
        src / "test_scenes" / ("test_scene_" + key + ".cpp")
        for key in ("recoil_players", "physical_materials", "sentience_properties")
    ]
    host_patches = (
        melee_system,
        pathfinding,
        waypoints,
        school,
        collision.CONTACTS,
        *collision.INDEX_FILES,
    )
    for f in paths:
        if f.name.endswith("_tests.cpp"):
            continue
        rel = f.relative_to(src).as_posix() if f.is_relative_to(src) else f.name
        obj = "obj/" + rel + ".o"
        objs.append(obj)
        patched = rel in changes and (not host or rel in host_patches)
        rules.append(f"build {obj}: compile {overlay / rel if patched else f}")
        extra = (
            "-DBUILD_TEST_SCENES=1"
            if rel.startswith("test_scenes/") or f.name in ("service.cpp", "rules.cpp")
            else ""
        )
        if collision.RAYS in changes:
            if rel in collision.INDEX_FILES:
                extra += f" -iquote{HERE} -include {HERE}/ray_index.hpp"
            if (
                host
                and rel == collision.WORLD
                and os.environ.get("HYPER_VALIDATE_INDEX") == "1"
            ):
                extra += " -DHYPER_VALIDATE_INDEX"
            if rel == "game/modes/ai/arena_mode_ai.cpp":
                extra += " -DHYPER_RAY_INDEX"
        if rel in (pathfinding, waypoints):
            extra += f" -iquote{HERE}"
            if host and os.environ.get("HYPER_CHECK_ROUTES") == "1":
                extra += " -DHYPER_CHECK_ROUTES"
        if rel == "game/modes/ai/arena_mode_ai.cpp":
            extra += f" -iquote{out}/visibility -iquote{HERE}"
            if host and os.environ.get("HYPER_CHECK_RAYS") == "1":
                extra += " -DHYPER_CHECK_RAYS"
        if f.name == "enums.cpp":
            extra += " -include array -include augs/templates/enum_introspect.h"
        # A simulacao acessa estes modulos em todos os passos da arena.
        # O resto continua em -Os para limitar o uso do slot de OTA.
        if not host and f.name in {
            "service.cpp",
            "arena_mode_ai.cpp",
            "pathfinding.cpp",
            "random_waypoints_generator.cpp",
            "visibility_system.cpp",
            "standard_solver.cpp",
            "movement_system.cpp",
            "ray_casts.cpp",
            "gun_system.cpp",
            "missile_system.cpp",
        }:
            extra += " -O2 -fno-math-errno"
        if rel == school and not host:
            extra += " -O3 -fno-math-errno"
        if rel.startswith("3rdparty/Box2D/"):
            # O perfil de dez jogadores concentra as consultas na arvore de colisao.
            # Mantem a ordem das operacoes de ponto flutuante, inclusive na S31.
            extra += " -O3 -fno-math-errno -ffp-contract=off"
        if patched:
            extra += f" -iquote{f.parent}"
        if extra:
            rules.append("  extra = " + extra)
    rules.append("build libhypersomnia.a: archive " + " ".join(objs))
    write(dest / "build.ninja", "\n".join(rules) + "\n")
    run(
        "ninja", "-C", dest, "-k", "0", "-j", os.environ.get("JOBS", "7"), *sys.argv[1:]
    )


if __name__ == "__main__":
    build()
