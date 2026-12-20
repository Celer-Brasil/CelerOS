"""Monta o app local do SMB-Vanilla para a Guition S31."""
import argparse
import hashlib
import json
from PIL import Image, ImageDraw
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
NATIVE = HERE.parent
REV = "ba053e1323e008c03c7bcf7be6411a2bfe98e8e0"
URL = "https://github.com/nukep/SMB-Vanilla.git"
PAL_A = "ab30029efec6ccfc5d65dfda7fbc6e6489a80805"
NTSC = "ea343f4e445a9050d4b4fbac2c77d0693b1d0922"


def assets(path):
    if zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as z:
            files = [f for f in z.infolist() if f.filename.lower().endswith(".nes")]
            if len(files) != 1 or files[0].file_size != 40976:
                raise SystemExit("Esperado um unico .nes de 40976 bytes no ZIP")
            data = z.read(files[0])
    else:
        data = path.read_bytes()
    digest = hashlib.sha1(data).hexdigest()
    if digest not in (PAL_A, NTSC):
        raise SystemExit("Edicao desconhecida. Use Europe Rev A ou NTSC do SMB-Vanilla.")
    # Preserva os enderecos dos dados referenciados pelas tabelas de ponteiros.
    # Apenas os dados e CHR entram no blob. Nenhuma CPU 6502 e executada.
    prg = data[16:]
    table = bytearray(0xa000)
    for start, end in [(0x805a, 0x8080), (0x8340, 0x836b), (0x87f2, 0x87fe),
                       (0x8ca4, 0x8e04), (0x91bd, 0x91cd), (0x9aa5, 0x9ab7),
                       (0x9bf8, 0x9c03), (0x9cb4, 0xaedc), (0xb2c2, 0xb2ca),
                       (0xd736, 0xd73e), (0xf90d, 0xfffa), (0x10000, 0x12000)]:
        table[start-0x8000:end-0x8000] = prg[start-0x8000:end-0x8000]
    # No PAL Rev A as 3 tabelas de loop, os tiles de inimigos e o cabecalho musical mudaram.
    for dest, size, shift in [(0xc06b, 33, 6), (0xe73e, 258, 7), (0xf90d, 171, 1)]:
        i = dest - 0x8000
        j = i + (shift if digest == PAL_A else 0)
        table[i:i+size] = prg[j:j+size]
    return table


