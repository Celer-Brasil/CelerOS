"""Converte poses e contornos dos arquivos .meta.json em tabelas do Cosmos."""

import json

MELEE = (
    "fury_thrower",
    "electric_rapier",
    "cyan_scythe",
    "poseidon",
    "yellow_dagger",
    "assault_rattle_1",
    "mini_knife",
    "sword",
)
MOTIONS = (("walk", 5), ("prim", 6), ("prim_return", 3), ("secd", 6))


def frames():
    for team in ("resistance", "metropolis"):
        for motion, count in MOTIONS:
            for i in range(1, count + 1):
                yield f"{team}_torso_knife_{motion}_{i}"


def tables(src):
    gfx = src.parent / "hypersomnia/content/gfx"

    def read(item):
        return json.loads((gfx / (item + ".meta.json")).read_text())["offsets"]

    def transform(tr):
        return f"{{{{{tr['pos'][0]},{tr['pos'][1]}}},{float(tr['rotation'])}f}}"

    def row(data):
        return "{" + ",".join(map(str, data)) + "},"

    hands = []
    for key in frames():
        t = read(key)["torso"]
        hands.append(row([transform(t[k]) for k in ("primary_hand", "secondary_hand", "head", "shoulder")]))
    weapons = []
    for key in MELEE:
        offsets = read(key)
        shape = offsets["non_standard_shape"]
        polygon = shape["source_polygon"]
        parts = shape.get("convex_partition", [])
        if not 3 <= len(polygon) <= 32 or len(parts) > 128:
            raise ValueError(key)
        verts = "{" + ",".join("{" + str(float(x)) + "f," + str(float(y)) + "f}" for x, y in polygon) + "}"
        weapons.append(
            row(
                [
                    "I::" + key.upper(),
                    transform(offsets["item"]["hand_anchor"]),
                    len(polygon),
                    len(parts),
                    verts,
                    "{" + ",".join(map(str, parts)) + "}",
                ]
            )
        )
    return "\n".join(
        [
            "static constexpr Grip grips[]={",
            *hands,
            "};",
            "static constexpr Blade blades[]={",
            *weapons,
            "};",
            "",
        ]
    )
