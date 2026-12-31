#!/usr/bin/env python3
"""OTA por delta: gerador (tools/ota_delta.py) x aplicador C++ (OtaDelta.h).

Compila o aplicador com ASan/UBSan e confere: ida e volta com pedacos de todo
tamanho, recusa de arquivo truncado/adulterado/com sobra e registros fora dos
limites, e bytes trocados ao acaso (o delta nao e confiavel). Sem dependencia
externa; com o detools instalado, testa tambem o gerador completo.
"""

import hashlib
import random
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import ota_delta as od  # noqa: E402


def image(body: bytes) -> bytes:
    head = bytearray(24)
    head[0], head[23] = 0xE9, 1
    data = bytes(head) + body
    return data + hashlib.sha256(data).digest()


def diff(a: bytes, b: bytes) -> bytes:
    return bytes((y - x) & 255 for x, y in zip(a, b))


class DeltaTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.dir = Path(cls.tmp.name)
        cls.exe = cls.dir / "delta_apply"
        subprocess.run(["g++", "-std=c++17", "-O1", "-g", "-Wall", "-Wextra",
                        "-fsanitize=address,undefined", "-fno-sanitize=alignment,shift",
                        "-fno-sanitize-recover=undefined", "-o", str(cls.exe),
                        str(ROOT / "test/ota/delta_apply.cpp")], check=True)
        rnd = random.Random(7)
        cls.base = image(rnd.randbytes(60000))
        # insercao de 5000 bytes, enderecos alterados e um trecho que volta atras
        body = bytearray(cls.base[24:40000] + rnd.randbytes(5000) + cls.base[40000:-32]
                         + cls.base[1000:9000])
        for i in range(0, 38000, 97):
            body[i] = (body[i] + 0x24) & 255
        cls.new = image(bytes(body))
        a, b = cls.base, cls.new
        n = len(b)
        cls.recs = [(diff(a[:40000], b[:40000]), b[40000:45000], 0),
                    (diff(a[40000:-32], b[45000:45000 + len(a) - 40032]), b"", 1000 - (len(a) - 32)),
                    (diff(a[1000:9000], b[n - 8032:n - 32]), b[n - 32:], 0)]
        cls.delta = od.pack(a, b, cls.recs)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_cpp(self, delta, step=2048, base=None):
        (self.dir / "b").write_bytes(self.base if base is None else base)
        (self.dir / "d").write_bytes(delta)
        r = subprocess.run([str(self.exe), *(str(self.dir / x) for x in "bdo"), str(step)],
                           capture_output=True, text=True)
        self.assertIn(r.returncode, (0, 1), r.stdout + r.stderr)
        return (self.dir / "o").read_bytes() if r.returncode == 0 else None

    def test_round_trip_any_chunk(self):
        self.assertEqual(od.apply(self.base, self.delta), self.new)
        for step in (1, 2, 79, 80, 81, 1000, 2048, 1 << 20):
            self.assertEqual(self.run_cpp(self.delta, step), self.new, step)

    def test_sizes_around_the_buffers(self):
        for size in (1, 1023, 1024, 1025, 4095, 4096, 4097, 8192):
            new = image(bytes(size))
            for recs in ([(b"", new, 0)],
                         [(diff(self.base[:len(new)], new), b"", 0)],
                         [(diff(self.base[:30], new[:30]), new[30:], -30)]):
                self.assertEqual(self.run_cpp(od.pack(self.base, new, recs)), new)

    def test_rejects_damaged(self):
        for cut in (0, 1, 79, 80, 81, len(self.delta) // 2, len(self.delta) - 1):
            self.assertIsNone(self.run_cpp(self.delta[:cut]), cut)
        self.assertIsNone(self.run_cpp(b"XXXX" + self.delta[4:]))
        self.assertIsNone(self.run_cpp(self.delta + bytes(5000)))
        self.assertIsNone(self.run_cpp(self.delta, base=self.base[:-1]))

    def test_rejects_out_of_range(self):
        big = 1 << 31
        for recs in ([(b"", b"", big - 1), (bytes(100), b"", 0)],
                     [(b"", b"", -5), (bytes(100), b"", 0)],
                     [(b"", b"", len(self.base) - 50), (bytes(100), b"", 0)],
                     [(bytes(200), b"", 0)],
                     [(b"", bytes(200), 0)]):
            new = bytes(100)
            self.assertIsNone(self.run_cpp(od.pack(self.base, new, recs)), recs)

    def test_rejects_bad_numbers(self):
        import struct
        import zlib
        head = od.HEADER.pack(od.MAGIC, bytes(32), bytes(32), len(self.base), 100, 0)
        for body in (b"\xff" * 5, b"\xff\xff\xff\xff\x10", b"\x64\x65\x00", b"\x64\x00\x65", b"\x65", b"\x00\x65"):
            c = zlib.compressobj(9, 8, -12)
            self.assertIsNone(self.run_cpp(head + c.compress(body) + c.flush()), body)
        self.assertEqual(struct.calcsize("<4s32s32sIII"), 80)

    def test_fuzz(self):
        (self.dir / "b").write_bytes(self.base)
        (self.dir / "d").write_bytes(self.delta)
        r = subprocess.run([str(self.exe), "--fuzz", str(self.dir / "b"), str(self.dir / "d"), "3000"],
                           capture_output=True, text=True, timeout=300)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr[-3000:])

    def test_image_id(self):
        self.assertEqual(od.image_id(self.base), self.base[-32:])
        with self.assertRaises(ValueError):
            od.image_id(self.base[:-1])

    def test_detools(self):
        try:
            import detools  # noqa: F401
        except ImportError:
            self.skipTest("detools nao instalado")
        self.assertEqual(self.run_cpp(od.make(self.base, self.new)), self.new)


if __name__ == "__main__":
    unittest.main()
