"""Freedoom para CelerOS. Gera a arvore adaptada em build-doom, fora do Git."""

from pathlib import Path
from assets import prepare_assets
import argparse
import concurrent.futures
import shutil
import subprocess as sp
import sys
import tarfile
from zipfile import ZipFile, ZIP_DEFLATED

here = Path(__file__).resolve().parent
root = here.parents[2]
out = root / "build-doom"
up = out / "cpp-doom"
rev = "89196b5a76c3351eb45bf28f6797c437d3838ee2"
src = out / "src"
app = out / "Freedoom"


def run(*args, **kwargs):
    sp.run(args, check=True, **kwargs)


def change(p, s):
    if not p.exists() or p.read_text() != s:
        p.write_text(s)


def prepare(archive):
    out.mkdir(exist_ok=True)
    if not (out / "src.tar").exists():
        if not up.exists():
            run("git", "clone", "https://github.com/lefticus/cpp-doom.git", up)
        with (out / "src.tar").open("wb") as f:
            run("git", "-C", up, "archive", rev, "src", "COPYING.md", stdout=f)
    with tarfile.open(out / "src.tar") as tree:
        if tree.pax_headers.get("comment") != rev:
            raise SystemExit("Revisao inesperada do cpp-doom em src.tar")
        originals = {}
        for member in tree:
            path = Path(member.name)
            if path.is_absolute() or ".." in path.parts:
                raise SystemExit("Caminho invalido no tar")
            if member.isfile():
                originals[member.name] = tree.extractfile(member).read()
    for name, data in originals.items():
        if not (out / name).exists():
            (out / name).parent.mkdir(parents=True, exist_ok=True)
            (out / name).write_bytes(data)
    change(src / "wadindex.h", prepare_assets(out, archive))
    change(
        src / "config.h",
        """#pragma once
#define HAVE_DECL_STRCASECMP 1
#define HAVE_DECL_STRNCASECMP 1
#define _DEFAULT_SOURCE 1
#define PACKAGE_STRING "Freedoom S31"
#define PACKAGE_NAME "Freedoom"
#define PACKAGE_VERSION "0.13.0"
""",
    )
    change(
        src / "SDL_endian.h",
        "#define SDL_BYTEORDER 1234\n#define SDL_BIG_ENDIAN 4321\n#define SDL_SwapLE16(x) (x)\n#define SDL_SwapLE32(x) (x)\n",
    )
    change(src / "SDL_version.h", "#define SDL_VERSION_ATLEAST(a,b,c) 1\n")
    change(src / "SDL_stdinc.h", "#define SDL_qsort qsort\n")
    change(
        src / "port.h",
        """#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <strings.h>
#include <math.h>
void *fps_alloc(size_t);
void *fps_zero(size_t,size_t);
void fps_free(void*);
char *fps_copy(const char*);
#define strdup fps_copy
#define malloc fps_alloc
#define calloc fps_zero
#define free fps_free
#define printf(...) ((void)0)
#define fprintf(...) ((void)0)
#define puts(...) ((void)0)
#define putchar(...) ((void)0)
""",
    )
    files = [
        src / (f + ".c")
        for f in "crispy tables m_bbox m_fixed m_misc m_argv v_video v_trans w_wad z_zone".split()
    ]
    files += sorted(
        f
        for f in (src / "doom").glob("*.c")
        if f.name.startswith(("r_", "p_"))
        and f.name not in ("p_extsaveg.c", "p_saveg.c")
    )
    files += [
        src / "doom" / (f + ".c")
        for f in "doomstat doomdef d_items info g_game m_random sounds deh_misc".split()
    ]
    for p in files + [
        src / "i_video.h",
        src / "v_trans.h",
        src / "m_fixed.h",
        src / "doom/r_defs.h",
        src / "doom/r_data.h",
    ]:
        s = originals[str(p.relative_to(out))].decode()
        if p.suffix == ".c":
            s = '#include "port.h"\n' + s
        if p.name in ("m_misc.c", "w_wad.c"):
            s = s.replace("toupper(", "port_upper(")
            s = "static int port_upper(int x){return x>=97 && x<=122?x-32:x;}\n" + s
        if p.name == "m_misc.c":
            s = (
                s[: s.index("    return sscanf(str,")]
                + "    return false; /* sem opcoes de linha de comando */"
                + s[s.index("\n}", s.index("    return sscanf(str,")) :]
            )
        if p.name == "v_trans.c":
            s = s.replace("floor(", "floorf(")
        if p.name == "m_fixed.h":
            s = s.replace("(double)", "(float)")
        if p.name == "p_setup.c":
            s = s.replace("sqrt(", "sqrtf(").replace("(double)", "(float)")
        if p.name == "w_wad.c":
            at = "    c = W_Read(l->wad_file, l->position, dest, l->size);"
            s = s.replace(
                at,
                at
                + "\n    extern void verifyLump(int,const void*,int);\n    verifyLump(lump+2,dest,c);",
            )
        if p.name in (
            "r_draw.c",
            "r_plane.c",
            "r_main.c",
            "r_bsp.c",
            "r_segs.c",
            "r_things.c",
        ):
            s = '#pragma GCC optimize("O3")\n' + s
        if p.name == "r_data.h":
            # Sem mira vertical no controle. Preservar margem para o recuo.
            s = s.replace("LOOKDIRMIN\t110", "LOOKDIRMIN\t8").replace(
                "LOOKDIRMAX\t90", "LOOKDIRMAX\t8"
            )
        # Altura maxima de 200, mais um sentinela. Manter os pads da visplane.
        if p.name == "r_defs.h":
            lo = s.index("unsigned int\t\tpad1;")
            hi = s.index("} visplane_t;", lo)
            s = s[:lo] + s[lo:hi].replace("unsigned int", "unsigned char") + s[hi:]
        if p.name == "r_plane.c":
            s = s.replace("0xffffffffu", "0xffu")
        if p.name == "r_draw.c":
            # Este perfil fixa 320 colunas, sem espelhamento ou brightmaps.
            s = s.replace("dc_colormap[dc_brightmap[source]]", "dc_colormap[0]")
            s = s.replace("ds_colormap[ds_brightmap[source]]", "ds_colormap[0]")
            s = s.replace("dest += SCREENWIDTH;", "dest += ORIGWIDTH;")
            # Os pixels de 8 bits podem ser alias de qualquer global em C.
            # Fixar as tabelas em registradores durante cada coluna e vao.
            lo = s.index("void R_DrawColumn (void)")
            hi = s.index("// UNUSED.", lo)
            column = (
                s[lo:hi]
                .replace("dc_source[", "tex[")
                .replace("dc_colormap[0]", "light")
            )
            column = column.replace(
                "columnofs[flipviewwidth[dc_x]];",
                """dc_x;
    const byte *tex = dc_source;
    const lighttable_t *light = dc_colormap[0];""",
            )
            s = s[:lo] + column + s[hi:]
            lo = s.index("//  unsigned int position", s.index("void R_DrawSpan (void)"))
            hi = s.index("// UNUSED.", lo)
            s = (
                s[:lo]
                + """    pixel_t *dest = ylookup[ds_y] + ds_x1;
    const byte *flat = ds_source;
    const lighttable_t *light = ds_colormap[0];
    unsigned x = ds_xfrac, y = ds_yfrac;
    const unsigned dx = ds_xstep, dy = ds_ystep;
    int count = ds_x2 - ds_x1 + 1;
    while (count-- > 0) {
        unsigned spot = ((y >> 10) & 0xfc0) | ((x >> 16) & 63);
        *dest++ = light[flat[spot]];
        x += dx;
        y += dy;
    }
    ds_xfrac = x;
    ds_yfrac = y;
    ds_x1 = ds_x2 + 1;
}
"""
                + s[hi:]
            )
        if p.name == "r_data.c":
            # Colunas apenas das texturas visiveis. Z_FreeTags limpa os
            # ponteiros registrados na troca de nivel.
            lo = s.index("texturecolumnlump[i] = Z_Malloc")
            hi = s.index("j = 1;", lo)
            alloc = (
                s[lo:hi].replace("[i]", "[tex]").replace("PU_STATIC,0", "PU_LEVEL,0")
            )
            for ptr in ("texturecolumnlump", "texturecolumnofs", "texturecolumnofs2"):
                alloc = alloc.replace(
                    "**" + ptr + "), PU_LEVEL,0",
                    "**" + ptr + "), PU_LEVEL,&" + ptr + "[tex]",
                )
            s = (
                s[:lo]
                + "texturecolumnlump[i]=NULL; texturecomposite[i]=NULL;\n    "
                + s[hi:]
            )
            lo = s.index("// Precalculate whatever possible.")
            s = s[:lo] + s[s.index("// Create translation table", lo) :]
            at = "    col &= texturewidthmask[tex];"
            s = s.replace(
                at,
                """    if (!texturecolumnlump[tex]) {
        texture_t *texture=textures[tex];
        if (texturecomposite[tex]) Z_Free(texturecomposite[tex]);
        """
                + alloc
                + """
        R_GenerateLookup(tex);
    }
"""
                + at,
            )
            s = s.replace(
                "patch = W_CacheLumpNum (firstspritelump+i, PU_CACHE);",
                "extern void spriteHeader(int,void*); patch_t header; spriteHeader(i,&header); patch=&header;",
            )
            s = s.replace("    R_InitTranMap();", "    /* translucencia desativada */")
        if p.name == "v_trans.h":
            s = s.replace("} cr_t;", "};")
        if p.name == "i_video.h":
            s = s.replace("(ORIGWIDTH << 2)", "ORIGWIDTH").replace(
                "(ORIGHEIGHT << 1)", "ORIGHEIGHT"
            )
        change(p, s)
    return files + [here / "game.c"]


