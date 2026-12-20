"""Empacota o painel do SD e a cena sem compilar a simulacao antiga."""

import sys
import levels
import shutil
import subprocess
import json
import zipfile
from build import HERE, base, out, src, write, run, generate as introspect
import particles
from content import ensure_assets

native = HERE.parents[1]
engine = HERE.parent / "engine"
app = out / "HyperCore"
app.mkdir(exist_ok=True, parents=True)
base.prepare()

ensure_assets(base.UP, run)
introspect()
particles.pack(src, base.UP / "hypersomnia/content", out, HERE, run, write)
lz = src / "3rdparty/lz4"
run("gcc", "-O2", "-c", lz / "lz4.c", "-o", out / "lz4.o")
for generate in (levels.build, levels.media):
    generate(base.UP / "hypersomnia/content", out, src, HERE, run, write)
run(
    sys.executable,
    native / "build_core.py",
    "--target",
    "esp32s31",
    "--io",
    "--compact",
    "core_hyper",
    "--src",
    HERE / "view.cpp",
    "--src",
    native / "runtime.c",
    "--src",
    engine / "lz4_rv.c",
    "--include",
    out,
    "--include",
    src / "3rdparty",
    "--keep-elf",
    out / "view.elf",
    "--out",
    app / "core.bin",
)
shutil.copyfile(HERE / "app/app.json", app / "app.json")
script = subprocess.check_output(
    ["node", native.parent / "sdk/lib/jsstrip.js", HERE / "app/main.js", "--min"],
    text=True,
)
write(app / "main.js", script)
for check in ("touch_test.js", "hid_test.js", "pacing_test.js"):
    run("node", HERE / check, app / "main.js")
credits = {
    "Hypersomnia": base.URL,
    "revision": base.REV,
    "AGPL-3.0": (base.UP / "LICENSE.md").read_text(),
    "content": (base.UP / "hypersomnia/content/README.md").read_text(),
    "LZ4": (lz / "LICENSE").read_text(),
    "Box2D": (src / "3rdparty/Box2D/Collision/b2Collision.cpp")
    .read_text()
    .split("*/")[0]
    + "*/",
}
write(app / "credits.json", json.dumps(credits, ensure_ascii=False))
# Mesma simulacao e mesmos dados. O pacote de toque dispensa acesso ao InputBus.
touch = out / "touch" / "HyperCore"
touch.mkdir(parents=True, exist_ok=True)
# O firmware so registra Input para quem recebeu a permissao.
# No pacote de toque, remova tambem o processamento dos dispositivos externos.
source = (HERE / "app/main.js").read_text()
begin, end = source.index("// BEGIN_HID"), source.index("// END_HID")
source = (
    source[:begin]
    + """function devices() { nav = tapped = 0; }
    function navigate() {}
    function desktop() {
        if (quiet) { flags |= WALK; key &= ~RUN; }
    }
    """
    + source[end:]
)
source = source.replace('typeof Input !== "undefined"', "false")
if "Input." in source:
    raise ValueError("A variante de toque nao deve usar Input")
write(out / "touch/source.js", source)
write(
    touch / "main.js",
    subprocess.check_output(
        [
            "node",
            native.parent / "sdk/lib/jsstrip.js",
            out / "touch/source.js",
            "--min",
        ],
        text=True,
    ),
)
run("node", HERE / "touch_test.js", touch / "main.js")
run("node", HERE / "pacing_test.js", touch / "main.js")
run("node", HERE / "hid_test.js", touch / "main.js", "--touch")
for name in ("core.bin", "credits.json"):
    shutil.copyfile(app / name, touch / name)
manifest = json.loads((app / "app.json").read_text())
manifest["permissions"] = []
write(touch / "app.json", json.dumps(manifest, indent=2, ensure_ascii=False) + "\n")
for folder, suffix in ((app, ""), (touch, "-Touch")):
    run("node", "tools/app_lint/lint.js", folder)
    with zipfile.ZipFile(
        out / f"HyperCore-S31{suffix}.zip", "w", zipfile.ZIP_DEFLATED, compresslevel=9
    ) as z:
        for name in ("app.json", "main.js", "core.bin", "credits.json"):
            z.write(folder / name, "apps/HyperCore/" + name)
        for name in [*("v12_" + m for m in levels.NAMES), "equipment"]:
            z.write(out / (name + ".hc"), "hypercore/" + name + ".hc")