def icon(data, path):
    # Quatro tiles da pose de salto no CHR do proprio cartucho.
    image = Image.new("RGBA", (64, 64))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((0, 0, 63, 63), radius=14, fill="#4686fa")
    for y in range(16):
        for x in range(16):
            row = 0x8000 + (0x36 + (x // 8) + 2 * (y // 8)) * 16 + y % 8
            bit = 7 - x % 8
            v = ((data[row] >> bit) & 1) | (((data[row + 8] >> bit) & 1) << 1)
            if v:
                draw.rectangle((8+x*3, 8+y*3, 10+x*3, 10+y*3),
                               fill=(None, "#ed3014", "#ffbd78", "#63390d")[v])
    image.save(path)


def prepare(upstream, tmp, data):
    if subprocess.run(["git", "-C", upstream, "cat-file", "-e", REV + "^{commit}"]).returncode:
        raise SystemExit("Falta o commit SMB-Vanilla " + REV)
    # Trabalha sobre os arquivos do commit, sem alterar a arvore do autor.
    for folder in ("src/smbcore", "include/smbcore"):
        prefix = folder + "/"
        names = subprocess.check_output(["git", "-C", upstream, "ls-tree", "-r", "--name-only",
                                         REV, prefix], text=True).splitlines()
        for name in names:
            (tmp / Path(name).name).write_bytes(subprocess.check_output(
                ["git", "-C", upstream, "show", REV + ":" + name]))
    # Sem SDL, libc de arquivos ou alocacao no jogo. Mantem o carregador
    # das tabelas, o decodificador CHR e o tick do upstream.
    path = tmp / "smbcore.c"
    code = path.read_text()
    code = (code[:code.index("usize SMB_romdata_sizeof")] +
            code[code.index("static void decode_chrrom_patterns"):code.index("const struct SMB_patternlist * SMB_romdata_get_patternlist")] +
            code[code.index("usize SMB_state_sizeof"):])
    path.write_text(code + '\n#include "game.inc"\n')
    header = tmp / "base.h"
    code = header.read_text()
    code = code.replace('#include <assert.h>', '#include <assert.h>\n#include <stdint.h>\nextern void game_fail(void) __attribute__((noreturn));')
    code = code.replace("abort();", "game_fail();")
    code = code.replace("#  define expect(truthy) assert(truthy)", "#  define expect(truthy) do { if (!(truthy)) game_fail(); } while (0)")
    code = "\n".join("#define trace_tmp(...)" if line.startswith("#define trace_tmp(") else line
                     for line in code.splitlines()) + "\n"
    header.write_text(code)
    # O upstream aloca vetores a cada troca sem libera-los. A proxima
    # area pode ser carregada enquanto a anterior ainda esta ativa.
    area = tmp / "areadata.c"
    code = area.read_text()
    for kind, name in (("SMB_areaobject", "objects"), ("SMB_area_actorobject", "actorobjects")):
        old = f"struct {kind} *{name} = malloc(num_{name} * sizeof(struct {kind}));"
        if old not in code:
            raise SystemExit("Leiaute de area inesperado")
        code = code.replace(old, f"""static struct {kind} pool_{name}[2][128];
  expect(num_{name} <= 128);
  struct {kind} *{name} = pool_{name}[ActiveArea.{name} == pool_{name}[0]];""")
    area.write_text(code)
    (tmp / "assets.inc").write_text("\n".join(",".join(map(str, data[i:i+32])) + ","
                                              for i in range(0, len(data), 32)))
    sources = [tmp / f for f in ("smbcore.c", "common.c", "common_sound.c", "area.c", "areadata.c",
                                 "deserialize.c", "smb2j_altsound.c", "smb2jonly.c")]
    for src in sources:
        src.write_text('#pragma GCC optimize ("wrapv")\n' + src.read_text())
    return sources + [HERE / "output.cpp"]


def build(args):
    data = assets(args.rom)
    with tempfile.TemporaryDirectory() as temp:
        tmp = Path(temp)
        upstream = args.source
        if not upstream:
            upstream = tmp / "upstream"
            subprocess.run(["git", "clone", "--no-checkout", URL, upstream], check=True)
        sources = prepare(upstream, tmp, data)
        includes = [HERE, tmp, NATIVE, NATIVE / "nes", NATIVE / "nes/core"]
        if args.test:
            subprocess.run(["node", HERE / "test.js"], check=True)
            objects = []
            for src in sources + [HERE / "test.c"]:
                cxx = src.suffix == ".cpp"
                obj = tmp / (src.stem + ".o")
                subprocess.run(["g++" if cxx else "gcc", "-std=c++17" if cxx else "-std=c11",
                                "-DCELER_HOST_TEST", "-g", "-O1", "-fwrapv", "-fsanitize=address",
                                *["-I" + str(p) for p in includes], "-c", src, "-o", obj], check=True)
                objects.append(obj)
            subprocess.run(["g++", "-fsanitize=address", *objects, "-o", tmp / "check"], check=True)
            subprocess.run([tmp / "check"], cwd=tmp, check=True)
        app = tmp / "app"
        app.mkdir()
        cmd = [sys.executable, NATIVE / "build_core.py", "--target", "esp32s31"]
        for inc in includes:
            cmd.extend(["--include", inc])
        for src in sources + [NATIVE / "runtime.c"]:
            cmd.extend(["--src", src])
        subprocess.run(cmd + ["--out", app / "smb.bin"], check=True)
        icon(data, app / "icon.png")
        shutil.copyfile(HERE / "main.js", app / "main.js")
        meta = json.loads((HERE / "app.json").read_text())
        if not args.gamepad:
            meta["permissions"] = []
        (app / "app.json").write_text(json.dumps(meta, ensure_ascii=False, indent=2) + "\n")
        subprocess.run(["node", NATIVE.parent / "app_lint/lint.js", app], check=True)
        args.out.mkdir(parents=True, exist_ok=True)
        for file in app.iterdir():
            shutil.copyfile(file, args.out / file.name)
        with zipfile.ZipFile(args.out.with_suffix(".zip"), "w", zipfile.ZIP_DEFLATED) as z:
            for file in sorted(app.iterdir()):
                z.write(file, file.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path, help="arquivo .nes ou .zip pessoal")
    parser.add_argument("out", type=Path, help="pasta do app local")
    parser.add_argument("--source", type=Path, help="clone do SMB-Vanilla")
    parser.add_argument("--test", action="store_true", help="roda teste de jogo no host com ASan")
    parser.add_argument("--gamepad", action="store_true", help="pede a permissao input para o controle BT")
    build(parser.parse_args())
