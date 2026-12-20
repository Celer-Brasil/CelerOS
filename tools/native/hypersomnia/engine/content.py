"""Conversao dos nos ativos da arena e das ancoras dos sprites de fy_minilab."""

import json

PATTERNS = [
    "/src/",
    "/LICENSE.md",
    "/BUILDING.md",
    "/CMakeLists.txt",
    "/README.md",
    "/hypersomnia/content/README.md",
    "/hypersomnia/content/arenas/*/*.json",
    "/hypersomnia/content/gfx/*.png",
    "/hypersomnia/content/gfx/*.meta.json",
    "/hypersomnia/content/gfx/soil.jpg",
    "!/hypersomnia/content/gfx/necessary/",
]


def manifest(up, out, run):
    content = up / "hypersomnia/content"
    gfx = content / "gfx"
    if not (gfx / "soil.jpg").exists() or not (gfx / "cyberspray.png").exists():
        run("git", "-C", up, "sparse-checkout", "set", "--no-cone", *PATTERNS)
    run("git", "-C", up, "diff", "--exit-code", "HEAD", "--", "hypersomnia/content")
    m = json.loads((content / "arenas/fy_minilab/fy_minilab.json").read_text())
    by_id = {n["id"]: n for n in m["nodes"]}
    nodes = [by_id[k] for layer in reversed(m["layers"]) if layer.get("active", True) for k in layer["nodes"]]
    bounds = next(n for n in nodes if n["type"] == "nav_island")
    assert bounds["size"] == [5632, 3072]
    ox, oy = [size // 2 - round(x) for size, x in zip(bounds["size"], bounds["pos"])]
    lines = []
    for faction in ("RESISTANCE", "METROPOLIS"):
        pts = [
            n["pos"] for n in nodes if n["type"] == "team_spawn" and n.get("faction", "RESISTANCE") == faction
        ]
        for y in (-3, 383):
            p = min(pts, key=lambda p: (abs(p[1] - y), abs(p[0])))
            lines.append(f"{round(p[0]) + ox} {round(p[1]) + oy}")
    aliases = dict(hard_wooden_wall="brick_wall", cyber_panel="console_light_1", road_dirt="road_front_dirt")
    solid = {"hard_wooden_wall", "crate", "lab_wall", "lab_wall_corner_cut", "snackbar"}
    lines.append(" ".join(str(i) for i in m["settings"]["ambient_light_color"][:3]))
    for n in nodes:
        t = n["type"]
        name = aliases.get(t, t)
        x, y = round(n["pos"][0]) + ox, round(n["pos"][1]) + oy
        if t == "point_light":
            radius = n["falloff"]["radius"]
            lines.append(
                "light "
                + " ".join(map(str, [x, y, radius, *n["color"][:3], n["falloff"].get("intensity", 1)]))
            )
            continue
        file = name + (".jpg" if name == "soil" else ".png")
        if not (gfx / file).exists():
            if t in solid:
                raise ValueError(name)
            continue
        w, h = n.get("size", [0, 0])
        layer = 2 if t in solid else (0 if t in ("soil", "water_room_floor", "road", "road_dirt") else 1)
        lines.append(f"{file} {x} {y} {w} {h} {round(n.get('rotation', 0))} {layer}")
    lines.append("end")

    def poses(team, stance, shots):
        for state in ("walk", "shot"):
            for i in range(1, 6 if state == "walk" else shots + 1):
                f = f"{team}_torso_{stance}_{state}_{i}"
                meta = json.loads((gfx / (f + ".meta.json")).read_text())["offsets"]["torso"]
                lines.append(
                    " ".join(
                        map(
                            str,
                            [
                                f + ".png",
                                team + "_head.png",
                                *meta["primary_hand"]["pos"],
                                *meta["head"]["pos"],
                            ],
                        )
                    )
                )

    for team in ("resistance", "metropolis"):
        poses(team, "pistol", 5)
    for gun, stance in (("baka47", "rifle"), ("deagle", "pistol")):
        item = json.loads((gfx / (gun + ".meta.json")).read_text())["offsets"]["item"]
        lines.append(" ".join(map(str, [gun + ".png", *item["hand_anchor"]["pos"]])))
        poses("resistance", stance, 3)
    (out / "map.txt").write_text("\n".join(lines) + "\n")
    return gfx
