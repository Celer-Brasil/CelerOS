#!/usr/bin/env python3
"""Pacote de OTA das placas de slot unico: delta de ida e delta de volta.

O bootloader grava o firmware novo por cima do antigo. Um setor so pode ler
setores ainda nao gravados, entao a ordem de gravacao decide o tamanho: aqui
sao tentadas a crescente, a decrescente e uma guiada pelas dependencias. O que
nenhuma ordem salva vai como literal. Formato: main/OTA/OtaInPlace.h.

    pip install detools
    python3 tools/ota_inplace.py build-cyd/CelerOS.bin --board cyd \\
        --base build-ota-1.23.1 --out /tmp/inplace-cyd [--key ota_signing_private.pem]

Sai um <16 hex da base>.bin por base, o nome que o aparelho pede ao hub. O
pacote tem de caber na particao "update"; quando nao cabe (salto grande ou
troca de SDK), publique um degrau no meio ou atualize pelo cabo.
"""

import argparse
import csv
import hashlib
import heapq
import json
import struct
import subprocess
import sys
import zlib
from pathlib import Path

from ota_delta import MIN_IMAGE, WBITS, image_id, images, of_board, records, rle, varint, zigzag

SECTOR = 4096
MAX_STEPS = 1024


def _copies(base: bytes, new: bytes):
    """[(destino, origem, tamanho)] por setor do alvo."""
    per = [[] for _ in range((len(new) + SECTOR - 1) // SECTOR)]
    dst = src = 0
    for diff, extra, jump in records(base, new):
        d, s, left = dst, src, len(diff)
        while left:
            k = min(left, SECTOR - d % SECTOR)
            per[d // SECTOR].append((d, s, k))
            d, s, left = d + k, s + k, left - k
        dst += len(diff) + len(extra)
        src += len(diff) + jump
    return per


def _by_dependency(per):
    """Grava primeiro o setor cuja perda custa menos bytes aos que ainda o leem."""
    total = len(per)
    reads = []
    for i, ops in enumerate(per):
        r = {}
        for _, s, k in ops:
            for q in range(s // SECTOR, (s + k - 1) // SECTOR + 1):
                if q != i and q < total:
                    r[q] = r.get(q, 0) + min(s + k, (q + 1) * SECTOR) - max(s, q * SECTOR)
        reads.append(r)
    lost = [0] * total
    for r in reads:
        for q, n in r.items():
            lost[q] += n
    heap = [(n, i) for i, n in enumerate(lost)]
    heapq.heapify(heap)
    order, done = [], set()
    while heap:
        n, i = heapq.heappop(heap)
        if i in done or n != lost[i]:
            continue
        done.add(i)
        order.append(i)
        for q, k in reads[i].items():
            if q not in done:
                lost[q] -= k
                heapq.heappush(heap, (lost[q], q))
    return order


def _encode(base: bytes, new: bytes, per, order) -> bytes:
    done, body, prev, shift = set(), bytearray(), -1, 0
    for i in order:
        body += zigzag(i - prev - 1)
        prev = i
        pos, end = i * SECTOR, min((i + 1) * SECTOR, len(new))
        ops = []
        for d, s, left in per[i]:
            while left:
                k = min(left, SECTOR - s % SECTOR)
                if s // SECTOR not in done:
                    if ops and ops[-1][0] + ops[-1][2] == d and ops[-1][1] + ops[-1][2] == s:
                        ops[-1][2] += k
                    else:
                        ops.append([d, s, k])
                d, s, left = d + k, s + k, left - k
        for d, s, k in ops:
            body += varint(d - pos) + new[pos:d] + varint(k) + zigzag(s - d - shift)
            body += rle(bytes((x - y) & 255 for x, y in zip(new[d:d + k], base[s:s + k])))
            shift, pos = s - d, d + k
        if pos < end:
            body += varint(end - pos) + new[pos:end]
        done.add(i)
    comp = zlib.compressobj(9, zlib.DEFLATED, -WBITS, 9)
    return comp.compress(bytes(body)) + comp.flush()


def make(base: bytes, new: bytes):
    """(delta, ordem dos setores) menor entre as tres ordens."""
    if not base or not new or max(len(base), len(new)) > MAX_STEPS * SECTOR:
        raise ValueError("imagem vazia ou maior que o slot")
    per = _copies(base, new)
    up = list(range(len(per)))
    return min(((_encode(base, new, per, o), o) for o in (up, up[::-1], _by_dependency(per))),
               key=lambda r: len(r[0]))


HEADER = struct.Struct("<4sI32s32s32s32s8I")  # + assinatura de 64 bytes
PARTITION = 512 * 1024
RESERVED = 5 * SECTOR
ROOT = Path(__file__).resolve().parent.parent


def layout(board: str) -> tuple[int, int]:
    """(particao update, slot do app) da tabela de slot unico da placa."""
    name = json.loads((ROOT / "boards/boards.json").read_text())["boards"][board]["partitions"]
    rows = [[c.strip() for c in r] for r in csv.reader((ROOT / name).read_text().splitlines())
            if r and not r[0].startswith("#")]
    size = {r[0]: int(r[4], 0) for r in rows}
    if "update" not in size:
        raise ValueError(f"{board} nao usa slot unico ({name})")
    return size["update"], size["app"]


def package(base: bytes, new: bytes, sign=None, room: int = PARTITION) -> bytes:
    """Cabecalho + ida + volta. sign(bytes) -> r||s; None = so aceito pelo cabo."""
    fwd, order = make(base, new)
    rev, _ = make(new, base)
    if RESERVED + len(fwd) + len(rev) > room:
        raise ValueError(f"pacote de {len(fwd) + len(rev)} bytes nao cabe na particao update")
    emitted = b"".join(new[i * SECTOR:(i + 1) * SECTOR] for i in order)
    head = HEADER.pack(b"CUP1", 0, image_id(base), image_id(new), hashlib.sha256(emitted).digest(),
                       hashlib.sha256(fwd + rev).digest(), 0, len(fwd), len(base), len(new),
                       len(fwd), len(rev), len(new), len(base))
    return head + (sign(head) if sign else bytes(64)) + fwd + rev


def signer(key: Path):
    def sign(data: bytes) -> bytes:
        der = subprocess.run(["openssl", "dgst", "-sha256", "-sign", str(key)], input=data,
                             stdout=subprocess.PIPE, check=True).stdout
        out, i = b"", 2
        for _ in range(2):  # SEQUENCE { INTEGER r, INTEGER s }
            size = der[i + 1]
            out += der[i + 2:i + 2 + size].lstrip(b"\0").rjust(32, b"\0")
            i += 2 + size
        return out
    return sign


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("firmware", type=Path)
    ap.add_argument("--base", action="append", type=Path, required=True, help=".bin, .zip ou pasta")
    ap.add_argument("--board", required=True,
                    help="id em boards.json: filtra as bases e define os tamanhos")
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--key", type=Path, help="chave privada ECDSA P-256 (obrigatoria para o hub)")
    args = ap.parse_args()
    new = args.firmware.read_bytes()
    room, slot = layout(args.board)
    if len(new) > slot:
        ap.error(f"imagem de {len(new)} bytes nao cabe no slot de {slot}")
    sign, seen, failed = signer(args.key) if args.key else None, {image_id(new)}, 0
    args.out.mkdir(parents=True, exist_ok=True)
    for root in args.base:
        for origin, base in images(root):
            if (root.is_dir() and not of_board(origin, args.board)) or len(base) < MIN_IMAGE:
                continue
            ident = image_id(base)
            if ident in seen or base[12:14] != new[12:14]:
                continue
            seen.add(ident)
            try:
                blob = package(base, new, sign, room)
            except ValueError as e:
                print(f"PULADA {origin}: {e}", file=sys.stderr)
                failed += 1
                continue
            name = ident.hex()[:16] + ".bin"
            (args.out / name).write_bytes(blob)
            print(f"{name}  {len(blob):>7} bytes  {origin}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
