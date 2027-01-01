#!/usr/bin/env python3
"""Flasher de fabrica: a migracao mantem os dados e sobrevive a interrupcoes.

Uma flash de 4 MB em memoria faz o papel da placa; o esptool e substituido.
"""
import csv
import importlib.util
import json
import random
import struct
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
try:
    import serial.tools.list_ports  # noqa: F401
except ImportError:
    for name in ("serial", "serial.tools", "serial.tools.list_ports"):
        sys.modules[name] = types.ModuleType(name)
spec = importlib.util.spec_from_file_location("flasher", ROOT / "tools/release/flasher.py")
F = importlib.util.module_from_spec(spec)
spec.loader.exec_module(F)

KINDS = {"app": 0, "data": 1}
SUBS = {"factory": 0, "ota_0": 0x10, "ota_1": 0x11, "ota": 0, "nvs": 2, "coredump": 3, "spiffs": 0x82}


def table(name):
    out = b""
    for row in csv.reader(l for l in (ROOT / name).read_text().splitlines() if not l.startswith("#")):
        c = [x.strip() for x in row]
        sub = SUBS[c[2]] if c[2] in SUBS else int(c[2], 0)
        out += struct.pack("<HBBII16sI", 0x50AA, KINDS[c[1]], sub, int(c[3], 0), int(c[4], 0), c[0].encode(), 0)
    return out.ljust(F.TABLE_SIZE, b"\xff")


class Cut(Exception):
    pass


