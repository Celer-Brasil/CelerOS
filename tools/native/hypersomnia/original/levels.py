"""Le os nos do editor de Hypersomnia para o carregador C++ de arenas."""

import json
import modes
import physics

NAMES = ("fy_minilab", "de_silo", "de_cyberaqua")
FISH = ("yellow_fish", "darkblue_fish", "cyanviolet_fish", "jellyfish", "dragon_fish")


def fish_frames(gfx, key):
    count = len(list(gfx.glob(key + "_[0-9]*.png")))
    return [gfx / f"{key}_{i + 1}.png" for i in range(count)]


def manifest(content, name, out):
    folder = content / "arenas" / name
    m = json.loads((folder / (name + ".json")).read_text())
    by_id = {n["id"]: n for n in m["nodes"]}
    nodes = [
        dict(by_id[k], layer_alpha=layer.get("opacity", 1.0))
        for layer in reversed(m["layers"])
        if layer.get("active", True)
        for k in layer.get("nodes", [])
    ]
    island = next(n for n in nodes if n["type"] == "nav_island")
    width, height = map(int, island["size"])
    ox, oy = [size // 2 - round(x) for size, x in zip(island["size"], island["pos"])]
    rules = m["game_modes"]["bomb_defusal"]
    if rules.keys() - {"default_bot_quota", "round_time"}:
        raise ValueError(f"{name}: verificar regras adicionais de desarme")
    lines = [
        " ".join(
            map(
                str,
                [
                    width,
                    height,
                    rules["default_bot_quota"],
                    rules.get("round_time", 120),
                    *m["settings"]["ambient_light_color"][:3],
                ],
            )
        )
    ]
    external = {r["id"]: r for r in m.get("external_resources", [])}
    aliases = dict(
        box_collider_metal="blank",
        water_color_overlay="blank",
        lab_wall_a2_foreground="lab_wall_a2",
        hard_wooden_wall="brick_wall",
        cyber_panel="console_light_1",
        road_dirt="road_front_dirt",
        rotating_fan="rotating_fan_1",
    )
    solids = physics.STOCK
    profiles = {}
    white = [255] * 4
    for n in physics.expand(nodes):
        t = n["type"]
        x, y = round(n["pos"][0]) + ox, round(n["pos"][1]) + oy
        r = round(n.get("rotation", 0))
        team = int(n.get("faction") == "METROPOLIS")
        if t == "team_spawn":
            lines.append(f"spawn {x} {y} {r} {team}")
            continue
        if t in ("buy_zone", "bombsite"):
            w, h = map(round, n["size"])
            letter = -1 if t == "buy_zone" else ord(n.get("letter", "A")) - 65
            lines.append(f"area {x} {y} {w} {h} {letter} {team}")
            continue
        if t == "point_light":
            fall = n.get("falloff", {})
            lines.append(
                "light "
                + " ".join(
                    map(
                        str,
                        [
                            x,
                            y,
                            fall.get("radius", 700),
                            *n.get("color", white)[:3],
                            fall.get("intensity", 1),
                        ],
                    )
                )
            )
            continue
        e = external.get(t, {})
        if e:
            f = folder / e["path"]
            if f.suffix not in (".png", ".jpg"):
                continue
            if not f.is_file() or not f.resolve().is_relative_to(folder.resolve()):
                raise ValueError(f)
        else:
            f = (
                content
                / "gfx"
                / (
                    aliases.get(t, t)
                    + (
                        ".jpg"
                        if t in ("soil", "aquarium_sand_1", "aquarium_sand_2")
                        else ".png"
                    )
                )
            )
            if not f.exists():
                if t in solids:
                    raise ValueError(f)
                continue
        w, h = map(round, n.get("size", e.get("size", [0, 0])))
        physical = t in solids or e.get("domain") == "PHYSICAL"
        index = -1
        if physical:
            if t not in profiles:
                profiles[t] = len(profiles)
                lines.append(physics.profile(t, f, e))
            index = profiles[t]
        front = (
            e.get("domain") == "FOREGROUND"
            or t in solids
            or t in ("water_color_overlay", "lab_wall_a2_foreground")
        )
        color = [
            round(a * b / 255)
            for a, b in zip(e.get("color", white), n.get("color", white))
        ]
        if t == "water_color_overlay":
            color = [0, 75, 255, 46]
        if t.startswith("aquarium_glass"):
            color[3] = round(color[3] * 60 / 255)
        if t == "box_collider_metal":
            color[3] = 0
        # Colisores invisiveis continuam no Cosmos e na mascara do radar.
        color[3] = round(color[3] * n["layer_alpha"])
        flags = (
            int(physical)
            + 2 * int(front)
            + 4 * int(n.get("flip_horizontally", False))
            + 8 * int(n.get("flip_vertically", False))
            + 16
            * int(
                e.get("stretch_when_resized", t in solids and t != "hard_wooden_wall")
            )
        )
        x, y = n["pos"][0] + ox, n["pos"][1] + oy
        r = n.get("rotation", 0)
        lines.append(
            "sprite "
            + json.dumps(str(f))
            + " "
            + " ".join(map(str, [x, y, r, w, h, flags, *color, index]))
        )
    lines.append("end")
    out.write_text("\n".join(lines) + "\n")
    return rules


def build(content, out, src, here, run, write):
    run(
        "g++",
        "-std=c++17",
        "-O2",
        "-I" + str(src / "3rdparty"),
        here / "arena_pack.cpp",
        out / "lz4.o",
        "-o",
        out / "arena_pack",
    )
    run(
        "g++",
        "-std=c++17",
        "-O2",
        "-I" + str(src / "3rdparty"),
        here / "terrain_pack.cpp",
        out / "lz4.o",
        "-o",
        out / "terrain_pack",
    )
    specs = []
    default_seconds = modes.defusal_seconds(src)
    for i, name in enumerate(NAMES):
        rules = manifest(content, name, out / (name + ".txt"))
        seconds = rules.get("round_time", default_seconds)
        packed = out / ("v08_" + name + ".hc")
        run(out / "arena_pack", out / (name + ".txt"), packed, str((4, 6, 8)[i]))
        tiled = out / ("v12_" + name + ".hc")
        run(out / "terrain_pack", packed, tiled)
        data = tiled.read_bytes()
        checksum = 2166136261
        for b in data:
            checksum = ((checksum ^ b) * 16777619) & 0xFFFFFFFF
        specs.append(f'{{"/sd/hypercore/v12_{name}.hc",{len(data)},{checksum}u,{seconds}}},')
    write(out / "levels.inc", "\n".join(specs) + "\n")


def media(content, out, src, here, run, write):
    import re
    import subprocess

    def enums(path, key):
        flat = subprocess.check_output(
            [
                "g++",
                "-E",
                "-P",
                "-x",
                "c++",
                "-std=gnu++20",
                "-I" + str(src),
                "-I" + str(src / "3rdparty"),
                "-",
            ],
            input='#include "test_scenes/' + path + '"\n',
            text=True,
        )
        group = flat.split("enum class " + key + " {")[-1].split("COUNT")[0]
        return re.findall(r"\b([A-Z_0-9]+)\s*,", group)

    guns = enums("test_scene_flavour_ids.h", "test_shootable_weapons")
    sounds = enums("test_scene_sounds.h", "test_scene_sound_id")
    assert len(guns) == 28 and 170 < len(sounds) < 255
    lines = [str(content / "arenas" / n / "miniature.png") for n in NAMES]
    gfx = content / "gfx"
    aliases = dict(
        LEWS="lewsii",
        WARX="warx_fq12",
        DATUM="datum_gun",
        ELON="elon_hrl",
        AWKA="hpsr",
        VINDICATOR="vindicator_shot_1",
    )
    melee = enums("test_scene_flavour_ids.h", "test_melee_weapons")
    explosives = enums("test_scene_flavour_ids.h", "test_hand_explosives")
    gear = enums("test_scene_flavour_ids.h", "test_tool_items")
    aliases.update(
        ASSAULT_RATTLE="assault_rattle_1", BOMB="bomb_1", AMMO="kek9_magazine"
    )
    catalog = guns + melee + explosives[:-1] + gear + ["AMMO", "BOMB"]
    assert len(catalog) == 46
    for key in catalog:
        lines.append(str(gfx / (aliases.get(key, key.lower()) + ".png")))
    for key in (
        "fury_of_the_aeons",
        "ultimate_wrath_of_the_aeons",
        "electric_triad",
        "haste",
        "exaltation",
        "echoes_of_the_higher_realms",
    ):
        lines.append(str(gfx / ("spell_" + key + "_icon.png")))
    for team in ("resistance", "metropolis"):
        for i in range(1, 6):
            key = f"{team}_torso_akimbo_walk_shot_{i}"
            meta = json.loads((gfx / (key + ".meta.json")).read_text())["offsets"][
                "torso"
            ]
            lines.append(
                " ".join(
                    map(
                        str,
                        [
                            gfx / (key + ".png"),
                            gfx / (team + "_head.png"),
                            *meta["head"]["pos"],
                            *meta["primary_hand"]["pos"],
                            *meta["secondary_hand"]["pos"],
                        ],
                    )
                )
            )
    for key in catalog[:40]:
        name = aliases.get(key, key.lower())
        meta = gfx / (name + ".meta.json")
        item = (
            json.loads(meta.read_text()).get("offsets", {}).get("item", {})
            if meta.exists()
            else {}
        )
        anchor = item.get("hand_anchor", {}).get("pos", [0, 0])
        delta = item.get("akimbo_offset", {}).get("pos", [0, 0])
        lines.append(
            " ".join(
                map(
                    str,
                    [gfx / (name + ".png"), anchor[0] - delta[0], anchor[1] - delta[1]],
                )
            )
        )
    from melee import frames

    for key in frames():
        if "_walk_" in key:
            continue
        torso = json.loads((gfx / (key + ".meta.json")).read_text())["offsets"]["torso"]
        hand = torso["primary_hand"]
        head = gfx / (key.split("_")[0] + "_head.png")
        lines.append(
            " ".join(
                map(
                    str,
                    [
                        gfx / (key + ".png"),
                        head,
                        *torso["head"]["pos"],
                        *hand["pos"],
                        hand["rotation"],
                    ],
                )
            )
        )
    for gun in guns + melee + explosives + ["BLANK"]:
        image = aliases.get(gun, gun.lower())
        path = gfx / (image + ".meta.json")
        item = (
            json.loads(path.read_text()).get("offsets", {}).get("item", {})
            if path.exists()
            else {}
        )
        anchor = item.get("hand_anchor", {}).get("pos", [0, 0])
        stance = (
            "pistol"
            if gun
            in (
                "KEK9",
                "SN69",
                "CYBERSPRAY",
                "DEAGLE",
                "AO44",
                "AMPLIFIER_ARM",
                "BILMIK",
            )
            else "rifle"
        )
        if gun not in guns:
            stance = "knife"
        for team in ("resistance", "metropolis"):
            lines.append(
                " ".join(
                    map(
                        str,
                        [gfx / (image + ".png"), gfx / (team + "_head.png"), *anchor],
                    )
                )
            )
            for action in ("walk", "shot"):
                for i in range(1, 6 if action == "walk" else 4):
                    move = "prim" if stance == "knife" and action == "shot" else action
                    key = f"{team}_torso_{stance}_{move}_{i}"
                    meta = json.loads((gfx / (key + ".meta.json")).read_text())[
                        "offsets"
                    ]["torso"]
                    lines.append(
                        " ".join(
                            map(
                                str,
                                [
                                    gfx / (key + ".png"),
                                    *meta["primary_hand"]["pos"],
                                    *meta["head"]["pos"],
                                ],
                            )
                        )
                    )
    lines.append(str(len(sounds)))
    for key in sounds:
        paths = [
            content / "sfx" / (key.lower() + s + ".ogg") for s in ("", "_1", "_01")
        ]
        lines.append(str(next((p for p in paths if p.exists()), "-")))
    print("Sons com amostra", len(sounds) - lines.count("-"))
    for suffix in ("", "_strafe"):
        for phase in range(2, 6):
            lines.append(str(gfx / f"silver_trousers{suffix}_{phase}.png"))
    for key in FISH:
        files = fish_frames(gfx, key)
        lines.append(str(len(files)))
        lines.extend(map(str, files))
    import particles

    particles.media(lines, gfx, src)
    write(out / "media.txt", "\n".join(lines) + "\n")
    write(
        out / "guns.inc",
        ",".join(json.dumps(gun.replace("_", " ")) for gun in catalog) + "\n",
    )
    run(
        "g++",
        "-O2",
        "-std=c++17",
        "-I" + str(src / "3rdparty"),
        here / "media_pack.cpp",
        out / "lz4.o",
        "-o",
        out / "media_pack",
    )
    run(out / "media_pack", out / "media.txt", out / "equipment.hc", out / "media.inc")
