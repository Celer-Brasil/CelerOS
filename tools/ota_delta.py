#!/usr/bin/env python3
"""Gera os deltas de OTA: imagem publicada antes -> firmware novo.

O aparelho pede <pasta do firmware>/delta/<base>-<alvo>.bin (16 hex do SHA-256
anexado a imagem que ele executa e do SHA-256 do arquivo novo). Sem o arquivo,
ele baixa a imagem completa. Formato: main/OTA/OtaDelta.h.

    pip install detools
    python3 tools/ota_delta.py build-cyd/CelerOS.bin --out /tmp/delta-cyd \\
        --base build-ota-1.21.0 --base build-ota-1.22.0

--base aceita .bin, .zip de fabrica ou pasta (varrida inteira). O binario de
fabrica (CI) e o do hub tem hashes diferentes na mesma versao: passe os dois.
Bases de outra placa saem sozinhas (nome da placa no caminho, ou chip).

Cada delta e aplicado de volta antes de ser gravado, e descartado quando nao
economiza o bastante (--max-ratio).
"""

import argparse
import hashlib
import io
import struct
import sys
import zipfile
import zlib
from pathlib import Path

HEADER = struct.Struct("<4s32s32sIII")
MAGIC = b"CDL1"
WBITS = 12  # janela de 4 KB: OtaDelta::kWindow
MIN_IMAGE = 256 * 1024


def image_id(image: bytes) -> bytes:
    """SHA-256 que o esptool anexa: o mesmo que esp_partition_get_sha256 devolve."""
    if len(image) < 64 or image[0] != 0xE9 or image[23] != 1:
        raise ValueError("nao e imagem ESP com SHA-256 anexado")
    if hashlib.sha256(image[:-32]).digest() != image[-32:]:
        raise ValueError("SHA-256 anexado nao confere (imagem truncada?)")
    return image[-32:]


def delta_name(base: bytes, new: bytes) -> str:
    return f"{image_id(base).hex()[:16]}-{hashlib.sha256(new).hexdigest()[:16]}.bin"


def varint(v: int) -> bytes:
    if not 0 <= v < 1 << 32:
        raise ValueError("varint fora de 32 bits")
    out = bytearray()
    while v > 127:
        out.append(v & 127 | 128)
        v >>= 7
    out.append(v)
    return bytes(out)


def zigzag(v: int) -> bytes:
    return varint(v << 1 if v >= 0 else (-v << 1) - 1)


def rle(diff: bytes, gap: int = 4) -> bytes:
    """Pares (zeros, literais). Corrida de zeros menor que gap fica no literal."""
    out = bytearray()
    i, size = 0, len(diff)
    while i < size:
        lit = i
        while lit < size and diff[lit] == 0:
            lit += 1
        end = diff.find(bytes(gap), lit)
        end = size if end < 0 else end
        out += varint(lit - i) + varint(end - lit) + diff[lit:end]
        i = end
    return bytes(out)


def records(base: bytes, new: bytes):
    """[(diff, extra, salto)] do bsdiff do detools."""
    import detools

    buf = io.BytesIO()
    detools.create_patch(io.BytesIO(base), io.BytesIO(new), buf, compression="none")
    raw, pos = buf.getvalue(), 1

    def size():
        nonlocal pos
        byte = raw[pos]
        pos += 1
        neg, value, shift = byte & 64, byte & 63, 6
        while byte & 128:
            byte = raw[pos]
            pos += 1
            value |= (byte & 127) << shift
            shift += 7
        return -value if neg else value

    if size() != len(new) or size() != 0:
        raise ValueError("formato do detools mudou")
    out, done = [], 0
    while done < len(new):
        n = size()
        diff = raw[pos:pos + n]
        pos += n
        n = size()
        extra = raw[pos:pos + n]
        pos += n
        done += len(diff) + len(extra)
        out.append((diff, extra, size() if done < len(new) else 0))
    return out


