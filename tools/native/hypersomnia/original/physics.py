"""Dados fisicos do editor. A ordem das entradas oficiais acompanha stockWalls."""

import json
from math import radians, cos, sin

STOCK = (
    "crate",
    "hard_wooden_wall",
    "aquarium_glass",
    "aquarium_glass_start",
    "lab_wall",
    "lab_wall_smooth_end",
    "lab_wall_corner_cut",
    "lab_wall_corner_square",
    "snackbar",
    "box_collider_metal",
)


def profile(name, file, resource):
    p = resource.get("as_physical", {})
    kind = 0
    shape = p.get("custom_shape", {})
    if name in STOCK:
        kind = STOCK.index(name) + 1
        meta = file.with_suffix(".meta.json")
        if meta.exists():
            shape = json.loads(meta.read_text())["offsets"]["non_standard_shape"]
    vertices = shape.get("source_polygon", [])
    indices = shape.get("convex_partition", [])
    if (
        len(vertices) > 32
        or len(indices) > 128
        or any(not 0 <= i < len(vertices) for i in indices)
    ):
        raise ValueError("Forma invalida " + name)
    values = [
        kind,
        ("metal", "wood", "glass", "vent").index(p.get("material", "metal")),
        *resource.get("size", (0, 0)),
        int(p.get("is_static", kind > 1)),
        *(
            int(p.get("is_" + field + "_through", False))
            for field in ("walk", "see", "throw", "melee_throw", "shoot")
        ),
        p.get("density", 0.7),
        p.get("friction", 0),
        p.get("bounciness", 0.2),
        p.get("penetrability", 1),
        p.get("linear_damping", 6.5),
        p.get("angular_damping", 6.5),
        p.get("collision_sound_sensitivity", 1),
        len(vertices),
        len(indices),
        *(v for xy in vertices for v in xy),
        *indices,
    ]
    return "profile " + " ".join(map(str, values))


def expand(nodes):
    # Parte estrutural de editor_rebuild_prefab_nodes.hpp. Os dois aquarios
    # de Minilab tem cantos inferiores desativados e tampas de 32 unidades.
    for n in nodes:
        if n["type"] != "aquarium":
            yield n
            continue
        angle = n.get("rotation", 0)
        cs, sn = cos(radians(angle)), sin(radians(angle))
        x, y = n["pos"]
        w, h = (v - 64 for v in n["size"])
        u, v = w // 2, h // 2

        def child(t, dx, dy, r=0, size=None, **kw):
            obj = dict(
                type=t,
                pos=[x + cs * dx - sn * dy, y + sn * dx + cs * dy],
                rotation=r + angle,
                layer_alpha=n["layer_alpha"],
                **kw,
            )
            if size:
                obj["size"] = size
            return obj

        for s in (-1, 1):
            yield child("aquarium_sand_1", s * u / 2, s * v / 2, size=[u, v])
            yield child("aquarium_sand_2", s * u / 2, -s * v / 2, size=[u, v])
        yield child("dune_big", -u / 4.5, 0)
        yield child("dune_big", u / 3.5, v / 2.5)
        yield child("water_color_overlay", 0, 0, size=[w, h])
        yield child("lab_wall", 0, -v - 16, 180, [w, 32])
        flip = n.get("flip_glass_vertically", False)
        off = n.get("glass_start_offset", 10)
        for s in (-1, 1):
            yield child("lab_wall", s * (u + 16), 0, -s * 90, [h, 32])
            yield child(
                "lab_wall_corner_cut", s * (u + 16), -v - 16, 90 if s < 0 else 180
            )
            if n.get("wall_bottom_corners", True):
                yield child(
                    "lab_wall_corner_cut", s * (u + 16), v + 16, 0 if s < 0 else 270
                )
            flips = dict(flip_horizontally=s > 0, flip_vertically=flip)
            yield child("lab_wall_smooth_end", s * (u - 23), v + 16, **flips)
            yield child(
                "aquarium_glass_start", s * (u - 46 - 45 + off), v + 16, **flips
            )
        yield child(
            "aquarium_glass",
            0,
            v + 16,
            size=[w - 2 * (46 + 90 - off), 32],
            flip_vertically=flip,
        )
