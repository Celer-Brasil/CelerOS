"""Prepara os IWADs e um indice de leitura para o motor freestanding."""

from hashlib import sha256
from zipfile import ZipFile
from struct import unpack_from, iter_unpack
from zlib import crc32

digests = [
    "7323bcc168c5a45ff10749b339960e98314740a734c30d4b9f3337001f9e703d",
    "a8772e088847032510d97ba2312406a6998f21cbab44d4ff10696faa9c0ecd4b",
]


def prepare_assets(out, archive):
    folder = out / "freedoom"
    folder.mkdir(exist_ok=True)
    if archive:
        with ZipFile(archive) as data:
            for name in (
                "freedoom1.wad",
                "freedoom2.wad",
                "COPYING.txt",
                "CREDITS.txt",
                "CREDITS-MUSIC.txt",
            ):
                (folder / name).write_bytes(data.read("freedoom-0.13.0/" + name))
    rows = []
    for i, digest in enumerate(digests, 1):
        path = folder / f"freedoom{i}.wad"
        if not path.exists() or sha256(path.read_bytes()).hexdigest() != digest:
            raise SystemExit(f"{path}: use --zip freedoom-0.13.0.zip")
        data = path.read_bytes()
        count, offset = unpack_from("<II", data, 4)
        directory = data[offset : offset + count * 16]
        entries = list(iter_unpack("<II8s", directory))
        names = [name.rstrip(b"\0") for _, _, name in entries]
        sprites = entries[names.index(b"S_START") + 1 : names.index(b"S_END")]
        rows.append(f"static const short sprites{i}[][4] = {{")
        for pos, _, _ in sprites:
            rows.append("{%d,%d,%d,%d}," % unpack_from("<hhhh", data, pos))
        rows.append("};")
        sums = [crc32(data[:12]), crc32(directory)] + [
            crc32(data[p : p + n]) for p, n, _ in entries
        ]
        rows.append(f"static const unsigned checks{i}[] = {{")
        rows.extend("0x%08x," % c for c in sums)
        rows.append("};")
    return "\n".join(rows) + "\n"
