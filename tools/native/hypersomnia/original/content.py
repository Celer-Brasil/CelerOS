import re
import struct


def ensure_assets(up, run):
    if not (up / "hypersomnia/content/gfx/cyberspray.png").exists():
        from importlib.util import spec_from_file_location, module_from_spec
        from pathlib import Path

        spec = spec_from_file_location(
            "map_data", Path(__file__).resolve().parents[1] / "engine/content.py"
        )
        module = module_from_spec(spec)
        spec.loader.exec_module(module)
        run(
            "git",
            "-C",
            up,
            "sparse-checkout",
            "set",
            "--no-cone",
            *module.PATTERNS,
            "/.gitmodules",
            "/cmake/Introspector-generator",
        )
    if not (up / "hypersomnia/content/arenas/de_silo/miniature.png").exists():
        run(
            "git",
            "-C",
            up,
            "sparse-checkout",
            "add",
            "/hypersomnia/content/arenas/*/gfx/",
            "/hypersomnia/content/sfx/*",
            "/hypersomnia/content/arenas/*/miniature.png",
        )
    if not (up / "hypersomnia/content/gfx/aquarium_sand_1.jpg").exists():
        run(
            "git",
            "-C",
            up,
            "sparse-checkout",
            "add",
            "/hypersomnia/content/gfx/aquarium_sand_*.jpg",
        )
    run("git", "-C", up, "diff", "--exit-code", "HEAD", "--", "hypersomnia/content")


def sizes(src):
    gfx = src.parent / "hypersomnia/content/gfx"
    ids = (src / "test_scenes/test_scene_images.h").read_text()
    data = []
    for name in re.findall(r"^\s*([A-Z_0-9]+),", ids, re.M):
        p = gfx / (name.lower() + ".png")
        if p.exists():
            with p.open("rb") as f:
                w, h = struct.unpack(">II", f.read(24)[16:])
        else:
            w = h = 2
        data.append(f"{{{w},{h}}}, // {name}")
    return "\n".join(data) + "\n"