def pack(base: bytes, new: bytes, recs) -> bytes:
    body = b"".join(varint(len(d)) + rle(d) + varint(len(e)) + e + zigzag(j) for d, e, j in recs)
    comp = zlib.compressobj(9, zlib.DEFLATED, -WBITS, 9)
    head = HEADER.pack(MAGIC, image_id(base), hashlib.sha256(new).digest(), len(base), len(new), 0)
    return head + comp.compress(body) + comp.flush()


def apply(base: bytes, delta: bytes) -> bytes:
    """Referencia em Python do que o OtaDelta.h faz no aparelho."""
    magic, base_id, target, base_len, target_len, zero = HEADER.unpack_from(delta)
    if magic != MAGIC or zero or base_id != image_id(base) or base_len != len(base):
        raise ValueError("delta de outra base")
    raw, pos = zlib.decompress(delta[HEADER.size:], -WBITS), 0

    def num():
        nonlocal pos
        value = shift = 0
        while True:
            byte = raw[pos]
            pos += 1
            value |= (byte & 127) << shift
            shift += 7
            if byte < 128:
                return value

    out, src = bytearray(), 0
    while len(out) < target_len:
        left = num()
        chunk = bytearray(base[src:src + left])
        src += left
        at = 0
        while at < left:
            at += num()
            for _ in range(num()):
                chunk[at] = (chunk[at] + raw[pos]) & 255
                at += 1
                pos += 1
        out += chunk
        n = num()
        out += raw[pos:pos + n]
        pos += n
        n = num()
        src += (n >> 1) ^ -(n & 1)
    if hashlib.sha256(out).digest() != target:
        raise ValueError("resultado nao confere com o alvo")
    return bytes(out)


def make(base: bytes, new: bytes) -> bytes:
    delta = pack(base, new, records(base, new))
    if apply(base, delta) != new:
        raise ValueError("delta nao reproduz a imagem")
    return delta


def images(path: Path):
    """(origem, bytes) de cada imagem CelerOS sob o caminho."""
    if path.is_dir():
        for sub in sorted(path.rglob("*")):
            if sub.is_file() and (sub.name == "CelerOS.bin" or sub.suffix == ".zip"):
                yield from images(sub)
    elif path.suffix == ".zip":
        with zipfile.ZipFile(path) as z:
            for name in z.namelist():
                if name.endswith("/CelerOS.bin"):
                    yield f"{path}:{name}", z.read(name)
    else:
        yield str(path), path.read_bytes()


def of_board(origin: str, board: str) -> bool:
    parts = Path(origin.split(":")[0]).parts[-3:]
    return any(p == board or p.endswith(f"_{board}.zip") for p in parts)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("firmware", type=Path, help="CelerOS.bin que sera publicado")
    ap.add_argument("--base", type=Path, action="append", required=True)
    ap.add_argument("--board", help="so bases em <placa>/ ou *_<placa>.zip")
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--max-ratio", type=float, default=0.6,
                    help="descarta delta maior que esta fracao da imagem (default 0.6)")
    args = ap.parse_args()

    new = args.firmware.read_bytes()
    new_id = image_id(new)
    args.out.mkdir(parents=True, exist_ok=True)
    if any(args.out.iterdir()):
        print(f"erro: {args.out} nao esta vazia", file=sys.stderr)
        return 1
    seen, made = {new_id}, 0
    for path in args.base:
        for origin, base in images(path):
            if args.board and path.is_dir() and not of_board(origin, args.board):
                continue
            try:
                base_id = image_id(base)
            except ValueError as e:
                print(f"pulada  {origin}: {e}")
                continue
            # chip_id no cabecalho da imagem (bytes 12-13)
            if base_id in seen or base[12:14] != new[12:14] or len(base) < MIN_IMAGE:
                continue
            seen.add(base_id)
            delta = make(base, new)
            ratio = len(delta) / len(new)
            if ratio > args.max_ratio:
                print(f"grande  {origin}: {ratio:.0%} da imagem, fica a completa")
                continue
            (args.out / delta_name(base, new)).write_bytes(delta)
            made += 1
            print(f"ok      {origin}: {len(delta)} bytes ({ratio:.1%})")
    print(f"{made} deltas em {args.out}")
    return 0 if made else 1


if __name__ == "__main__":
    sys.exit(main())
