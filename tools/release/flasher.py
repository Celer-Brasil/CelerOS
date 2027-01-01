#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""CelerOS Flasher — gravacao de fabrica via USB (linux/windows).

Procura pacotes de placa (flash.json) ao lado do executavel (ou em
CelerOS_*_*/ uma pasta abaixo), lista as placas e as portas seriais,
oferece apagar o chip (recomendado na 1a gravacao — limpa NVS antiga) e
grava tudo com o esptool embutido (binario PyInstaller).

Placa que ja roda o CelerOS pode manter apps, arquivos e Wi-Fi. Se a tabela
de particoes mudou (CYD de dois slots -> slot unico), a flash inteira e
copiada para um arquivo, a LittleFS e ampliada e conferida no PC, e so entao
a placa e gravada, com a tabela nova por ultimo.

Sem acentos no output (console do windows em cp1252).

Build do executavel (PyInstaller; --collect-all embute os stubs do esptool):
    pip install "esptool==5.6.0" "littlefs-python==0.19.2" pyinstaller
    pyinstaller --onefile --console --clean --collect-all esptool --collect-all littlefs \
        --name CelerOS_Flasher tools/release/flasher.py
"""

import json
import re
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import serial.tools.list_ports

HERE = Path(sys.executable if getattr(sys, "frozen", False) else __file__).resolve().parent


# No executavel o proprio binario e o programa; em .py o python precisa do arquivo
SELF = [] if getattr(sys, "frozen", False) else [str(Path(__file__).resolve())]
TABLE_OFFSET = 0x8000
TABLE_SIZE = 0xC00
BLOCK = 4096
UPDATE_SUBTYPE = 0x40  # pacote de OTA das placas de slot unico


def parse_table(data: bytes) -> dict[str, tuple[int, int, int, int]]:
    """Tabela de particoes: nome -> (tipo, subtipo, offset, tamanho)."""
    parts = {}
    for at in range(0, len(data) - 31, 32):
        magic, kind, sub, off, size = struct.unpack_from("<HBBII", data, at)
        if magic != 0x50AA:
            break
        parts[data[at + 12:at + 28].split(b"\0")[0].decode("ascii", "replace")] = (kind, sub, off, size)
    return parts


def _mount(image: bytes, blocks: int):
    """Monta a imagem com os parametros do firmware (boards/*/sdkconfig)."""
    from littlefs import LittleFS, UserContext
    ctx = UserContext(len(image))
    ctx.buffer[:] = image
    fs = LittleFS(context=ctx, mount=False, block_size=BLOCK, block_count=blocks,
                  read_size=128, prog_size=128, cache_size=512, lookahead_size=128,
                  block_cycles=512, name_max=255)
    fs.mount()
    return fs, ctx


def fs_tree(image: bytes) -> dict[str, bytes | None]:
    """Conteudo da LittleFS: arquivo -> bytes, pasta -> None."""
    fs, _ = _mount(image, len(image) // BLOCK)
    tree = {}
    for root, dirs, files in fs.walk("/"):
        root = root.rstrip("/")
        for d in dirs:
            tree[f"{root}/{d}"] = None
        for name in files:
            with fs.open(f"{root}/{name}", "rb") as f:
                tree[f"{root}/{name}"] = f.read()
    fs.unmount()
    return tree


def grow_fs(image: bytes, size: int) -> bytes:
    """Amplia a LittleFS no lugar e confere todos os arquivos."""
    if size < len(image):
        raise ValueError("a particao nova e menor que a atual")
    before = fs_tree(image)
    fs, ctx = _mount(image + b"\xff" * (size - len(image)), len(image) // BLOCK)
    if size > len(image):
        fs.fs_grow(size // BLOCK)
    fs.unmount()
    out = bytes(ctx.buffer)
    if fs_tree(out) != before:
        raise ValueError("a copia ampliada nao confere com a original")
    return out


def find_boards() -> list[dict]:
    """flash.json no diretorio do executavel ou uma pasta abaixo."""
    roots = [HERE, Path.cwd()]
    found = []
    seen = set()
    for root in roots:
        candidates = [root / "flash.json"]
        candidates += sorted(root.glob("*/flash.json"))
        for fj in candidates:
            if not fj.is_file():
                continue
            try:
                m = json.loads(fj.read_text(encoding="utf-8"))
                m["_dir"] = fj.parent
                m["_path"] = fj
                if m.get("board") and m["board"] not in seen:
                    seen.add(m["board"])
                    found.append(m)
            except (ValueError, KeyError):
                pass  # pacote corrompido: ignora silenciosamente no menu
    return found


def list_ports() -> list:
    """So portas USB (CH340/CP210x/FTDI/USB-Serial-JTAG tem vid); se o
    filtro zerar (driver exotico), cai para todas."""
    ports = sorted(serial.tools.list_ports.comports(), key=lambda p: p.device)
    usb = [p for p in ports if p.vid is not None]
    return usb or ports


def pick(message: str, options: list[str], default: int = 1) -> int:
    for i, opt in enumerate(options, 1):
        print(f"  {i}) {opt}")
    while True:
        try:
            raw = input(f"{message} [{default}]: ").strip()
        except EOFError:
            print("\nentrada fechada — cancelado")
            raise SystemExit(1)
        if raw == "":
            return default
        if raw.isdigit() and 1 <= int(raw) <= len(options):
            return int(raw)
        print("  opcao invalida")


def run_esptool(argv: list[str]) -> None:
    """esptool como subprocesso de nos mesmos: o esptool.main() so roda
    limpo uma vez por processo (globals/argparse), e o PyInstaller onefile
    permite "re-executar" o exe com a flag --esptool."""
    cmd = [sys.executable] + SELF + ["--esptool"] + [str(a) for a in argv]
    res = subprocess.run(cmd)
    if res.returncode != 0:
        raise SystemExit(f"\nerro: esptool falhou (codigo {res.returncode})")


def esptool_mode(argv_tail: list[str]) -> int:
    """Modo interno: argv[1] == '--esptool' — repassa pro esptool.main()."""
    import esptool
    return esptool.main(argv_tail) or 0


def esptool_args(board: dict, port: str, after: str = "hard-reset", baud: int = 460800) -> list[str]:
    args = ["--chip", board.get("target") or "auto",
            "-p", port, "-b", str(baud),
            "--before", "default-reset", "--after", after]
    if not board.get("stub", True):
        args.append("--no-stub")
    return args


def read_flash(common: list[str], offset: int, size: int) -> bytes:
    with tempfile.TemporaryDirectory(prefix="celeros-") as tmp:
        out = Path(tmp) / "flash.bin"
        run_esptool(common + ["read-flash", hex(offset), hex(size), out])
        data = out.read_bytes()
    if len(data) != size:
        raise SystemExit("\nerro: leitura incompleta da placa")
    return data


def read_mac(common: list[str]) -> str:
    res = subprocess.run([sys.executable] + SELF + ["--esptool"] + common + ["read-mac"],
                         capture_output=True, text=True, errors="replace")
    m = re.search(r"MAC:\s*((?:[0-9a-fA-F]{2}:){5,7}[0-9a-fA-F]{2})", res.stdout)
    if res.returncode or not m:
        raise SystemExit("\nerro: a placa nao respondeu\n" + (res.stdout + res.stderr)[-400:])
    return m.group(1).replace(":", "").lower()


def package_table(board: dict) -> dict:
    for entry in board["files"]:
        if int(entry["offset"], 16) == TABLE_OFFSET:
            return parse_table((board["_dir"] / entry["file"]).read_bytes())
    return {}


def keep_problem(old: dict, new: dict) -> str | None:
    """Motivo para nao poder manter os dados, ou None."""
    if "littlefs" not in old or "nvs" not in old:
        return "a placa nao tem um CelerOS"
    if "littlefs" not in new or old["nvs"] != new.get("nvs"):
        return "este pacote guarda as configuracoes em outro lugar"
    if old["littlefs"][3] > new["littlefs"][3]:
        return "o espaco de apps deste pacote e menor que o da placa"
    return None


def erase_package(common: list[str], table: dict) -> None:
    """Um pacote de OTA antigo nao pode valer para o firmware novo."""
    for kind, sub, off, size in table.values():
        if kind == 1 and sub == UPDATE_SUBTYPE:
            run_esptool(common + ["erase-region", hex(off), hex(size)])


def write_images(common: list[str], pairs: list[tuple[int, Path]]) -> None:
    total = sum(Path(p).stat().st_size for _, p in pairs)
    print(f"\ngravando {len(pairs)} imagens ({total // 1024} KB)...")
    # mode/size/freq ficam nos headers das proprias imagens (build da placa):
    # nao reescrevemos aqui — evita as variacoes de CLI (v4 underscore, v5 dash)
    run_esptool(common + ["write-flash"]
                + [str(arg) for off, path in pairs for arg in (hex(off), path)])


def flash(board: dict, port: str, erase: bool) -> None:
    """Gravacao de fabrica: todas as imagens do pacote, inclusive os apps."""
    common = esptool_args(board, port)
    if erase:
        print("\napagando o chip inteiro (isso demora um pouco)...")
        run_esptool(common + ["erase-flash"])
    else:
        erase_package(common, package_table(board))
    write_images(common, [(int(e["offset"], 16), board["_dir"] / e["file"]) for e in board["files"]])


def update_keeping(board: dict, port: str, backup_dir: Path) -> None:
    """Troca o firmware e a tabela mantendo apps, arquivos e Wi-Fi."""
    common = esptool_args(board, port)
    new = package_table(board)
    mac = read_mac(common)
    pending = backup_dir / f"CelerOS_backup_{mac}.pendente"
    whole = None
    if pending.is_file():
        # A tentativa anterior parou no meio: a LittleFS da placa pode estar
        # pela metade. A fonte boa e o backup.
        saved = backup_dir / pending.read_text(encoding="utf-8").strip()
        if not saved.is_file():
            raise SystemExit(f"\nerro: a gravacao anterior parou no meio e o backup {saved} sumiu")
        print(f"retomando a gravacao interrompida, com o backup {saved.name}")
        whole = saved.read_bytes()
        old = parse_table(whole[TABLE_OFFSET:TABLE_OFFSET + TABLE_SIZE])
    else:
        old = parse_table(read_flash(common, TABLE_OFFSET, TABLE_SIZE))
    problem = keep_problem(old, new)
    if problem:
        raise SystemExit(f"\nnao da para manter os dados: {problem}. Nada foi gravado.")

    fs_off, fs_size = new["littlefs"][2:]
    pairs = [(int(e["offset"], 16), board["_dir"] / e["file"]) for e in board["files"]]
    pairs = [p for p in pairs if p[0] != fs_off]  # fica a LittleFS da placa
    with tempfile.TemporaryDirectory(prefix="celeros-") as tmp:
        if whole is not None or old["littlefs"] != new["littlefs"]:
            if whole is None:
                end = max(p[2] + p[3] for p in old.values())
                print(f"\ncopiando a placa inteira para o PC ({end // 1024} KB, alguns minutos)...")
                try:  # 16 MB levam 3 minutos assim, e o dobro na velocidade normal
                    whole = read_flash(esptool_args(board, port, baud=921600), 0, end)
                except SystemExit:
                    print("\na leitura rapida falhou; repetindo na velocidade normal...")
                    whole = read_flash(common, 0, end)
                saved = backup_dir / f"CelerOS_backup_{mac}_{time.strftime('%Y%m%d-%H%M%S')}.bin"
                saved.write_bytes(whole)
                print(f"backup: {saved}  (contem suas senhas de Wi-Fi: nao compartilhe)")
            off, size = old["littlefs"][2:]
            try:
                grown = grow_fs(whole[off:off + size], fs_size)
            except Exception as e:  # LittleFSError, ValueError
                raise SystemExit(f"\nerro: os arquivos da placa nao puderam ser convertidos ({e}). "
                                 "Nada foi gravado.")
            img = Path(tmp) / "littlefs.bin"
            # O fim apagado nao precisa ir pelo cabo: a LittleFS apaga cada
            # bloco antes de usar, entao tanto faz o que estava la.
            used = -(-len(grown.rstrip(b"\xff")) // BLOCK) * BLOCK
            img.write_bytes(grown[:used])
            pairs.append((fs_off, img))
            pending.write_text(saved.name, encoding="utf-8")
            print(f"apps e arquivos conferidos: {size // 1024} KB -> {fs_size // 1024} KB")
        # Ate a tabela nova entrar a placa fica parada no bootloader da ROM:
        # o firmware nao pode rodar com a flash pela metade.
        hold = esptool_args(board, port, after="no-reset")
        erase_package(hold, new)
        write_images(hold, [p for p in pairs if p[0] != TABLE_OFFSET])
        write_images(common, [p for p in pairs if p[0] == TABLE_OFFSET])
    pending.unlink(missing_ok=True)


def self_test() -> int:
    """O executavel traz tudo o que a migracao usa? (roda no CI)"""
    import esptool  # noqa: F401
    from littlefs import LittleFS
    fs = LittleFS(block_size=BLOCK, block_count=192, prog_size=128, read_size=128, cache_size=512,
                  name_max=255)
    fs.makedirs("/apps/Teste")
    with fs.open("/apps/Teste/main.js", "wb") as f:
        f.write(bytes(range(256)) * 40)
    fs.unmount()
    out = grow_fs(bytes(fs.context.buffer), 352 * BLOCK)
    print("ok: conversao de 768 KB para", len(out) // 1024, "KB")
    return 0


def main() -> int:
    if len(sys.argv) > 1 and sys.argv[1] == "--esptool":
        return esptool_mode(sys.argv[2:])
    if len(sys.argv) > 1 and sys.argv[1] == "--self-test":
        return self_test()

    print("== CelerOS Flasher ==")
    print("(gravacao de fabrica; atualizacoes futuras chegam por OTA)\n")

    boards = find_boards()
    if not boards:
        print("nenhum pacote de placa encontrado (flash.json).")
        print("extraia o zip da sua placa na MESMA pasta deste executavel.")
        return 1

    labels = [f"{b['board']}  v{b.get('version', '?')}" for b in boards]
    b = boards[pick("placa", labels) - 1]
    print(f"\nplaca: {b['board']} ({len(b['files'])} imagens)")

    ports = list_ports()
    if not ports:
        print("\nnenhuma porta serial encontrada — conecte a placa por USB.")
        return 1
    port_labels = [f"{p.device} — {p.description}" for p in ports]
    port = ports[pick("porta", port_labels) - 1].device

    mode = pick("o que fazer com os dados da placa?",
                ["apagar tudo e instalar do zero (1a gravacao)",
                 "atualizar e manter apps, arquivos e Wi-Fi",
                 "reinstalar os apps de fabrica, mantendo so a NVS (apaga os arquivos)"])

    print(f"\n{b['board']} em {port} — ENTER para comecar, Ctrl+C cancela")
    try:
        input()
    except EOFError:
        pass  # entrada piped: segue direto (uso em script)
    if mode == 2:
        update_keeping(b, port, HERE)
    else:
        flash(b, port, erase=mode == 1)
    print("\nOK! A placa reiniciou no CelerOS.")
    if mode != 2:
        print("Proximos passos no aparelho: idioma, WiFi e hora (Settings).")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        print("\ncancelado")
        sys.exit(130)