class Board:
    """Flash em memoria; `cut` derruba o cabo na n-esima gravacao/apagamento."""

    def __init__(self, table_name, size):
        # lixo de antes: nada pode depender de a flash estar apagada
        self.flash = bytearray(random.Random(5).randbytes(0x10000) * (size // 0x10000))
        self.flash[0x8000:0x8000 + F.TABLE_SIZE] = table(table_name)
        self.flash[0x9000:0xE000] = random.Random(1).randbytes(0x5000)
        self.cut, self.ops, self.running = None, 0, True

    def _op(self):
        self.ops += 1
        if self.ops == self.cut:
            raise Cut()

    def esptool(self, argv):
        a = [str(x) for x in argv]
        self.running = a[a.index("--after") + 1] == "hard-reset"
        for cmd in ("read-flash", "write-flash", "erase-region", "erase-flash"):
            if cmd in a:
                rest = a[a.index(cmd) + 1:]
                break
        if cmd == "read-flash":
            off, n = int(rest[0], 16), int(rest[1], 16)
            Path(rest[2]).write_bytes(self.flash[off:off + n])
        elif cmd == "erase-flash":
            self._op()
            self.flash[:] = b"\xff" * len(self.flash)
        elif cmd == "erase-region":
            self._op()
            off, n = int(rest[0], 16), int(rest[1], 16)
            self.flash[off:off + n] = b"\xff" * n
        else:
            for off, path in zip(rest[::2], rest[1::2]):
                data, off = Path(path).read_bytes(), int(off, 16)
                half = len(data) // 2
                self.flash[off:off + half] = data[:half]
                self._op()
                self.flash[off:off + len(data)] = data

    def parts(self):
        return F.parse_table(bytes(self.flash[0x8000:0x8C00]))

    def tree(self):
        _, _, off, size = self.parts()["littlefs"]
        return F.fs_tree(bytes(self.flash[off:off + size]))


def littlefs(size):
    from littlefs import LittleFS
    fs = LittleFS(block_size=4096, block_count=size // 4096, read_size=128, prog_size=128,
                  cache_size=512, name_max=255)
    rnd = random.Random(7)
    for app in range(9):
        fs.makedirs(f"/apps/App {app}")
        for k in range(5):
            with fs.open(f"/apps/App {app}/m{k}.js", "wb") as f:
                f.write(rnd.randbytes(rnd.randrange(0, 20000)))
    fs.makedirs("/vazia")
    fs.unmount()
    return bytes(fs.context.buffer)


class Cyd(unittest.TestCase):
    BOARD, FLASH = "cyd", 0x400000
    OLD, NEW = "partitions_4MB.csv", "partitions_4MB_single.csv"
    APP = 0x17F000

    def setUp(self):
        td = tempfile.TemporaryDirectory()
        self.addCleanup(td.cleanup)
        self.dir = Path(td.name)
        self.board = self.package(self.NEW)
        mock.patch.object(F, "read_mac", lambda common: "aabbccddeeff").start()
        mock.patch("builtins.print").start()
        self.addCleanup(mock.patch.stopall)

    def package(self, table_name):
        d = self.dir / "pkg"
        d.mkdir(exist_ok=True)
        new = F.parse_table(table(table_name))
        rnd = random.Random(3)
        files = []
        for name, off, data in (("bootloader", 0x1000, rnd.randbytes(0x6000)),
                                ("table", 0x8000, table(table_name)),
                                ("app", 0x10000, rnd.randbytes(self.APP)),
                                ("data", new["littlefs"][2], b"\0" * new["littlefs"][3])):
            (d / name).write_bytes(data)
            files.append({"file": name, "offset": hex(off)})
        return {"board": self.BOARD, "target": "esp32", "files": files, "_dir": d}

    def device(self, name):
        b = Board(name, self.FLASH)
        _, _, off, size = b.parts()["littlefs"]
        b.flash[off:off + size] = littlefs(size)
        mock.patch.object(F, "run_esptool", b.esptool).start()
        return b

    def check(self, b, tree, nvs):
        self.assertEqual(b.parts(), F.parse_table(table(self.NEW)))
        self.assertEqual(b.tree(), tree)
        self.assertEqual(bytes(b.flash[0x9000:0xE000]), nvs)
        self.assertEqual(bytes(b.flash[0x10000:0x10000 + self.APP]), (self.board["_dir"] / "app").read_bytes())
        _, _, off, size = b.parts()["update"]
        self.assertEqual(set(b.flash[off:off + size]), {0xFF})
        self.assertTrue(b.running)
        self.assertFalse(list(self.dir.glob("*.pendente")))

    def test_dois_slots_para_slot_unico(self):
        b = self.device(self.OLD)
        before, tree, nvs = bytes(b.flash), b.tree(), bytes(b.flash[0x9000:0xE000])
        F.update_keeping(self.board, "X", self.dir)
        self.check(b, tree, nvs)
        self.assertEqual(next(self.dir.glob("CelerOS_backup_*.bin")).read_bytes(), before)

    def test_cabo_cai_em_cada_gravacao_e_a_proxima_tentativa_conclui(self):
        b = self.device(self.OLD)
        F.update_keeping(self.board, "X", self.dir)
        for n in range(1, b.ops + 1):
            with self.subTest(gravacao=n):
                b = self.device(self.OLD)
                tree, nvs = b.tree(), bytes(b.flash[0x9000:0xE000])
                b.cut = n
                with self.assertRaises(Cut):
                    F.update_keeping(self.board, "X", self.dir)
                b.cut = None
                F.update_keeping(self.board, "X", self.dir)
                self.check(b, tree, nvs)

    def test_mesma_tabela_nao_toca_nos_dados(self):
        b = self.device(self.NEW)
        tree, nvs = b.tree(), bytes(b.flash[0x9000:0xE000])
        F.update_keeping(self.board, "X", self.dir)
        self.check(b, tree, nvs)
        self.assertFalse(list(self.dir.glob("CelerOS_backup_*")))

    def test_recusa_sem_gravar(self):
        b = self.device(self.OLD)
        off = b.parts()["littlefs"][2]
        b.flash[off:off + 0x4000] = b"\0" * 0x4000  # LittleFS estragada
        before = bytes(b.flash)
        with self.assertRaises(SystemExit):
            F.update_keeping(self.board, "X", self.dir)
        self.assertEqual(bytes(b.flash), before)
        b.flash[0x8000:0x8C00] = b"\xff" * 0xC00  # placa sem CelerOS
        before = bytes(b.flash)
        with self.assertRaises(SystemExit):
            F.update_keeping(self.board, "X", self.dir)
        self.assertEqual(bytes(b.flash), before)
        b = self.device(self.NEW)  # voltar para 768 KB nao cabe
        before = bytes(b.flash)
        with self.assertRaises(SystemExit):
            F.update_keeping(self.package(self.OLD), "X", self.dir)
        self.assertEqual(bytes(b.flash), before)

    def test_pacote_de_fabrica_e_slot_unico(self):
        cfg = json.loads((ROOT / "boards/boards.json").read_text())["boards"][self.BOARD]
        self.assertEqual(cfg["partitions"], self.NEW)
        # O esptool de verdade so existe no executavel; o release.yml roda o
        # --self-test nele.
        with mock.patch.dict(sys.modules, {"esptool": types.ModuleType("esptool")}):
            self.assertEqual(F.self_test(), 0)


class SmartDisplay(Cyd):
    BOARD, FLASH = "smartdisplay", 0x1000000
    OLD, NEW = "partitions_16MB.csv", "partitions_16MB_single.csv"
    APP = 0x2C9000


if __name__ == "__main__":
    unittest.main()
