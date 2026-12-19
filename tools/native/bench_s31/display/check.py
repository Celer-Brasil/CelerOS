"""Gera o app de bancada do display ou confere um PNG do celerctl screencap."""
import argparse
import json
from pathlib import Path
import shutil

from PIL import Image, ImageColor

COLORS = ("red", "green", "blue", "orange", "white", "black", "cyan", "magenta")


def build(folder):
    folder.mkdir(parents=True, exist_ok=False)
    shutil.copyfile(Path(__file__).with_name("main.js"), folder / "main.js")
    meta = dict(name="S31Bench", packageName="local.s31bench", version="1.0.0",
                api=62, permissions=[])
    (folder / "app.json").write_text(json.dumps(meta, indent=2) + "\n")
    photo = Image.new("RGB", (800, 384))
    for i, color in enumerate(COLORS):
        photo.paste(color, (100 * i, 0, 100 * (i + 1), 384))
    photo.save(folder / "test.jpg", quality=95)


def check(path):
    frame = Image.open(path).convert("RGB")
    if frame.size != (1024, 600):
        raise SystemExit("resolucao incorreta")

    def pixel(x, y, color, tolerance):
        got = frame.getpixel((x, y))
        if max(abs(a - b) for a, b in zip(got, ImageColor.getrgb(color))) > tolerance:
            raise SystemExit(f"pixel ({x},{y}) esperado {color}, obtido {got}")

    # Confere o centro de cada barra em todas as linhas, inclusive as bordas.
    for i, color in enumerate(COLORS):
        for y in range(100, 484):
            pixel(122 + 100 * i, y, color, 12)
    for y in range(500, 600):
        for x in range(1024):
            color = "blue"
            if 15 <= x < 316 and 515 <= y < 575:
                color = "red"
            elif 328 <= x < 456 and 518 <= y < 534:
                color = "lime"
            elif 511 <= x < 638 and 519 <= y < 534:
                color = "white"
            pixel(x, y, color, 7)
    print("OK: 8 cores JPEG e 102400 pixels RGB565")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--build", type=Path, metavar="PASTA")
    group.add_argument("--check", type=Path, metavar="PNG")
    args = parser.parse_args()
    if args.build:
        build(args.build)
    else:
        check(args.check)
