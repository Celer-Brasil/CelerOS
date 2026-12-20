"""Prepara os emissores pelo carregador do PC, sem a biblioteca grafica na placa."""

import json
import math
import re
import struct
import subprocess
from content import sizes
from levels import NAMES, fish_frames

CLIPS = (
    "small_bubble_lb",
    "small_bubble_lt",
    "small_bubble_rb",
    "small_bubble_rt",
    "medium_bubble",
    "big_bubble",
    "cast_blink",
)


def size(path):
    return struct.unpack(">II", path.read_bytes()[16:24])


def pack(src, content, out, here, run, write):
    gfx = content / "gfx"
    write(out / "generated/dimensions.inc", sizes(src))
    frames = fish_frames(gfx, "cast_blink")
    write(out / "blink.inc", "".join("{%d,%d},\n" % size(f) for f in frames))
    script = (src / "test_scenes/test_scene_particle_effects.cpp").read_text()
    write(
        out / "particle_descriptions.inc",
        script.replace("object.name = format_enum(id)", 'object.name = ""'),
    )
    tool = out / "particle_pack"
    run(
        "g++",
        "-std=gnu++20",
        "-O1",
        "-DHEADLESS=1",
        "-DFORCE_DISABLE_STREFLOP=1",
        "-DFORCE_DISABLE_ENSURE=1",
        "-DNDEBUG",
        "-I" + str(out),
        "-I" + str(src),
        "-I" + str(src / "3rdparty"),
        "-ffunction-sections",
        "-fdata-sections",
        "-Wl,--gc-sections",
        "-Wno-changes-meaning",
        here / "particle_pack.cpp",
        src / "augs/graphics/rgba.cpp",
        src / "augs/misc/randomization.cpp",
        "-o",
        tool,
    )
    defs = subprocess.check_output([tool], text=True)
    sine = [str(round(127 * math.sin(math.tau * i / 256))) for i in range(256)]
    defs += "constexpr int8_t sine[]={" + ",".join(sine) + "};\n"
    rows = defs.split("constexpr Pattern patterns[]={\n")[1].split("};")[0].splitlines()
    unique = {key: i for i, key in enumerate(dict.fromkeys(rows))}
    defs = defs.replace("\n".join(rows), "\n".join(unique))
    defs += (
        "constexpr uint16_t picks[]={" + ",".join(str(unique[x]) for x in rows) + "};\n"
    )
    defs += (
        "constexpr Source vents[]={\n"
        + "".join("{%d,%d,%d,%d,%s},\n" % s for s in sources(content))
        + "};\n"
    )
    write(out / "emissions.inc", defs)


def sources(content):
    for map_id, arena in enumerate(NAMES):
        m = json.loads((content / "arenas" / arena / (arena + ".json")).read_text())
        nodes = {n["id"]: n for n in m["nodes"]}
        grid = next(n for n in nodes.values() if n["type"] == "nav_island")
        ox, oy = [s // 2 - round(p) for s, p in zip(grid["size"], grid["pos"])]
        for layer in m["layers"]:
            if not layer.get("active", True):
                continue
            for key in layer.get("nodes", []):
                n = nodes[key]
                if not n.get("active", True):
                    continue
                name = n["type"]
                x, y = round(n["pos"][0]) + ox, round(n["pos"][1]) + oy
                r = round(n.get("rotation", 0))
                if name in ("aquarium_bubbles", "flower_bubbles"):
                    yield (
                        map_id,
                        x,
                        y,
                        r,
                        "Pump" if name == "aquarium_bubbles" else "Flower",
                    )
                elif name == "aquarium":
                    # Mesma composicao de editor_rebuild_prefab_nodes.hpp.
                    assert r in (0, 180, -180)
                    u, v = [s // 2 - 32 for s in n["size"]]
                    side = -1 if r else 1
                    yield map_id, x, y + side * (15 - v), r + 90, "Pump"
                    for variant in (1, 2):
                        flower = n.get(
                            f"flower_{variant}",
                            "flower_pink" if variant == 1 else "flower_cyan",
                        )
                        if not flower:
                            continue
                        w, h = size(content / "gfx" / (flower + "_1.png"))
                        placements = (
                            [
                                (-0.5, -0.3, 0, 0, 90),
                                (-0.5, -0.3, 0, w, 90),
                                (-0.7, -0.5, 0, 0, 0),
                                (-0.7, -0.5, w, -h, 0),
                                (-0.3, -0.7, 0, 0, 0),
                            ]
                            if variant == 1
                            else [
                                (0.5, -0.5, 0, 0, 0),
                                (0.5, -0.5, w, -h, 0),
                                (0.5, -0.5, 0, h, 0),
                            ]
                        )
                        for a, b, dx, dy, rot in placements:
                            yield (
                                map_id,
                                round(x + side * (u * a + dx)),
                                round(y + side * (v * b + dy)),
                                r + rot,
                                "Flower",
                            )


def media(lines, gfx, src):
    text = (src / "test_scenes/test_scene_animations.cpp").read_text()
    for name in CLIPS:
        paths = fish_frames(gfx, name)
        block = text.split(f"test_scene_image_id::{name.upper()}_1,", 1)[1]
        ms = int(re.match(r"\s*(\d+)\.0f", block)[1])
        durations = [ms] * len(paths)
        stop = len(paths)
        if name in ("medium_bubble", "big_bubble"):
            section = block.split("make_plain(", 1)[0]
            stop = int(
                re.search(r"stop_movement_at_frame.emplace\((\d+)\)", section)[1]
            )
            for frame, duration in re.findall(
                r"f\[(\d+)\].duration_milliseconds = (\d+)", section
            ):
                durations[int(frame)] = int(duration)
        lines.append(f"{len(paths)} {stop}")
        lines.extend(f"{path} {ms}" for path, ms in zip(paths, durations))