def test_maps():
    free = []
    for phase, count in ((1, 36), (2, 32)):
        for level in range(count):
            result = sp.run(
                [out / "check", str(phase + 256 * level)],
                cwd=out,
                capture_output=True,
                text=True,
            )
            if result.returncode or not result.stdout.startswith("OK "):
                raise SystemExit(
                    f"Falha na campanha {phase}, mapa {level + 1} "
                    f"(codigo {result.returncode}): {result.stderr}"
                )
            free.append(int(result.stdout.split()[2]))
        run(out / "check", str(phase), "route", cwd=out)
    print(f"{len(free)} mapas, 120 quadros cada, minimo livre na zona: {min(free)} B")


def package():
    # Apenas o conteudo da lista, sem dados de bancada ou arquivos do usuario.
    target = out / "Freedoom-S31.zip"
    script_files = [
        p for p in here.iterdir() if p.suffix in (".c", ".py", ".h", ".inc", ".md")
    ]
    app_files = [
        here / "app" / n for n in ("app.json", "main.js", "panel.js", "icon.png")
    ]
    with ZipFile(target, "w", ZIP_DEFLATED) as z:
        z.write(here / "README.md", "LEIA-ME.md")
        z.write(out / "COPYING.md", "GPL-2.0.md")
        for name in (
            "freedoom1.wad",
            "freedoom2.wad",
            "CREDITS.txt",
            "CREDITS-MUSIC.txt",
            "COPYING.txt",
        ):
            z.write(out / "freedoom" / name, "sd/freedoom/" + name)
        for name in [p.name for p in app_files] + ["fps.bin"]:
            z.write(app / name, "sd/apps/Freedoom/" + name)
        z.write(out / "src.tar", "source/build-doom/src.tar")
        shared = [
            here.parent / n
            for n in (
                "runtime.c",
                "common/celer_io.h",
                "common/celer_screen.h",
                "build_core.py",
            )
        ]
        for p in script_files + app_files + shared:
            z.write(p, "source/" + str(p.relative_to(root)))
    print(target)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", action="store_true")
    parser.add_argument("--zip", type=Path)
    parser.add_argument(
        "--test", action="store_true", help="executa os 68 mapas no host"
    )
    parser.add_argument(
        "--package", action="store_true", help="inclui dados, executavel e fontes"
    )
    args = parser.parse_args()
    files = prepare(args.zip)
    inc = [here, src, src / "doom"]
    if args.host or args.test:
        stamp = max(
            p.stat().st_mtime
            for p in list(here.glob("*.inc"))
            + list(here.glob("*.h"))
            + list(src.rglob("*.h"))
            + list((here.parent / "common").glob("*.h"))
            + [Path(__file__)]
        )

        def cc(f):
            obj = out / (f.name + ".o")
            if not obj.exists() or obj.stat().st_mtime < max(stamp, f.stat().st_mtime):
                run(
                    "gcc",
                    "-std=gnu11",
                    "-DCELER_HOST_TEST",
                    "-O1",
                    "-g",
                    "-fwrapv",
                    "-fno-strict-aliasing",
                    "-ffunction-sections",
                    "-fdata-sections",
                    *["-I" + str(i) for i in inc],
                    "-c",
                    f,
                    "-o",
                    obj,
                )
            return obj

        with concurrent.futures.ThreadPoolExecutor(8) as ex:
            objects = list(ex.map(cc, files))
        run("gcc", "-Wl,--gc-sections", *objects, "-lm", "-o", out / "check")
    if args.test:
        test_maps()
    if args.package or not (args.host or args.test):
        app.mkdir(exist_ok=True)
        cmd = [
            sys.executable,
            here.parent / "build_core.py",
            "--compact",
            "core_fps",
            "--io",
            "--target",
            "esp32s31",
            "--keep-elf",
            out / "fps.elf",
            "--out",
            app / "fps.bin",
        ]
        for i in inc:
            cmd += ["--include", i]
        for f in files:
            cmd += ["--src", f]
        run(*cmd)
        for p in (here / "app").iterdir():
            if p.is_file():
                shutil.copyfile(p, app / p.name)
        if args.package:
            package()


if __name__ == "__main__":
    main()
