"""Prepara um app de bancada com ROMs sinteticas e blobs RV32."""
from pathlib import Path
import argparse
import json
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
NATIVE = HERE.parent


def fixtures(out):
    shutil.copyfile(ROOT / "test/fixtures/a2600/joystick.a26", out / "joystick.bin")
    # NROM: a cada vblank muda a cor do fundo.
    nes = bytearray(16 + 16384 + 8192)
    nes[:6] = b"NES\x1a\x01\x01"
    code = bytes.fromhex("78 d8 a9 0a 8d 01 20 a2 00 2c 02 20 10 fb a9 3f 8d 06 20 "
                         "a9 00 8d 06 20 8e 07 20 8d 05 20 8d 05 20 e8 4c 0a c0")
    nes[16:16 + len(code)] = code
    nes[16 + 16384 - 6:16 + 16384] = b"\x00\xc0" * 3
    (out / "nrom.bin").write_bytes(nes)
    # Reaproveita a montagem da ROM 65816 do teste host.
    with tempfile.TemporaryDirectory() as tmp:
        gen = Path(tmp) / "rom"
        subprocess.run(["g++", "-std=c++17", "-DCELER_HOST_TEST", "-Itools/native/common",
                        "-Itools/native/snes", "-Itools/native/snes/core", "-x", "c++",
                        "-", "-o", gen], cwd=ROOT, input="""
#define main runSNESTest
#include "test/cpp/snes_test.cpp"
#undef main
int main() {
    auto rom = buildTestRom();
    return fwrite(rom.data(), 1, rom.size(), stdout) != rom.size();
}
""", text=True, check=True)
        (out / "lorom.bin").write_bytes(subprocess.check_output([gen]))


def build(out, compare):
    out.mkdir(parents=True, exist_ok=False)
    fixtures(out)
    cmd = [sys.executable, NATIVE / "build_core.py", "--target", "esp32s31"]
    for core, src in [("nes", "NESBlob.cpp"), ("a2600", "A2600Blob.cpp"), ("snes", "SnesBlob.cpp")]:
        if compare and core != compare:
            continue
        folder = NATIVE / core
        args = cmd + ["--src", folder / src, "--include", NATIVE / "common",
                      "--include", folder, "--include", folder / "core"]
        if core == "snes":
            args.append("--io")  # forkFrame/joinFrame quando o firmware oferecer
        for label, flags in [("ref", ["--baseline"]), ("new", ["--video"])]:
            # Os seis blobs juntos ultrapassam os 512 KiB por app no IDF 6.2.
            if label == "ref" and not compare:
                continue
            subprocess.run(args + flags + ["--out", out / (core + label + ".bin")], check=True)
    subprocess.run(cmd + ["--video", "--src", HERE / "video.c", "--out", out / "video.bin"], check=True)
    script = (HERE / "main.js").read_text()
    (out / "main.js").write_text("var compareCore = " + json.dumps(compare) + ";\n" + script)
    meta = dict(name="RV31Test", packageName="celeros.rv31test", main="main.js",
                author="CelerOS", description="Teste A/B dos emuladores no ESP32-S31.",
                version="0.0.1", api=62, topbar=False, permissions=["fs"],
                requires=["native", "psram"])
    (out / "app.json").write_text(json.dumps(meta, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destino", type=Path, help="pasta nova do app de bancada")
    parser.add_argument("--compare", choices=("a2600", "nes", "snes"),
                        help="compara referencia e otimizado de um core (padrao: os tres otimizados)")
    args = parser.parse_args()
    build(args.destino, args.compare)
