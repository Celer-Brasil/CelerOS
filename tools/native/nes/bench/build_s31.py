"""Monta uma copia de bancada do NES para a Guition, sem ROM ou saves."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

NES = Path(__file__).resolve().parents[1]
NATIVE = NES.parent
APP = NATIVE.parents[1] / "hub_apps" / "Anemoia"


def build(out, gamepad=False):
    meta = json.loads((APP / "app.json").read_text(encoding="utf-8"))
    meta.update(name="Anemoia S31", packageName="celeros.anemoias31", version="0.1.0", api=62,
                boards=["guition-s31"],
                description="Anemoia (GPLv3) para Guition S31 com CLRN. Abra arquivos .nes em /sd/roms ou /local/roms.",
                changelog="Vídeo em dois núcleos, painéis de toque e áudio sincronizado.")
    meta.pop("deps", None)
    if gamepad:
        meta["permissions"].append("input")
    script = (NATIVE / "common/s31_ui.js").read_text(encoding="utf-8")
    script += Path(__file__).with_name("main.js").read_text(encoding="utf-8")
    out.mkdir(parents=True, exist_ok=False)
    subprocess.run([sys.executable, NATIVE / "build_core.py", "--target", "esp32s31",
                    "--io", "--video", "--src", NES / "bench/AnemoiaS31.cpp", "--include", NATIVE / "common",
                    "--include", NES, "--include", NES / "core",
                    "--out", out / "nes_core_s31.bin"], check=True)
    shutil.copyfile(APP / "icon.png", out / "icon.png")
    (out / "main.js").write_text(script, encoding="utf-8")
    (out / "app.json").write_text(json.dumps(meta, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destino", type=Path, help="pasta nova, por exemplo build-anemoia-s31/AnemoiaS31")
    parser.add_argument("--gamepad", action="store_true", help="pede input para o controle BT")
    args = parser.parse_args()
    build(args.destino, args.gamepad)
