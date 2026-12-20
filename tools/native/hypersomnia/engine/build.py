#!/usr/bin/env python3
"""Perfil local RV32 do Hypersomnia, separado da bancada 0.1."""

from pathlib import Path
import importlib.util
import sys
import content
import shutil
import json
import zipfile

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("base", HERE.parent / "build.py")
base = importlib.util.module_from_spec(spec)
spec.loader.exec_module(base)
SRC, INC, OUT = base.SRC, base.INC, base.BUILD / "rv"
APP = OUT / "HyperRV"
NATIVE = HERE.parents[1]
run = base.run


def emit(name, text):
    p = OUT / name
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text("// Perfil CelerOS RV32 de Hypersomnia " + base.REV + "\n" + text + "\n")


def physics():
    emit(
        "game/cosmos/entity_id.h",
        "#pragma once\n#include <cstdint>\nusing unversioned_entity_id = uint32_t;\nusing entity_id = uint32_t;",
    )
    emit(
        "augs/build_settings/setting_debug_physics_world_cache_copy.h",
        "#define DEBUG_PHYSICS_WORLD_CACHE_COPY 0",
    )
    emit(
        "augs/ensure.h",
        "#pragma once\n#include <cassert>\n#define ensure_geq(a,b) assert((a)>=(b))\n#define ensure_leq(a,b) assert((a)<=(b))",
    )
    emit("augs/ensure_rel.h", '#include "augs/ensure.h"')
    box = SRC / "3rdparty/Box2D"
    toi = "Box2D/Collision/b2TimeOfImpact.cpp"
    emit(toi, (SRC / "3rdparty" / toi).read_text().replace("thread_local ", "static "))
    files = [
        p.relative_to(box).as_posix()
        for p in sorted(box.rglob("*.cpp"))
        if p.name not in ("b2Rope.cpp", "b2Settings.cpp")
    ]
    emit("world.inc", "\n".join(f'#include "Box2D/{f}"' for f in files))


def build():
    base.prepare()
    base.adapt()
    OUT.mkdir(exist_ok=True)
    APP.mkdir(exist_ok=True)
    gfx = content.manifest(base.UP, OUT, run)
    run("gcc", "-O2", "-c", SRC / "3rdparty/lz4/lz4.c", "-o", OUT / "lz4.o")
    run(
        "g++",
        "-O2",
        "-std=c++17",
        "-I" + str(SRC / "3rdparty"),
        HERE / "pack.cpp",
        OUT / "lz4.o",
        "-o",
        OUT / "pack",
    )
    run(OUT / "pack", gfx, OUT / "map.txt", OUT / "mini.bin", OUT / "gear.lz4")
    gear = (OUT / "gear.lz4").read_bytes()
    emit("gear_data.hpp", "static constexpr unsigned char packedGear[]={" + ",".join(map(str, gear)) + "};")
    data = (OUT / "mini.bin").read_bytes()
    if len(data) > 1264 * 1024:
        raise ValueError("Arena maior que a memoria de carga")
    checksum = 2166136261
    for byte in data:
        checksum = ((checksum ^ byte) * 16777619) & 0xFFFFFFFF
    emit("scene_id.hpp", f"constexpr unsigned SceneBytes={len(data)}, SceneId={checksum}u;")
    physics()
    import profile_s31

    profile_s31.generate(SRC, emit)
    includes = [OUT, INC, SRC, SRC / "3rdparty"]
    run(
        "g++",
        "-std=c++17",
        "-O2",
        "-ffunction-sections",
        "-fdata-sections",
        "-Wl,--gc-sections",
        "-DHOST",
        *["-I" + str(p) for p in includes],
        HERE / "test.cpp",
        OUT / "lz4.o",
        "-o",
        OUT / "test",
    )
    run(OUT / "test", OUT / "mini.bin")
    run(
        sys.executable,
        NATIVE / "build_core.py",
        "--target",
        "esp32s31",
        "--baseline",
        "--io",
        "--compact",
        "core_rv",
        "--src",
        HERE / "game.cpp",
        "--src",
        NATIVE / "runtime.c",
        "--src",
        HERE / "lz4_rv.c",
        *[s for p in includes for s in ("--include", p)],
        "--keep-elf",
        OUT / "game.elf",
        "--out",
        APP / "core.bin",
    )

    for name in ("app.json", "main.js"):
        shutil.copyfile(HERE / "app" / name, APP / name)
    credits = {
        "Hypersomnia": base.URL,
        "revision": base.REV,
        "AGPL-3.0": (base.UP / "LICENSE.md").read_text(),
        "content": (base.UP / "hypersomnia/content/README.md").read_text(),
        "LZ4": (SRC / "3rdparty/lz4/LICENSE").read_text(),
        "Box2D": (SRC / "3rdparty/Box2D/Collision/b2Collision.cpp").read_text().split("*/")[0] + "*/",
    }
    (APP / "credits.json").write_text(json.dumps(credits, ensure_ascii=False))
    run("node", "tools/app_lint/lint.js", APP)
    package = OUT / "Hypersomnia-RV-S31.zip"
    with zipfile.ZipFile(package, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name in ("app.json", "main.js", "core.bin", "credits.json"):
            z.write(APP / name, "apps/HyperRV/" + name)
        z.write(OUT / "mini.bin", "hyperrv/mini.bin")
    print(f"App {sum(f.stat().st_size for f in APP.iterdir())} B, zip {package.stat().st_size} B")


if __name__ == "__main__":
    build()
