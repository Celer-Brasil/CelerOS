#!/usr/bin/env python3
"""OTA de slot unico: gerador (tools/ota_inplace.py) x aplicador do bootloader
(main/OTA/OtaInPlace.h), com a energia cortada em CADA operacao de flash.

O aplicador roda sobre uma flash simulada: gravacao so baixa bits, e a queda
deixa o setor pela metade. Em todo caso a placa termina com a imagem nova ou a
antiga inteira. Sem dependencia externa: as copias do bsdiff sao dadas prontas.
"""

import hashlib
import random
import subprocess
import sys
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import ota_inplace as oi  # noqa: E402


def image(body: bytes) -> bytes:
    head = bytearray(24)
    head[0], head[23] = 0xE9, 1
    data = bytes(head) + body
    return data + hashlib.sha256(data).digest()


def diff(a: bytes, b: bytes) -> bytes:
    return bytes((y - x) & 255 for x, y in zip(a, b))


class InPlaceTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.dir = Path(cls.tmp.name)
        cls.exe = cls.dir / "t"
        miniz = ROOT / "components/LovyanGFX/src/lgfx/utility/lgfx_miniz.c"
        subprocess.run(["gcc", "-O2", "-c", str(miniz), "-o", str(cls.dir / "z.o")], check=True)
        subprocess.run(["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-fsanitize=undefined",
                        "-fno-sanitize-recover=undefined", "-o", str(cls.exe),
                        str(ROOT / "test/cpp/ota_inplace_test.cpp"), str(cls.dir / "z.o")], check=True)
        # Insercao de 5000 bytes no meio, enderecos alterados e um miolo grande
        # igual: ha setores que nao mudam (nao gastam rascunho) entre os que mudam.
        rnd = random.Random(7)
        a = image(rnd.randbytes(150000))
        head = bytearray(a[24:90000])
        for i in range(0, 20000, 97):
            head[i] = (head[i] + 0x24) & 255
        for i in range(60000, 80000, 9000):
            head[i] ^= 1
        b = image(bytes(head) + rnd.randbytes(5000) + a[90000:-32])
        cls.a, cls.b = a, b
        n = len(a)
        fwd = [(diff(a[:90000], b[:90000]), b[90000:95000], 0), (diff(a[90000:], b[95000:]), b"", 0)]
        rev = [(diff(b[:90000], a[:90000]), b"", 5000), (diff(b[95000:], a[90000:]), b"", 0)]
        assert len(b) == n + 5000
        real = oi.records
        oi.records = lambda x, y: fwd if x == a else rev
        try:
            (cls.fwd, cls.order), (cls.rev, _) = oi.make(a, b), oi.make(b, a)
            cls.pack = oi.package(a, b)
        finally:
            oi.records = real
        cls.args = []
        for name in ("a", "b", "fwd", "rev"):
            (cls.dir / name).write_bytes(getattr(cls, name))
            cls.args.append(str(cls.dir / name))

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_case(self, *mode):
        r = subprocess.run([str(self.exe), *self.args, *map(str, mode)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, f"{mode}: {r.stdout}{r.stderr}")
        return r.stdout

    def parallel(self, cases):
        with ThreadPoolExecutor(4) as ex:
            list(ex.map(lambda c: self.run_case(*c), cases))

    def test_round_trip_and_rehearsal(self):
        out = self.dir / "emit"
        self.run_case("normal", out)
        want = b"".join(self.b[i * 4096:(i + 1) * 4096] for i in self.order)
        self.assertEqual(out.read_bytes(), want)
        self.assertEqual(self.pack[72:104], hashlib.sha256(want).digest())
        self.assertEqual(self.pack[232:], self.fwd + self.rev)

    def test_power_cut_at_every_operation(self):
        self.parallel([("corte", i, 4) for i in range(4)])

    def test_repeated_power_cuts(self):
        self.parallel([("azar", i, 300) for i in range(4)])

    def test_tampered_delta_stays_in_bounds(self):
        self.parallel([("fuzz", i, 300) for i in range(4)])

    def test_full_slot_of_the_smartdisplay(self):
        """4 MB, 1024 passos: o diario enche o setor inteiro."""
        block = random.Random(9).randbytes(4096)
        a = image(block * 1023 + block[:4000])
        b = bytearray(a[24:-32])
        for i in range(0, len(b), 4099):
            b[i] ^= 0x55
        b = image(bytes(b))
        self.assertEqual(-(-len(b) // 4096), oi.MAX_STEPS)
        self.assertEqual(oi.layout("smartdisplay"), (1024 * 1024, 1024 * 4096))
        recs = [(diff(a, b), b"", 0)], [(diff(b, a), b"", 0)]
        real, oi.records = oi.records, lambda x, y: recs[x != a]
        try:
            files = a, b, oi.make(a, b)[0], oi.make(b, a)[0]
        finally:
            oi.records = real
        args = []
        for name, data in zip(("A", "B", "F", "R"), files):
            (self.dir / name).write_bytes(data)
            args.append(str(self.dir / name))
        old, self.args = self.args, args
        try:
            self.assertGreater(int(self.run_case("normal").split()[1]), 1000 * 5)
            self.parallel([("azar", i, 6) for i in range(4)])
            self.parallel([("corte", i * 211, 1531) for i in range(4)])
        finally:
            self.args = old

    def test_package_must_fit(self):
        rnd = random.Random(1)
        big = image(rnd.randbytes(600000))
        real, oi.records = oi.records, lambda x, y: [(b"", y, 0)]
        try:
            with self.assertRaises(ValueError):
                oi.package(self.a, big)
        finally:
            oi.records = real


if __name__ == "__main__":
    unittest.main()
