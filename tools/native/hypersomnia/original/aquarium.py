"""Extrai do editor as populacoes, as regras e as animacoes dos aquarios."""

import json
import re
import struct

from levels import FISH, NAMES, fish_frames


def cache_edits():
    # A posicao de um vizinho pode mudar no meio do passo. A consulta usa
    # a transformacao atual e preserva a ordem de atualizacao do Cosmos.
    grids = "auto& grids = cosm.get_solvable_inferred({}).organisms;"
    return [
        (
            grids,
            grids
            + """
    struct Sample {
        entity_id id;
        transformr pose;
        vec2 dir, tip;
    } samples[64]{};
    auto sample = [&](const auto& h, const transformr& t) {
        const entity_id id = h.get_id();
        auto& s = samples[id.raw.indirection_index % 64];
        if (s.id != id || s.pose.pos != t.pos || s.pose.rotation != t.rotation) {
            s.id = id;
            s.pose = t;
            s.dir = t.get_direction();
            s.tip = t.pos + s.dir * (h.get_logical_size().x / 2);
        }
        return s;
    };""",
        ),
        (
            "const auto tip_pos = subject.get_logical_tip(transform);",
            "const auto self = sample(subject, transform); const auto tip_pos = self.tip;",
        ),
        (
            "const auto current_dir = transform.get_direction();",
            "const auto current_dir = self.dir;",
        ),
        (
            "const auto neighbor_tip = typed_neighbor.get_logical_tip(neighbor_transform);",
            "const auto other = sample(typed_neighbor, neighbor_transform); const auto neighbor_tip = other.tip;",
        ),
        (
            "callback(typed_neighbor, neighbor_transform, neighbor_tip);",
            "callback(typed_neighbor, neighbor_transform, neighbor_tip, other.dir);",
        ),
        (
            "const auto& neighbor_transform, const auto& neighbor_tip) {",
            "const auto& neighbor_transform, const auto& neighbor_tip, const auto& neighbor_dir) {",
        ),
        (
            "neighbor_transform.get_direction() * neighbor_path.last_speed",
            "neighbor_dir * neighbor_path.last_speed",
        ),
    ]


def generate(src, content, gen, write):
    editor = src / "application/setups/editor"
    defaults = (editor / "nodes/editor_prefab_node_editable.h").read_text()
    prefab = (editor / "official/create_official_prefabs.h").read_text()
    species = re.findall(r"a\.fish_\d = m\[test_dynamic_decorations::(\w+)\]", prefab)
    if species != [s.upper() for s in FISH] + ["RAINBOW_DRAGON_FISH"]:
        raise ValueError("Tipos do aquario divergentes")
    animation = (src / "test_scenes/test_scene_animations.cpp").read_text()
    rows = []
    for key in species[:5]:
        files = fish_frames(content / "gfx", key.lower())
        sizes = {struct.unpack(">II", file.read_bytes()[16:24]) for file in files}
        (size,) = sizes
        ms = re.search(rf"test_scene_image_id::{key}_1,\s+(\d+)\.0f", animation)[1]
        rows.append(
            f"{{{len(files)}, {ms}, {max(size)}, test_scene_image_id::{key}_1}}"
        )
    write(gen / "fish_frames.inc", ",\n".join(rows) + "\n")
    source = (src / "test_scenes/ingredients/decorations.cpp").read_text()
    body = source[
        source.index("const auto bubble_neon") : source.index("auto insect_flavour")
    ]
    body += source[
        source.index("auto set_fish_shadow") : source.index(
            "#if 0", source.index("auto set_fish_shadow")
        )
    ]
    write(gen / "fish_flavours.inc", body)
    editor_code = (editor / "editor_rebuild_prefab_nodes.hpp").read_text()
    start = editor_code.index("auto spawn_multiple_of")
    spawn = editor_code[start : editor_code.index("\n\t\t};", start) + 5]
    # No toolchain RV32, uint32_t e unsigned long.
    write(
        gen / "fish_spawn.inc",
        spawn.replace("std::min(count, 50u)", "std::min<uint32_t>(count, 50u)"),
    )
    code = []
    for name in NAMES:
        data = json.loads((content / f"arenas/{name}/{name}.json").read_text())
        nodes = {n["id"]: n for n in data["nodes"]}
        island = next(n for n in nodes.values() if n["type"] == "nav_island")
        w, h = island["size"]
        ox, oy = (s // 2 - round(p) for s, p in zip((w, h), island["pos"]))
        for layer in reversed(data["layers"]):
            if not layer.get("active", True):
                continue
            active = [
                nodes[k]
                for k in reversed(layer.get("nodes", []))
                if nodes[k].get("active", True)
            ]
            swimmers = [n for n in active if n["type"].upper() in species]
            for node in active:
                explicit = node["type"] == "organism_area" and swimmers
                if not explicit and node["type"] != "aquarium":
                    continue
                width, height = node["size"]
                x, y = round(node["pos"][0]) + ox, round(node["pos"][1]) + oy
                rotation = round(node.get("rotation", 0))
                code.append(f"if (level.width == {w} && level.height == {h}) {{")
                if explicit:
                    code.append(f"auto area = marker({x},{y},{width},{height});")
                    for n in swimmers:
                        fish = n["type"].upper()
                        px, py = round(n["pos"][0]) + ox, round(n["pos"][1]) + oy
                        if abs(px - x) * 2 > width or abs(py - y) * 2 > height:
                            raise ValueError(n)
                        angle = round(n.get("rotation", 0))
                        code.append(
                            f"spawn(area,F::{fish},transformr(vec2({px},{py}),{angle}));"
                        )
                else:

                    def option(key):
                        return node.get(
                            key, int(re.search(rf"uint32_t {key} = (\d+)", defaults)[1])
                        )

                    counts = []
                    for i, key in enumerate(species, 1):
                        item = node.get(f"fish_{i}", key.lower())
                        if item and item != key.lower():
                            raise ValueError(item)
                        counts.append(option(f"fish_{i}_count") if item else 0)
                    if rotation not in (0, -180, 180):
                        raise ValueError(rotation)
                    code.append(
                        f"school({x},{y},{rotation},{width - 64},{height - 64},"
                        f"{option('fish_seed')},{{{','.join(map(str, counts))}}});"
                    )
                code.append("}")
    write(gen / "fish_areas.inc", "\n".join(code) + "\n")
