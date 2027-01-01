#!/usr/bin/env python3
"""Testes do celerctl contra um device simulado (protocolo HostLink).

Sem hardware: um FakeDevice espelha o comportamento do firmware (parser
v1/v2 com CRC, ACK seq/total dos chunks, READ com offset) e responde na
hora. Valida o lado host — o lado device e coberto pelos testes C++ do
HostFrame.h (test/cpp/run_tests.cpp) e pela bancada.

    python3 -m unittest test.test_celerctl -v
"""

import io
import json
import re
import os
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import zlib
import builtins
import hashlib
import zipfile
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import celerctl as C  # noqa: E402

KL = C.KL
MAGIC = 0x43


def frame_v2(cmd, payload=b"", status=None):
    if status is not None:
        payload = bytes([status]) + payload
    head = struct.pack("<BH", cmd, len(payload))
    return (bytes([MAGIC]) + head + struct.pack("<I", zlib.crc32(head + payload) & 0xFFFFFFFF)
            + payload)


def frame_v1(cmd, payload=b"", status=None):
    if status is not None:
        payload = bytes([status]) + payload
    return bytes([MAGIC, cmd]) + struct.pack("<H", len(payload)) + payload


# ---- fotos de profiling (KL_STATS) sinteticas: A e B separadas por uma
# janela de ~300ms. Runtime por task e cumulativo; total_rt em 2 nucleos
# avanca ~2x a janela. Deltas esperados: IDLE0 +1.000.000us, main +50.000us,
# "nova" nasceu na janela (base 0, rt inteiro).
STATS_SNAP_A = {
    "uptime_us": 60_000_000, "cpu_mhz": 240,
    "heap": {"free": 200_000, "min": 150_000, "largest": 90_000,
             "int_free": 100_000, "int_min": 80_000, "int_largest": 60_000,
             "psram_free": 4_000_000, "psram_total": 8_000_000,
             "psram_min": 3_900_000, "psram_largest": 3_000_000},
    "js": {"active": 1, "launch_free": 180_000, "now_free": 160_000,
           "allocs": 500, "allocs_peak": 700},
    "loop": {"busy_us": 1_000_000, "total_us": 10_000_000},
    "ui": {"frames": 100, "presents": 200, "us": 400_000, "us_max": 8_000},
    "total_rt_us": 55_000_000,
    "tasks": [
        {"n": "main", "s": "R", "p": 1, "stk": 12_000, "rt": 20_000_000},
        {"n": "IDLE0", "s": "r", "p": 0, "stk": 900, "rt": 30_000_000},
        {"n": "wifi", "s": "B", "p": 23, "stk": 4_000, "rt": 5_000_000},
    ],
    "trunc": 0,
}
STATS_SNAP_B = {
    "uptime_us": 60_300_000, "cpu_mhz": 240,
    "heap": {"free": 195_000, "min": 150_000, "largest": 88_000,
             "int_free": 98_000, "int_min": 80_000, "int_largest": 60_000,
             "psram_free": 3_900_000, "psram_total": 8_000_000,
             "psram_min": 3_900_000, "psram_largest": 3_000_000},
    "js": {"active": 1, "launch_free": 180_000, "now_free": 155_000,
           "allocs": 560, "allocs_peak": 700},
    "loop": {"busy_us": 1_050_000, "total_us": 10_100_000},
    "ui": {"frames": 107, "presents": 215, "us": 431_000, "us_max": 9_500},
    "total_rt_us": 56_060_000,
    "tasks": [
        {"n": "main", "s": "R", "p": 1, "stk": 11_800, "rt": 20_050_000},
        {"n": "IDLE0", "s": "r", "p": 0, "stk": 890, "rt": 31_000_000},
        {"n": "wifi", "s": "B", "p": 23, "stk": 4_000, "rt": 5_000_000},
        {"n": "nova", "s": "B", "p": 2, "stk": 2_048, "rt": 10_000},
    ],
    "trunc": 0,
}


class FakeDevice:
    """Espelho minimo do firmware para os testes do host.

    Cada write() do celerctl e um frame completo (o host nunca parte
    frames). `drop_chunk`/`corrupt_chunk` simulam o canal ruim: o frame
    some ou chega com um bit virado (CRC nao fecha — device descarta).
    """

    def __init__(self, serial, proto=2, chunk=4096, win=4):
        self.ser = serial
        self.proto = proto
        self.chunk = chunk
        self.win = win
        self.files = {}           # path -> bytes (conteudo para READ)
        self.dirs = {}            # path -> [nomes] (conteudo para LS)
        self.page_size = 4096     # entradas por pagina de LS (forcar poucas no teste)
        self.wr_path = None
        self.wr_data = None
        self.wr_seq = 0
        self.wr_crc = 0
        self.drop_chunk = []      # seqs cujo WRITE_CHUNK some no caminho (1x cada)
        self.corrupt_chunk = []   # seqs que chegam com 1 byte virado (1x cada)
        self.execs = []           # linhas EXEC recebidas (o "rescan" do install)
        self.exec_out = {}        # linha EXEC -> (exit, saida) para svc/crash
        self.log_ring = b""       # bytes que o LOG_DUMP/LOG_ON entregam
        # fila de fotos de profiling: cada KL_STATS devolve a proxima (a
        # ultima repete — o celerctl top pede 2+ seguidas)
        self.stats_q = [STATS_SNAP_A]
        # canal hostil (RODADA 3): lixo antes da resposta, resposta saindo
        # corrompida, ACK/resposta retida (device cala), respostas de READ
        # atrasadas alem do timeout do host
        self.garbage_next = 0
        self.corrupt_reply_next = 0
        self.ack_hold = 0
        self.read_hold = 0
        self.read_held = []
        self.exec_hold = 0
        self.hold_clock = None   # RelogioApressado: avanca o relogio do host
        self.hellos = 0
        self.infos = 0

    # ---- envio de resposta
    def reply(self, cmd, payload=b"", status=0):
        fr = frame_v2(cmd, payload, status) if self.proto == 2 \
            else frame_v1(cmd, payload, status)
        if self.garbage_next > 0:
            self.garbage_next -= 1
            # byte a mais do console (USB-JTAG/ruido): lixo antes do magic,
            # sem formar frame — o host cacara o 0x43 e seguira limpo
            self.ser.rx += b"\x00\x12I (99) main: ruido entre frames\r\n"
        if self.corrupt_reply_next > 0:
            self.corrupt_reply_next -= 1
            bad = bytearray(fr)
            bad[-1] ^= 0xFF  # ultimo byte do CRC: frame nao fecha
            fr = bytes(bad)
        self.ser.rx += fr

    # ---- recepcao
    def _lost_in_transit(self, data):
        """True se o frame nao chega integro ao device (drop/corrupt)."""
        if data[0] != MAGIC or data[1] != KL["WRITE_CHUNK"] or self.proto != 2:
            return False
        (seq,) = struct.unpack("<H", data[8:10])
        if seq in self.drop_chunk:
            self.drop_chunk.remove(seq)
            if self.hold_clock is not None:
                self.hold_clock.armed = True  # silencio: relogio do host salta
            return True  # sumiu: nenhum ACK, host reenvia no timeout
        if seq in self.corrupt_chunk:
            self.corrupt_chunk.remove(seq)
            if self.hold_clock is not None:
                self.hold_clock.armed = True  # silencio: relogio do host salta
            return True  # bit virado: CRC do frame nao fecha, device descarta
        return False

    def on_bytes(self, data):
        if self._lost_in_transit(data):
            return
        cmd, payload, ok = self.parse(data)
        if not ok:
            return  # CRC invalido: firmware descarta e espera reenvio
        getattr(self, "op_%02x" % cmd, lambda p: self.reply(cmd, b"opcode?", 1))(payload)

    def parse(self, data):
        if data[0] != MAGIC:
            return None, None, False
        cmd = data[1]
        (ln,) = struct.unpack("<H", data[2:4])
        off = 4
        if self.proto == 2:
            (crc,) = struct.unpack("<I", data[4:8])
            off = 8
            if crc != zlib.crc32(data[1:4] + data[off:off + ln]) & 0xFFFFFFFF:
                # fallback do firmware (HostFrame.h): HELLO v1 de um host
                # que ainda nao conhece a versao chega com "CELE" no lugar
                # do crc — devolve os bytes ao payload e cai para proto 1
                if cmd == 0x01 and struct.pack("<I", crc) == b"CELE":
                    self.proto = 1
                    return cmd, b"CELE" + data[off:off + ln], True
                return None, None, False
        return cmd, data[off:off + ln], True

    # ---- OTA (espelho do HostLink.cpp): injecao das quedas vistas na bancada
    def op_13(self, p):  # OTA_BEGIN
        self.ota = bytearray()
        self.ota_seq = 0
        self.ota_crc = 0
        self.ota_open = True
        self.ota_ops = getattr(self, "ota_ops", []) + ["BEGIN"]
        self.reply(KL["OTA_BEGIN"], b"app1")

    def op_14(self, p):  # OTA_CHUNK [seq][dados]
        (seq,) = struct.unpack("<H", p[:2])
        if seq in getattr(self, "ota_noise_at", []):
            # bytes perdidos na UART: o parser ressincroniza em lixo e responde
            # a rejeicao com um cmd inventado; o chunk nao vale
            self.ota_noise_at.remove(seq)
            self.reply(0xA6, b"payload grande demais", 1)
            return
        if seq != self.ota_seq:
            self.reply(KL["OTA_CHUNK"], struct.pack("<HI", self.ota_seq, len(self.ota)))
            return
        self.ota += p[2:]
        self.ota_crc = zlib.crc32(bytes(p[2:]), self.ota_crc) & 0xFFFFFFFF
        self.ota_seq += 1
        self.reply(KL["OTA_CHUNK"], struct.pack("<HI", self.ota_seq, len(self.ota)))

    def op_15(self, p):  # OTA_END [crc][tamanho]
        self.ota_ops = getattr(self, "ota_ops", []) + ["END"]
        crc, size = struct.unpack("<II", p[:8])
        if not getattr(self, "ota_open", False):
            if getattr(self, "end_idempotent", True) and getattr(self, "ota_done", None) == (crc, size):
                self.reply(KL["OTA_END"], struct.pack("<I", size))   # reenvio confirmado
            else:
                self.reply(KL["OTA_END"], b"OTA nao iniciada", 1)
            return
        if (crc, size) != (self.ota_crc, len(self.ota)):
            self.ota_open = False
            self.reply(KL["OTA_END"], b"crc/tamanho divergem no fim da OTA", 1)
            return
        self.ota_open = False
        self.ota_done = (crc, size)
        if getattr(self, "end_reply_lost", 0) > 0:
            self.end_reply_lost -= 1   # aplicou e marcou o boot; a resposta se perdeu
            return
        self.reply(KL["OTA_END"], struct.pack("<I", size))

    def op_16(self, p):  # OTA_ABORT
        self.ota_ops = getattr(self, "ota_ops", []) + ["ABORT"]
        self.ota_open = False
        self.reply(KL["OTA_ABORT"])

    # ---- handlers
    def op_01(self, p):  # HELLO
        self.hellos += 1
        v2 = p == b"CELERCTL2"
        if v2:
            ident = f"CelerOS 9.9|test|api 99|proto 2|chunk {self.chunk}|win {self.win}"
        else:
            ident = "CelerOS 9.9|test|api 99|proto 1"
        # resposta sai no formato VIGENTE da sessao; a troca para v2 vale
        # para o frame SEGUINTE (espelho do handleHello do firmware)
        self.reply(KL["HELLO"], ident.encode())
        self.proto = 2 if v2 else 1

    def op_21(self, p):  # RES_CTL: gateway USB (espelho do Resources::usbCtl)
        sub, req, ln = p[0], p[1], (p[2] << 8) | p[3]
        body = bytes(p[4:4 + ln])
        S = C.SUB
        net = getattr(self, "net", {"net": "celer", "prov": 0})
        out = None
        if sub == S["DESCRIBE"]:
            out = json.dumps({"id": "1CAE", "name": "Celer-1CAE", "board": "test", "api": 40,
                              "prov": net["prov"], "usb": 1, "relay": 0}).encode()
        elif sub in (S["LIST"], S["MESH"]):
            out = b"\x00"
        elif sub == S["JOIN"]:
            nl = body[0]
            nome, pl = body[1:1 + nl], body[1 + nl]
            senha = body[2 + nl:]
            if 1 <= nl <= 15 and 8 <= pl <= 64 and len(senha) == pl:
                self.net = {"net": nome.decode(), "prov": 1}
                self.joined = (nome, senha)
                out = b""
        elif sub == S["LEAVE"]:
            self.net = {"net": "celer", "prov": 0}
            out = b""
        elif sub == S["NET"]:
            self.net_flags = getattr(self, "net_flags", []) + [body]
            out = json.dumps(dict(net, node="1CAE", name="Celer-1CAE", pc="FFAE")).encode()
        elif sub == S["SEND"]:
            self.sent = getattr(self, "sent", []) + [((body[0] << 8) | body[1], body[2:])]
            out = b""
        elif sub == S["OPEN_AT"]:
            node, nl = (body[0] << 8) | body[1], body[2]
            nome = body[3:3 + nl].decode()
            h = 3
            self.opened = (node, nome, body[4 + nl:].decode())
            out = bytes((h,))
            # o EV_STATE do tick chega depois da resposta
            self.reply(KL["RES_CTL"], bytes((req, 0, 1)) + out)
            self.push_event(bytes((2, h, 1, 0, node >> 8, node & 0xFF)))   # opening
            ok = nome != "ocupado"
            self.push_event(bytes((2, h, 2 if ok else 3, 0 if ok else 2, node >> 8, node & 0xFF)))
            return
        elif sub == S["HWRITE"]:
            h, d = body[0], body[1:]
            self.relay_ops = getattr(self, "relay_ops", []) + [d]
            if d[:1] == b"\x01":
                self.relay_state = d[1]
            elif d[:1] == b"\x02":
                self.push_event(bytes((3, h, 2, getattr(self, "relay_state", 0))))
            out = b""
        elif sub == S["ACCEPT"]:
            self.accepting = body[:1] == b"\x01"
            out = b""
        elif sub == S["INVITE"]:
            self.invited = body[1:].decode()
            out = b"\x01" if getattr(self, "bonded", False) else b"\x00"
        elif sub == S["INVITE_CODE"]:
            out = b"" if body == b"123456" else None
            self.code_used = body
        elif sub in (S["SNAP_AT"], S["REC_AT"], S["PLAY_AT"]):
            node = (body[0] << 8) | body[1]
            self.media = (sub, node, body[2:])
            h = 4
            self.reply(KL["RES_CTL"], bytes((req, 0, 1, h)))
            caminho = {S["SNAP_AT"]: C.PC_PATHS["PC_SNAP_PATH"], S["REC_AT"]: C.PC_PATHS["PC_REC_PATH"]}.get(sub)
            if caminho:
                self.files[caminho] = b"JPEGouWAV" * 10
            self.push_event(bytes((2, h, 1, 0, node >> 8, node & 0xFF)))
            self.push_event(bytes((2, h, 7, 0, node >> 8, node & 0xFF)))   # done
            return
        elif sub == S["HCLOSE"]:
            self.closed = body[0]
            out = b""
        if out is None:
            self.reply(KL["RES_CTL"], b"recusado", 1)
            return
        self.reply(KL["RES_CTL"], bytes((req, len(out) >> 8, len(out) & 0xFF)) + out)

    def push_event(self, ev, seq=0):
        """KL_RES_DATA nao-solicitado com sid 0 (evento do no virtual)."""
        payload = bytes((0, 0, seq >> 8, seq & 0xFF)) + ev
        self.ser.rx += frame_v2(KL["RES_DATA"], payload) if self.proto == 2 \
            else frame_v1(KL["RES_DATA"], payload)

    def op_02(self, p):  # INFO: JSON do sistema (o pair imprime board/versao)
        self.infos += 1
        self.reply(KL["INFO"], json.dumps({
            "version": "9.9", "board": "test", "api": 99, "uptime_s": 60,
            "app_part": "app1", "app_state": "valid",
        }).encode())

    def op_20(self, p):  # STATS: foto de profiling (JSON)
        snap = self.stats_q.pop(0) if len(self.stats_q) > 1 else self.stats_q[0]
        self.reply(KL["STATS"], json.dumps(snap).encode())

    # ---- logcat: ring em RAM (LOG_DUMP copia; LOG_ON drena e liga o stream)
    def _push_log_frames(self, data):
        for i in range(0, len(data), 512):
            payload = b"\x00" + data[i:i + 512]
            self.ser.rx += (frame_v2(KL["LOG_DATA"], payload) if self.proto == 2
                            else frame_v1(KL["LOG_DATA"], payload))

    def op_10(self, p):  # LOG_ON
        self.log_on = True
        self.reply(KL["LOG_ON"])
        self._push_log_frames(getattr(self, "log_ring", b""))

    def op_11(self, p):  # LOG_OFF
        self.log_on = False
        self.reply(KL["LOG_OFF"])

    def op_1d(self, p):  # LOG_DUMP: anuncia o total e manda o ring em frames
        data = getattr(self, "log_ring", b"")
        self.reply(KL["LOG_DUMP"], struct.pack("<I", len(data)))
        self._push_log_frames(data)

    def op_06(self, p):  # WRITE_BEGIN
        self.wr_path = p.rstrip(b"\0").decode()
        self.wr_data = bytearray()
        self.wr_seq = 0
        self.wr_crc = 0
        self.reply(KL["WRITE_BEGIN"])

    def op_07(self, p):  # WRITE_CHUNK
        if self.wr_data is None:
            self.reply(KL["WRITE_CHUNK"], b"escrita nao iniciada", 1)
            return
        if self.proto == 2:
            (seq,) = struct.unpack("<H", p[:2])
            if seq != self.wr_seq:
                # duplicado/atrasado: ACK aponta o proximo esperado, sem aplicar
                self.reply(KL["WRITE_CHUNK"], struct.pack("<HI", self.wr_seq, len(self.wr_data)))
                return
            data = p[2:]
            self.wr_seq += 1
        else:
            data = p
        self.wr_data += data
        self.wr_crc = zlib.crc32(bytes(data), self.wr_crc) & 0xFFFFFFFF
        if self.ack_hold > 0:
            # device cala: chunk APLICADO e ACK perdido no caminho (o reenvio
            # do host cai no dup-ACK com o total verdadeiro, como no firmware)
            self.ack_hold -= 1
            if self.hold_clock is not None:
                self.hold_clock.armed = True  # silencio: relogio do host salta
            return
        if self.proto == 2:
            self.reply(KL["WRITE_CHUNK"], struct.pack("<HI", self.wr_seq, len(self.wr_data)))
        else:
            self.reply(KL["WRITE_CHUNK"])

    def op_08(self, p):  # WRITE_END
        if self.wr_data is None:
            self.reply(KL["WRITE_END"], b"escrita nao iniciada", 1)
            return
        total = len(self.wr_data)
        if self.proto == 2:
            crc_host, size_host = struct.unpack("<II", p[:8]) if len(p) >= 8 else (0, 0xFFFFFFFF)
            if crc_host != self.wr_crc or size_host != total:
                self.wr_data = None
                self.reply(KL["WRITE_END"], b"crc/tamanho divergem no fim da escrita", 1)
                return
            self.files[self.wr_path] = bytes(self.wr_data)
            self.wr_data = None
            self.reply(KL["WRITE_END"], struct.pack("<II", total, self.wr_crc))
        else:
            self.files[self.wr_path] = bytes(self.wr_data)
            self.wr_data = None
            self.reply(KL["WRITE_END"], struct.pack("<I", total))

    def op_05(self, p):  # READ: path\0 + u32 offset + u32 want
        if getattr(self, "event_on_read", False):
            # o gateway empurra um evento do no virtual no meio do pull
            self.push_event(b"\x01\xbb\x02\x01W\x00ping")
        err = getattr(self, "read_error", None)
        if err:
            # device recusa a leitura (arquivo sumiu, FS ocupado): status 1
            # com o motivo — o host TEM que mostrar o motivo, nao "frame
            # inesperado durante pull"
            self.reply(KL["READ"], err.encode() if isinstance(err, str) else err, 1)
            return
        if self.read_held:
            # resposta atrasada finalmente sai (chegou ANTES da resposta nova:
            # o device responde na ordem dos pedidos)
            self.ser.rx += self.read_held.pop(0)
        if self.read_hold > 0:
            # device cala: resposta retida (host reenvia apos o timeout)
            self.read_hold -= 1
            z = p.index(b"\0")
            off, want = struct.unpack("<II", p[z + 1:z + 9])
            data = self.files.get(p[:z].decode(), b"")
            body = data[off:off + want]
            resp = struct.pack("<I", off) + body if self.proto == 2 else body
            self.read_held.append(frame_v2(KL["READ"], resp, status=0) if self.proto == 2
                                  else frame_v1(KL["READ"], resp, status=0))
            if self.hold_clock is not None:
                self.hold_clock.armed = True  # silencio: relogio do host salta
            return
        z = p.index(b"\0")
        path = p[:z].decode()
        off, want = struct.unpack("<II", p[z + 1:z + 9])
        data = self.files.get(path, b"")
        body = data[off:off + want]
        if self.proto == 2:
            self.reply(KL["READ"], struct.pack("<I", off) + body)
        else:
            self.reply(KL["READ"], body)

    def op_04(self, p):  # STAT: path -> exists,isDir,u32 size,u32 mtime
        path = p.rstrip(b"\0").decode()
        data = self.files.get(path)
        if data is None:
            self.reply(KL["STAT"], b"\x00")
        else:
            self.reply(KL["STAT"], struct.pack("<BBI", 1, 0, len(data)) + b"\0" * 4)

    def op_03(self, p):  # LS: path\0 [u32 cursor] -> [u32 next] u16 n + entradas
        z = p.index(b"\0")
        path = p[:z].decode()
        rest = p[z + 1:]
        names = sorted(self.dirs.get(path, []))
        if len(rest) >= 4:  # paginado
            (cursor,) = struct.unpack("<I", rest[:4])
            page = names[cursor:cursor + self.page_size]
            nxt = 0 if cursor + len(page) >= len(names) else cursor + len(page)
            head = struct.pack("<IH", nxt, len(page))
        else:  # pedido antigo: tudo num frame
            page = names
            head = struct.pack("<H", len(page))
        body = b""
        for name in page:
            data = self.files.get(f"{path}/{name}")
            rec = struct.pack("<BIIB", 0 if data is not None else 1,
                              len(data or b""), 0, len(name))
            body += rec + name.encode()
        self.reply(KL["LS"], head + body)

    def op_09(self, p):  # DELETE: path\0 [u8 1=recursivo]
        z = p.index(b"\0")
        path = p[:z].decode()
        recursive = p[z + 1:] == b"\x01"
        if path in getattr(self, "fail_delete", ()):
            self.reply(KL["DELETE"], b"ocupado", 1)
            return
        if recursive:
            for k in [k for k in self.files if k.startswith(path + "/")]:
                del self.files[k]
            for k in [k for k in self.dirs if k == path or k.startswith(path + "/")]:
                del self.dirs[k]
        else:
            self.files.pop(path, None)
            self.dirs.pop(path, None)
        self.reply(KL["DELETE"])

    def op_0a(self, p):  # MKDIR: path\0 — cria a cadeia inteira no modelo
        path = p.rstrip(b"\0").decode().strip("/")
        partes = path.split("/") if path else []
        for i in range(1, len(partes) + 1):
            d = "/" + "/".join(partes[:i])
            self.dirs.setdefault(d, [])
            if i > 1:
                pai = "/" + "/".join(partes[:i - 1])
                if partes[i - 1] not in self.dirs[pai]:
                    self.dirs[pai].append(partes[i - 1])
        self.reply(KL["MKDIR"])

    def op_0b(self, p):  # RENAME
        src, dst = p.rstrip(b"\0").decode().split("\0")
        if src not in self.files:
            self.reply(KL["RENAME"], b"ausente", 1)
            return
        self.files[dst] = self.files.pop(src)
        self.reply(KL["RENAME"])

    def op_0c(self, p):  # EXEC: cmdline -> u8 exit + u32 len + saida
        line = p.rstrip(b"\0").decode()
        self.execs.append(line)
        if self.exec_hold > 0:
            # device cala no shell: EXEC some (host NAO reenvia: comando pode
            # ter efeito; tem que falhar com timeout limpo)
            self.exec_hold -= 1
            if self.hold_clock is not None:
                self.hold_clock.armed = True  # silencio: relogio do host salta
            return
        rc, out = self.exec_out.get(line, (0, ""))
        body = out.encode("utf-8") if isinstance(out, str) else out
        # reply ja prefixa o status: payload = [exit u8][len u32][saida] e o
        # link.exec pula exatamente o status
        if len(body) > self.chunk - 1:
            # handleExec: o primeiro frame so carrega rc+len; a saida sai em
            # frames KL_EXEC_CONT de MAX_PAYLOAD-1
            self.reply(KL["EXEC"], bytes([rc]) + struct.pack("<I", len(body)))
            off = 0
            cap = self.chunk - 1
            while off < len(body):
                self.reply(KL["EXEC_CONT"], body[off:off + cap])
                off += cap
            return
        self.reply(KL["EXEC"], bytes([rc]) + struct.pack("<I", len(body)) + body)


class FakeSerial:
    def __init__(self, device):
        self.dev = device
        self.rx = b""
        self.timeout = 3.0
        self.port = "FAKE"
        self.baudrate = C.DEFAULT_BAUD

    def write(self, data):
        self.dev.on_bytes(data)
        return len(data)

    def read(self, n):
        out, self.rx = self.rx[:n], self.rx[n:]
        clk = getattr(self.dev, "hold_clock", None) if self.dev is not None else None
        if not out and clk is not None and clk.armed:
            # silencio do device: o tempo "passa" de uma vez para o host e os
            # timeouts (10-30 s reais) disparam na hora do teste
            clk.armed = False
            clk.offset += 12.0
        return out

    def reset_input_buffer(self):
        self.rx = b""

    def close(self):
        pass


class RelogioApressado:
    """time.monotonic com offset controlavel para os testes de canal hostil:
    o FakeDevice ARMA o avanco quando cala e o FakeSerial dispara o salto no
    primeiro read sem dados. Instalar com C.time = shim (restaurar no fim)."""

    def __init__(self):
        self.offset = 0.0
        self.armed = False

    def monotonic(self):
        return time.monotonic() + self.offset

    def __getattr__(self, name):  # sleep/time/etc: os reais
        return getattr(time, name)


def make_link(proto=2, chunk=4096, win=4):
    ser = FakeSerial(None)
    dev = FakeDevice(ser, proto=proto, chunk=chunk, win=win)
    ser.dev = dev
    link = C.HostLink.__new__(C.HostLink)  # sem porta real
    link.ser = ser
    link.timeout = 3.0
    link.push_queue = []
    link.proto = 1
    link.max_chunk = C.CHUNK
    link.win = 1
    link.exec_timeout = 5.0     # EXEC do "rescan" no caminho do install
    return link, dev


def tmpfile(payload):
    f = tempfile.NamedTemporaryFile(delete=False)
    f.write(payload)
    f.close()
    return f.name


def run_cli(argv, link):
    """Roda um comando do parser contra o link fake. Devolve
    (stdout, stderr, exit code); SystemExit do die()/comandos vira o code."""
    args = C.build_parser().parse_args(argv)
    orig = C.open_link
    C.open_link = lambda a: link
    out, err = io.StringIO(), io.StringIO()
    code = 0
    try:
        with redirect_stdout(out), redirect_stderr(err):
            try:
                args.func(args)
            except SystemExit as e:
                code = e.code if isinstance(e.code, int) else 1
            except C.CelerError as e:
                # mesmo tratamento do main() do celerctl: erro virou die
                err.write(f"erro: {e}\n")
                code = 1
    finally:
        C.open_link = orig
    return out.getvalue(), err.getvalue(), code


class TestGestos(unittest.TestCase):
    def test_separa_gestos_sem_separar_dedos(self):
        for argv in (["tap", "80", "90", "120"], ["mtap", "80", "90", "20", "30", "120"]):
            link = Mock()
            with self.subTest(argv=argv), patch.object(C.time, "sleep"):
                _, err, code = run_cli(argv, link)
                self.assertEqual(code, 0, err)
                samples, = link.touch.call_args.args
                self.assertGreater(samples[0][3], 0)
                self.assertEqual([s[3] for s in samples[1:]], [120] if argv[0] == "tap" else [0, 120, 0])

    def test_chega_ao_destino_antes_de_soltar(self):
        link = Mock()
        with patch.object(C.time, "sleep"):
            _, err, code = run_cli(
                ["swipe", "146", "398", "546", "380", "670", "--finger", "2"], link)
        self.assertEqual(code, 0, err)
        samples, = link.touch.call_args.args
        self.assertGreater(samples[0][3], 0)
        self.assertEqual(samples[0][:3], (True, 146, 398))
        self.assertEqual(samples[-2][:3], (True, 546, 380))
        self.assertTrue(all(down and finger == 2 for down, _, _, _, finger in samples[:-1]))
        self.assertEqual(sum(s[3] for s in samples[1:-1]), 670)
        self.assertEqual(samples[-1], (False, 0, 0, 20, 2))


class TestProto2(unittest.TestCase):
    def test_hello_negocia_v2(self):
        link, dev = make_link()
        ident = link.hello()
        self.assertEqual(link.proto, 2)
        self.assertEqual(link.max_chunk, 4096)
        self.assertEqual(link.win, 4)
        self.assertIn("proto 2", ident)

    def test_push_completo_e_crc(self):
        link, dev = make_link()
        link.hello()
        payload = bytes(range(256)) * 700  # 179200 bytes ~ 44 chunks
        path = tmpfile(payload)
        try:
            link.write_file(path, "/local/x.bin", progress=False)
        finally:
            os.unlink(path)
        self.assertEqual(dev.files["/local/x.bin"], payload)

    def test_reenvio_sai_antes_da_sessao_uart_expirar(self):
        # o firmware larga a sessao UART ociosa em 8 s e volta a 115200: a
        # espera do ACK nao pode usar os 30 s da OTA (CYD, 2026-12-30)
        link = C.HostLink.__new__(C.HostLink)
        link.max_chunk, link.proto, link.win, link.push_queue = 66, 2, 1, []
        sent, waits = [], []

        class Ser:
            def write(self, data):
                sent.append(data)

        def read_frame(expect_cmd=None, timeout=None):
            waits.append(timeout)
            if len(sent) == 1:
                clock[0] += timeout
                raise C.CelerError("timeout")
            return C.KL["OTA_CHUNK"], b"\x00" + struct.pack("<HI", 1, 10)

        clock = [100.0]
        link.ser, link._read_frame = Ser(), read_frame
        link._frame = lambda cmd, payload: payload
        with patch.object(C.time, "monotonic", lambda: clock[0]):
            applied, _ = link._pump_chunks(io.BytesIO(b"x" * 10), 10, C.KL["OTA_CHUNK"], 30.0, None)
        self.assertEqual(applied, 10)
        self.assertEqual(len(sent), 2)
        self.assertLess(max(waits), 8.0)

    def test_push_com_chunk_perdido_recupera(self):
        link, dev = make_link()
        link.hello()
        payload = b"z" * 40000  # ~10 chunks
        path = tmpfile(payload)
        try:
            dev.drop_chunk = [3]  # o chunk 3 some no caminho (1x)
            link.write_file(path, "/local/y.bin", progress=False)
        finally:
            os.unlink(path)
        self.assertEqual(dev.files["/local/y.bin"], payload)  # sem buraco/duplicacao

    def test_push_com_corrupcao_cai_no_crc(self):
        link, dev = make_link()
        link.hello()
        payload = b"q" * 12000
        path = tmpfile(payload)
        try:
            dev.corrupt_chunk = [1]  # byte virado: CRC do frame rejeita, host reenvia
            link.write_file(path, "/local/z.bin", progress=False)
        finally:
            os.unlink(path)
        self.assertEqual(dev.files["/local/z.bin"], payload)

    def test_pull_pipelined(self):
        link, dev = make_link()
        link.hello()
        payload = bytes((i * 13) & 0xFF for i in range(60000))
        dev.files["/local/big.bin"] = payload
        fd, path = tempfile.mkstemp()
        os.close(fd)
        try:
            link.read_file("/local/big.bin", path, progress=False)
            with open(path, "rb") as f:
                self.assertEqual(f.read(), payload)
        finally:
            os.unlink(path)

    def test_pull_com_evento_do_no_virtual_no_meio(self):
        # bancada 2026-10-16: o gateway empurra KL_RES_DATA a qualquer hora e
        # os lacos de pull/screencap abortavam com "frame inesperado"
        link, dev = make_link()
        link.hello()
        dev.event_on_read = True
        payload = bytes((i * 7) & 0xFF for i in range(20000))
        dev.files["/local/x.bin"] = payload
        fd, path = tempfile.mkstemp()
        os.close(fd)
        try:
            link.read_file("/local/x.bin", path, progress=False)
            with open(path, "rb") as f:
                self.assertEqual(f.read(), payload)
            self.assertTrue(any(c == KL["RES_DATA"] for c, _ in link.push_queue))
        finally:
            os.unlink(path)

    def test_hold_mantem_a_sessao(self):
        link, dev = make_link()
        link.hello()
        n0 = getattr(dev, "hellos", 0)
        orig = dev.op_01

        def contando(p):
            dev.hellos = getattr(dev, "hellos", 0) + 1
            orig(p)
        dev.op_01 = contando
        link.KEEPALIVE_S = 0.2
        link.hold(1.0)
        self.assertGreaterEqual(getattr(dev, "hellos", 0) - n0, 3)

    def test_caminho_legado_proto1(self):
        # --proto 1 do CLI: host fala v1 de proposito com firmware novo
        C.FORCE_PROTO1 = True
        try:
            link, dev = make_link()
            link.hello()
            self.assertEqual(link.proto, 1)
            self.assertEqual(link.win, 1)
            payload = b"a" * 9000
            path = tmpfile(payload)
            try:
                link.write_file(path, "/local/v1.bin", progress=False)  # stop-and-wait
            finally:
                os.unlink(path)
            self.assertEqual(dev.files["/local/v1.bin"], payload)
            # pull v1 (stop-and-wait) tambem fecha
            dev.files["/local/b.bin"] = payload
            fd, path = tempfile.mkstemp()
            os.close(fd)
            try:
                link.read_file("/local/b.bin", path, progress=False)
                with open(path, "rb") as f:
                    self.assertEqual(f.read(), payload)
            finally:
                os.unlink(path)
        finally:
            C.FORCE_PROTO1 = False


    def test_ls_paginado_e_rm_recursivo(self):
        link, dev = make_link()
        link.hello()
        dev.page_size = 5  # forca 3 paginas
        names = [f"app{i:02d}" for i in range(12)]
        dev.dirs["/local/apps"] = list(names)
        for i, n in enumerate(names):
            dev.files[f"/local/apps/{n}"] = b"x" * i
        entries = link.ls("/local/apps")
        self.assertEqual([e["name"] for e in entries], names)
        self.assertTrue(all(not e["dir"] for e in entries))
        # rm -r: um comando apaga a arvore inteira
        link.delete("/local/apps", recursive=True)
        self.assertNotIn("/local/apps", dev.dirs)
        self.assertEqual([k for k in dev.files if k.startswith("/local/apps/")], [])


class TestCanalHostil(unittest.TestCase):
    """Estados parciais do enlace vistos na bancada: device cala no meio,
    byte a mais do console, resposta saindo corrompida, CRC errado 2x, EXEC
    sem resposta e o re-hello do retry. O RelogioApressado evita dormir os
    timeouts reais: o silencio do device avanca o relogio do host."""

    def relogio(self):
        shim = RelogioApressado()
        self.addCleanup(setattr, C, "time", C.time)
        C.time = shim
        return shim

    def test_byte_a_mais_do_console_nao_confunde_resposta(self):
        link, dev = make_link()
        link.hello()
        dev.garbage_next = 1  # ruido entre frames: o host cacara o magic
        info = link.info()
        self.assertEqual(info["board"], "test")
        self.assertEqual(dev.infos, 1)  # sem retry: resync foi suficiente

    def test_resposta_corrompida_descarta_e_le_a_proxima(self):
        link, dev = make_link()
        link.hello()
        body = json.dumps({"version": "9.9", "board": "t2", "api": 99}).encode()
        boa = frame_v2(KL["INFO"], b"\x00" + body)
        ruim = bytearray(boa)
        ruim[-1] ^= 0xFF  # CRC nao fecha
        link.keep_push = True  # nao limpar o rx pre-semeado
        link.ser.rx += bytes(ruim) + boa
        cmd, payload = link.xfer(KL["INFO"])
        self.assertEqual(cmd, KL["INFO"])
        self.assertEqual(json.loads(payload[1:].decode())["board"], "t2")
        self.assertEqual(dev.hellos, 1)  # sem retry: o resync do host bastou

    def test_info_sem_resposta_reenvia_com_rehello(self):
        link, dev = make_link()
        link.hello()
        shim = self.relogio()
        dev.hold_clock = shim
        orig = dev.op_02

        def calando(p):
            dev.op_02 = orig  # so a primeira vez
            shim.armed = True  # o timeout de 3 s do xfer dispara ja
        dev.op_02 = calando
        info = link.info()
        self.assertEqual(info["board"], "test")
        self.assertEqual(dev.infos, 1)  # a resposta vale na 2a tentativa
        self.assertEqual(dev.hellos, 2)  # retry fez re-hello (sessao pode ter caido)

    def test_push_device_cala_no_meio_e_reenvia(self):
        link, dev = make_link()
        link.hello()
        shim = self.relogio()
        dev.hold_clock = shim
        dev.ack_hold = 2  # dois ACKs se perdem (chunk aplicado, resposta nao)
        payload = b"k" * 30000  # ~8 chunks de 4094
        path = tmpfile(payload)
        try:
            link.write_file(path, "/local/calado.bin", progress=False)
        finally:
            os.unlink(path)
        self.assertEqual(dev.files["/local/calado.bin"], payload)

    def test_push_crc_errado_2x(self):
        link, dev = make_link()
        link.hello()
        shim = self.relogio()
        dev.hold_clock = shim
        dev.drop_chunk = [2, 2]  # o MESMO chunk some duas rodadas seguidas
        payload = b"w" * 30000
        path = tmpfile(payload)
        try:
            link.write_file(path, "/local/crc2x.bin", progress=False)
        finally:
            os.unlink(path)
        self.assertEqual(dev.files["/local/crc2x.bin"], payload)

    def test_pull_v1_resposta_atrasada_nao_vaza_pro_offset_seguinte(self):
        # v1 sem offset na resposta: o device responde na ordem dos pedidos;
        # a copia atrasada de um pedido reenviado reescreve o MESMO trecho e
        # NUNCA pode ser atribuida ao offset seguinte (gravava dado errado)
        link, dev = make_link(proto=1)
        link.hello(force_v1=True)
        self.assertEqual(link.proto, 1)
        shim = self.relogio()
        dev.hold_clock = shim
        want = C.CHUNK - 1  # teto de leitura v1 (max_chunk - 1)
        payload = bytes((i * 31) & 0xFF for i in range(2 * want + 500))
        dev.files["/local/v1atr.bin"] = payload
        dev.read_hold = 1  # a 1a resposta alem do timeout do host
        fd, path = tempfile.mkstemp()
        os.close(fd)
        try:
            link.read_file("/local/v1atr.bin", path, progress=False)
            with open(path, "rb") as f:
                self.assertEqual(f.read(), payload)
        finally:
            os.unlink(path)

    def test_pull_v2_resposta_atrasada_repede_a_janela(self):
        link, dev = make_link()
        link.hello()
        shim = self.relogio()
        dev.hold_clock = shim
        payload = bytes((i * 17) & 0xFF for i in range(50000))
        dev.files["/local/v2atr.bin"] = payload
        dev.read_hold = 1
        fd, path = tempfile.mkstemp()
        os.close(fd)
        try:
            link.read_file("/local/v2atr.bin", path, progress=False)
            with open(path, "rb") as f:
                self.assertEqual(f.read(), payload)
        finally:
            os.unlink(path)

    def test_exec_saida_grande_em_continuacoes(self):
        # handleExec: 1o frame so rc+len; a saida sai em KL_EXEC_CONT de
        # MAX_PAYLOAD-1 (o host acumula ate out_len, log intercalado vai
        # para a fila)
        link, dev = make_link()
        link.hello()
        saida = "".join(f"linha {i:05d} do shell\n" for i in range(400))  # ~9 KB
        dev.exec_out["ls /local"] = (0, saida)
        code, out = link.exec("ls /local")
        self.assertEqual(code, 0)
        self.assertEqual(out, saida)
        conts = [c for c in dev.execs]  # o EXEC chegou uma unica vez
        self.assertEqual(conts, ["ls /local"])

    def test_exec_sem_resposta_falha_sem_reenviar(self):
        # EXEC nao e idempotente ("reboot" passaria por ali): timeout limpo,
        # nenhum reenvio automatico
        link, dev = make_link()
        link.hello()
        shim = self.relogio()
        dev.hold_clock = shim
        dev.exec_hold = 1
        with self.assertRaises(C.CelerError) as ctx:
            link.exec("svc setup x")
        self.assertIn("timeout", str(ctx.exception))
        self.assertEqual(dev.execs, ["svc setup x"])  # uma unica vez

    def test_timeout_mutavel_do_ser_e_restaurado(self):
        # read_exact usa ser.timeout como relogio da leitura; sem o restore
        # ele ficava <= 1.0 para sempre (o set_baud reabria a porta errado)
        link, dev = make_link()
        link.hello()
        self.assertEqual(link.ser.timeout, 3.0)
        link.info()
        self.assertEqual(link.ser.timeout, 3.0)

    def test_pull_com_erro_do_device_mostra_o_motivo(self):
        # READ respondido com status 1 (arquivo sumiu, FS ocupado): o motivo
        # do payload e o diagnostico — nao "frame inesperado durante pull"
        # (que mandava cacar ruido de canal quando o problema era do FS)
        link, dev = make_link()
        link.hello()
        dev.files["/local/sumiu.bin"] = b"x" * 100
        dev.read_error = "arquivo sumiu no meio"
        fd, path = tempfile.mkstemp()
        os.close(fd)
        try:
            with self.assertRaises(C.CelerError) as ctx:
                link.read_file("/local/sumiu.bin", path, progress=False)
            self.assertIn("arquivo sumiu no meio", str(ctx.exception))
        finally:
            os.unlink(path)

    def test_pull_resposta_curta_no_meio_nao_passa_por_completo(self):
        # READ volta com MENOS bytes que o pedido no meio do arquivo (ele
        # encolheu entre o stat e a leitura, ou o FS serviu inode velho): o
        # `done` marcava o trecho com o tamanho PEDIDO, o `got` final fechava
        # em total e o pull terminava "ok" com o arquivo local truncado —
        # corrupcao calada (o local ficava com o lixo/zeros do trecho)
        link, dev = make_link()
        link.hello()
        dados = bytes(range(256)) * 100  # 25600 B, 7 chunks de 4091
        dev.files["/local/encurta.bin"] = dados
        orig = dev.op_05
        lidos = {"n": 0}

        def encurtando(p):
            lidos["n"] += 1
            if lidos["n"] == 2:
                z = p.index(b"\0")
                off, want = struct.unpack("<II", p[z + 1:z + 9])
                dev.reply(KL["READ"], struct.pack("<I", off) + dados[off:off + 10])
                return
            orig(p)
        dev.op_05 = encurtando
        fd, path = tempfile.mkstemp()
        os.close(fd)
        try:
            with self.assertRaises(C.CelerError) as ctx:
                link.read_file("/local/encurta.bin", path, progress=False)
            self.assertIn("resposta curta", str(ctx.exception))
        finally:
            os.unlink(path)

    def test_pull_v1_resposta_curta_no_meio_nao_passa_por_completo(self):
        # mesmo caso no caminho legado: o tamanho pedido vem da entrada em voo
        # (a resposta v1 nao traz offset)
        link, dev = make_link(proto=1)
        link.hello(force_v1=True)
        want = C.CHUNK - 1
        dados = bytes((i * 7) & 0xFF for i in range(2 * want + 100))
        dev.files["/local/encurta1.bin"] = dados
        orig = dev.op_05
        lidos = {"n": 0}

        def encurtando(p):
            lidos["n"] += 1
            if lidos["n"] == 2:
                z = p.index(b"\0")
                off, want_n = struct.unpack("<II", p[z + 1:z + 9])
                dev.reply(KL["READ"], dados[off:off + 10])
                return
            orig(p)
        dev.op_05 = encurtando
        fd, path = tempfile.mkstemp()
        os.close(fd)
        try:
            with self.assertRaises(C.CelerError) as ctx:
                link.read_file("/local/encurta1.bin", path, progress=False)
            self.assertIn("resposta curta", str(ctx.exception))
        finally:
            os.unlink(path)

    def test_resposta_de_outro_comando_vira_erro_claro(self):
        # resposta com cmd DIFERENTE do pedido (frame tardio apos uma
        # ressincronizacao): xfer DEVOLVIA o frame e o chamador parseava
        # payload trocado (info() ia fazer json.loads de "proto 2")
        link, dev = make_link()
        link.hello()
        dev.op_02 = lambda p: dev.reply(KL["HELLO"], b"proto 2")
        with self.assertRaises(C.CelerError) as ctx:
            link.info()
        self.assertIn("inesperada", str(ctx.exception))
        self.assertIn("0x%02x" % KL["INFO"], str(ctx.exception))

    def test_ctrl_c_no_push_manda_write_abort(self):
        # Ctrl-C no meio do push: o WRITE_ABORT (o device remove o parcial)
        # tinha que sair tambem — sem ele o arquivo ficava pela metade no FS
        link, dev = make_link()
        link.hello()
        vistos = []
        orig = dev.on_bytes

        def espionando(data):
            if len(data) > 1 and data[1] == KL["WRITE_ABORT"]:
                vistos.append("abort")
            orig(data)
        dev.on_bytes = espionando

        def kaboom(*a, **k):
            raise KeyboardInterrupt()
        link._pump_chunks = kaboom
        path = tmpfile(b"x" * 100)
        try:
            with self.assertRaises(KeyboardInterrupt):
                link.write_file(path, "/local/x.bin", progress=False)
        finally:
            os.unlink(path)
        self.assertEqual(vistos, ["abort"])

    def test_read_chunk_clampa_o_pedido_ao_frame_anunciado(self):
        # cat/_app_meta/_read_remote_json pediam CHUNK fixo (4096): em device
        # que anuncia chunk menor a resposta nao caberia no frame anunciado
        link, dev = make_link(chunk=512)
        link.hello()
        self.assertEqual(link.max_chunk, 512)
        dev.files["/local/pequeno.bin"] = b"d" * 900
        pedidos = []
        orig = dev.on_bytes

        def espionando(data):
            if data[1] == KL["READ"]:
                corpo = data[8:] if dev.proto == 2 else data[4:]
                z = corpo.index(b"\0")
                pedidos.append(struct.unpack("<I", corpo[z + 5:z + 9])[0])
            orig(data)
        dev.on_bytes = espionando
        data = link.read_chunk("/local/pequeno.bin", 0, 4096)
        self.assertEqual(len(data), 507)  # 512 - 1 (status) - 4 (offset v2)
        self.assertEqual(pedidos, [507])

    def test_touch_coordenada_negativa_vira_erro_claro(self):
        # x/y/delay vao como u16 no fio: -5 era struct.error com traceback
        link, dev = make_link()
        link.hello()
        with self.assertRaises(C.CelerError):
            link.touch([(True, -5, 100, 0)])

    def test_touch_dedo_fora_do_byte_vira_erro_claro(self):
        # o dedo vai como u8: --finger 999 era ValueError cru do bytes([999])
        # no meio do payload, com traceback em vez da mensagem
        link, dev = make_link()
        link.hello()
        with self.assertRaises(C.CelerError) as cm:
            link.touch([(True, 10, 10, 0, 999)])
        self.assertIn("dedo", str(cm.exception))
        # faixa valida passa a guarda (o FakeDevice nao implementa TOUCH: o
        # erro seguinte e "opcode?", nunca "dedo"/ValueError de bytes)
        with self.assertRaises(C.CelerError) as cm2:
            link.touch([(True, 10, 10, 0, 1), (False, 0, 0, 80, 1)])
        self.assertNotIn("dedo", str(cm2.exception))


class TestOpenLink(unittest.TestCase):
    """open_link: o fallback do try_open e para o baud ALTO (device ficou
    em 921600 apos um `dev` morto; o restore so vem no idle de 8s). Com -b
    no default, repetir o 115200 era reabrir a mesma porta que falhou."""

    def _fake_hostlink(self, bauds):
        chamados = []

        class FakeLink:
            def __init__(self, port, timeout=3.0, baud=C.DEFAULT_BAUD,
                         token=None, prompt=True):
                self.port_arg = port
                self.baud = baud
                self.ser = type("S", (), {"baudrate": baud, "port": port,
                                          "timeout": timeout})()
                chamados.append(baud)

            def hello(self):
                # 1a tentativa (sempre 115200) nao responde: e o caso que o
                # fallback existe para cobrir
                if len(chamados) == 1:
                    raise C.CelerError("timeout lendo do dispositivo")

            def close(self):
                pass

        return FakeLink, chamados

    def _open(self, baud):
        FakeLink, chamados = self._fake_hostlink(bauds := [])
        orig = C.HostLink
        C.HostLink = FakeLink
        try:
            args = C.argparse.Namespace(port="/dev/ttyFAKE", token=None,
                                        baud=baud, exec_timeout=None,
                                        low_lines=False)
            link = C.open_link(args)
        finally:
            C.HostLink = orig
        return link, chamados

    def test_fallback_vai_para_o_baud_alto_com_default(self):
        link, chamados = self._open(C.DEFAULT_BAUD)
        self.assertEqual(chamados, [C.DEFAULT_BAUD, 921600])
        self.assertEqual(link.baud, 921600)

    def test_fallback_respeita_o_baud_explicito(self):
        link, chamados = self._open(9600)
        self.assertEqual(chamados, [C.DEFAULT_BAUD, 9600])
        self.assertEqual(link.baud, 9600)

    def test_open_link_quieto_levanta_celererror(self):
        # verify_ota_boot repete a sonda por ~60 s durante o reboot: o die()
        # do open_link encerrava a conferencia na 1a tentativa sem resposta
        # (SystemExit nao e CelerError, o laco de retry nao pegava)
        class Morto:
            def __init__(self, port, timeout=3.0, baud=C.DEFAULT_BAUD,
                         token=None, prompt=True):
                self.baud = baud
                self.ser = type("S", (), {"baudrate": baud, "port": port,
                                          "timeout": timeout})()

            def hello(self):
                raise C.CelerError("timeout lendo do dispositivo")

            def close(self):
                pass
        orig = C.HostLink
        C.HostLink = Morto
        try:
            args = C.argparse.Namespace(port="/dev/ttyFAKE", token=None,
                                        baud=C.DEFAULT_BAUD, exec_timeout=None,
                                        low_lines=False)
            with self.assertRaises(C.CelerError):
                C.open_link(args, quiet=True)
            err = io.StringIO()
            with redirect_stderr(err), self.assertRaises(SystemExit):
                C.open_link(args)
            self.assertIn("nao responde", err.getvalue())
        finally:
            C.HostLink = orig


class TestOta(unittest.TestCase):
    """Quedas da OTA vistas na bancada (2026-10-07/08) contra o FakeDevice."""

    def _ota(self, dev_setup=None, size=20000):
        link, dev = make_link()
        link.hello()
        link.ota_end_timeout = 0.3
        if dev_setup:
            dev_setup(dev)
        img = bytes((i * 7) % 251 for i in range(size))
        path = tmpfile(img)
        try:
            out = link.ota_write(path, progress=False)
        finally:
            os.unlink(path)
        return out, dev, img

    def test_ota_completa(self):
        (part, written), dev, img = self._ota()
        self.assertEqual((part, written), ("app1", len(img)))
        self.assertEqual(bytes(dev.ota), img)

    def test_ruido_do_parser_reenvia_e_nao_aborta(self):
        def setup(dev):
            dev.ota_noise_at = [2]   # a 2a janela ve o frame de lixo (cmd 0xa6)
        (part, written), dev, img = self._ota(setup)
        self.assertEqual(bytes(dev.ota), img)              # imagem intacta
        self.assertNotIn("ABORT", dev.ota_ops)

    def test_resposta_do_end_perdida_e_confirmada_no_reenvio(self):
        def setup(dev):
            dev.end_reply_lost = 1
        (part, written), dev, img = self._ota(setup)
        self.assertEqual(written, len(img))
        self.assertEqual(dev.ota_ops.count("END"), 2)      # reenviou o END
        self.assertNotIn("ABORT", dev.ota_ops)

    def test_end_perdido_em_firmware_antigo_nao_aborta(self):
        def setup(dev):
            dev.end_reply_lost = 1
            dev.end_idempotent = False
        with self.assertRaises(C.OtaEndUnknown):
            self._ota(setup)

    def test_ctrl_c_no_meio_da_ota_manda_abort(self):
        # Ctrl-C depois do BEGIN: o OTA_ABORT tinha que sair do mesmo jeito —
        # sem ele o device ficava "OTA em curso" e recusava o canal ate um
        # begin futuro
        link, dev = make_link()
        link.hello()
        link.ota_end_timeout = 0.3

        def kaboom(*a, **k):
            raise KeyboardInterrupt()
        link._pump_chunks = kaboom
        path = tmpfile(b"y" * 1000)
        try:
            with self.assertRaises(KeyboardInterrupt):
                link.ota_write(path, progress=False)
        finally:
            os.unlink(path)
        self.assertEqual(dev.ota_ops, ["BEGIN", "ABORT"])

    def test_stable_port_resolve_by_id(self):
        self.assertEqual(C.stable_port("192.168.0.9"), "192.168.0.9")
        self.assertEqual(C.stable_port("/dev/nao-existe-xyz"), "/dev/nao-existe-xyz")


class TestDebugProxy(unittest.TestCase):
    """split_frames: o leitor nao-bloqueante do `celerctl debug`."""

    def test_frames_inteiros_e_lixo_de_console(self):
        dbg = KL["DEBUG_DATA"]
        wire = b"I (123) wifi: texto do console\r\n" + frame_v2(dbg, b"\x04\x81\x01\x00") + frame_v2(dbg, b"abc")
        frames, rest = C.split_frames(wire, 2)
        self.assertEqual(frames, [(dbg, b"\x04\x81\x01\x00"), (dbg, b"abc")])
        self.assertEqual(rest, b"")

    def test_frame_pela_metade_espera_o_resto(self):
        dbg = KL["DEBUG_DATA"]
        full = frame_v2(dbg, bytes(range(200)))
        got, buf = [], b""
        for i in range(len(full)):  # byte a byte: nada se perde no meio
            buf += full[i:i + 1]
            frames, buf = C.split_frames(buf, 2)
            got += frames
        self.assertEqual(got, [(dbg, bytes(range(200)))])

    def test_crc_errado_descarta_e_resincroniza(self):
        dbg = KL["DEBUG_DATA"]
        bad = bytearray(frame_v2(dbg, b"xyz"))
        bad[-1] ^= 0xFF
        frames, rest = C.split_frames(bytes(bad) + frame_v2(dbg, b"ok"), 2)
        self.assertEqual(frames, [(dbg, b"ok")])

    def test_keep_push_nao_perde_frames_do_debugger(self):
        # attach do app chega ENTRE dois comandos: o xfer seguinte nao pode
        # limpar a entrada/fila, e a resposta velha do keepalive e descartada
        link, dev = make_link()
        link.hello()
        link.keep_push = True
        dbg = frame_v2(KL["DEBUG_DATA"], b"2 20700 v2.7.0 alvo\n")
        stale = frame_v2(KL["HELLO"], b"proto 2", status=0)
        link.ser.rx += dbg + stale
        link.xfer(KL["WRITE_BEGIN"], b"/local/x\0")
        self.assertEqual(link.push_queue, [(KL["DEBUG_DATA"], b"2 20700 v2.7.0 alvo\n")])

    def test_sem_keep_push_continua_limpando(self):
        link, dev = make_link()
        link.hello()
        link.ser.rx += frame_v2(KL["DEBUG_DATA"], b"x")
        link.xfer(KL["WRITE_BEGIN"], b"/local/x\0")
        self.assertEqual(link.push_queue, [])

    def test_proto1(self):
        frames, _ = C.split_frames(frame_v1(KL["LOG_DATA"], b"\x00linha\n"), 1)
        self.assertEqual(frames, [(KL["LOG_DATA"], b"\x00linha\n")])


class TestStats(unittest.TestCase):
    """KL_STATS (celerctl top/stats): round-trip do protocolo e a matematica
    de delta (CPU% por task, fps, busy%) feita no host."""

    def test_stats_round_trip(self):
        link, dev = make_link()
        link.hello()
        snap = link.stats()
        self.assertEqual(snap["uptime_us"], 60_000_000)
        self.assertEqual(snap["heap"]["psram_total"], 8_000_000)
        self.assertEqual(len(snap["tasks"]), 3)
        self.assertEqual(snap["tasks"][0]["n"], "main")

    def test_top_app1_sem_heap_js(self):
        native = dict(STATS_SNAP_B, app1=1, js=dict(STATS_SNAP_B["js"], active=0))
        text = C._render_top(STATS_SNAP_A, native, 0.3)
        self.assertIn("APP1 nativo", text)
        self.assertNotIn("app JS:", text)
        self.assertNotIn("APP1 nativo", C._render_top(STATS_SNAP_A, STATS_SNAP_B, 0.3))

    def test_delta_cpu_por_task(self):
        rows, total = C._task_rows(STATS_SNAP_A, STATS_SNAP_B)
        self.assertEqual(total, 1_060_000)  # 56.060.000 - 55.000.000
        by_name = {r["n"]: r for r in rows}
        self.assertEqual(by_name["IDLE0"]["drt"], 1_000_000)
        self.assertAlmostEqual(by_name["IDLE0"]["cpu"], 100.0 * 1_000_000 / 1_060_000)
        self.assertEqual(by_name["main"]["drt"], 50_000)
        self.assertEqual(by_name["wifi"]["drt"], 0)  # nada rodou na janela
        self.assertEqual(by_name["nova"]["drt"], 10_000)  # nasceu: base 0
        # soma das taxas ~ nucleos x 100 (2 cores)
        self.assertAlmostEqual(sum(r["cpu"] for r in rows), 100.0 * 1_060_000 / 1_060_000)

    def test_render_top(self):
        text = C._render_top(STATS_SNAP_A, STATS_SNAP_B, 0.3)
        self.assertIn("CPU 240 MHz", text)
        self.assertIn("janela 300 ms", text)
        self.assertIn("PSRAM", text)
        self.assertIn("frag 23%", text)
        empty = dict(STATS_SNAP_B, heap=dict(STATS_SNAP_B["heap"], psram_free=0, psram_largest=0))
        self.assertIn("frag 0%", " ".join(C._summary_lines(empty)))
        self.assertIn("app JS", text)  # js.active
        # ordenado por CPU: IDLE0 (janela dominante) antes de main
        self.assertLess(text.index("IDLE0"), text.index("main"))
        # taxa da UI na janela: 7 quadros em 300ms ~ 23 fps
        self.assertIn("23 fps", text)
        # task nascida na janela aparece
        self.assertIn("nova", text)

    def test_top_relogio_da_placa_e_ui_nativa(self):
        a = dict(STATS_SNAP_A, kui=dict(presents=1, compose_us=20, push_us=30, partial=1))
        b = dict(STATS_SNAP_B, uptime_us=60_500_000,
                 kui=dict(presents=5, compose_us=8020, push_us=6030, partial=4))
        text = C._render_top(a, b, 0.3)
        self.assertIn("janela 500 ms", text)
        self.assertIn("UI 14 fps", text)
        self.assertIn("UI nativa: 8.0 fps  compor 2.00 ms  enviar 1.50 ms  parciais 3/4", text)
        self.assertIn("maior bloco 58.6K", text)
        self.assertIn("variacao -2.0K", text)
        self.assertIn("sem taxas", C._render_top(b, a, 0.3))
        self.assertIn("foto incompleta", C._render_top(a, {"uptime_us": 61_000_000}, 0.3))

    def test_top_tasks_homonimas_e_foto_truncada(self):
        task = STATS_SNAP_A["tasks"][0]
        a = dict(STATS_SNAP_A, tasks=[dict(task, id=3, rt=500), dict(task, id=5, rt=900)])
        b = dict(STATS_SNAP_B, tasks=[dict(task, id=5, rt=950), dict(task, id=3, rt=600),
                                      dict(task, id=7, rt=25)])
        rows, _ = C._task_rows(a, b)
        self.assertEqual([r["drt"] for r in rows], [50, 100, 25])
        self.assertIn("CPU%     ID", C._render_top(a, b, 0.3))
        rows, _ = C._task_rows(dict(a, trunc=1), b)
        self.assertEqual(rows[2]["drt"], 0)
        short = dict(b, trunc=1, tasks=[], total_rt_us=0)
        out = C._render_top(a, short, 0.3)
        self.assertIn("RAM interna", out)
        self.assertIn("indisponivel", out)
        rows, total = C._task_rows(dict(a, trunc=1, tasks=[], total_rt_us=0), b)
        self.assertEqual(total, 0)
        self.assertTrue(all(r["drt"] == 0 for r in rows))

    def test_top_antigo_pareia_nomes_em_ordem(self):
        task = STATS_SNAP_A["tasks"][0]
        a = dict(STATS_SNAP_A, tasks=[dict(task, rt=90), dict(task, rt=10)])
        b = dict(STATS_SNAP_B, tasks=[dict(task, rt=2), dict(task, rt=22)])
        rows, _ = C._task_rows(a, b)
        self.assertEqual([r["drt"] for r in rows], [0, 12])

    def test_render_top_limite_e_ordenacao(self):
        text = C._render_top(STATS_SNAP_A, STATS_SNAP_B, 0.3, sort="stack", limit=2)
        self.assertNotIn("main", text)  # maior stack: cortada pelo -n 2
        # stack crescente: IDLE0 (890) antes de nova (2048)
        self.assertLess(text.index("IDLE0"), text.index("nova"))

    def test_resumo_loop_parado_sem_app(self):
        # sem foto anterior e sem app: nao renderiza linhas de taxa
        a = dict(STATS_SNAP_A, js={"active": 0, "launch_free": 0, "now_free": 0,
                                  "allocs": 0, "allocs_peak": 0})
        lines = C._summary_lines(a)
        self.assertTrue(any("heap" in ln for ln in lines))
        self.assertFalse(any("app JS" in ln for ln in lines))

    def test_firmware_antigo_recusado_com_mensagem(self):
        link, dev = make_link()
        link.hello()
        # firmware anterior a rodada: responde "opcode desconhecido"
        dev.op_20 = lambda p: dev.reply(KL["STATS"], b"opcode desconhecido", 1)
        err = io.StringIO()
        with redirect_stderr(err), self.assertRaises(SystemExit):
            C._poll_stats(link)
        self.assertIn("firmware antigo", err.getvalue())


class TestMeshPeloCabo(unittest.TestCase):
    """API 40: a matilha pelo cabo (KL_RES_CTL SUB_JOIN/LEAVE/NET) e os
    subops lidos do UsbRes.h (fonte unica, como os KL_*)."""

    def test_subops_do_header(self):
        self.assertEqual(C.SUB["DESCRIBE"], 1)
        self.assertEqual(C.SUB["WRITE"], 7)
        self.assertEqual((C.SUB["JOIN"], C.SUB["LEAVE"], C.SUB["NET"]), (8, 9, 10))

    def test_corpo_do_join(self):
        self.assertEqual(C.mesh_join_body("ab", "12345678"), b"\x02ab\x0812345678")
        with self.assertRaises(C.CelerError):
            C.mesh_join_body("", "12345678")
        with self.assertRaises(C.CelerError):
            C.mesh_join_body("x" * 16, "12345678")
        with self.assertRaises(C.CelerError):
            C.mesh_join_body("ab", "curta")

    def _run(self, link, argv):
        args = C.build_parser().parse_args(argv)
        orig = C.open_link
        C.open_link = lambda a: link
        try:
            out = io.StringIO()
            from contextlib import redirect_stdout
            with redirect_stdout(out):
                args.func(args)
            return out.getvalue()
        finally:
            C.open_link = orig

    def test_join_status_leave(self):
        link, dev = make_link()
        link.hello()
        out = self._run(link, ["mesh", "join", "bancada", "senha-forte-1"])
        self.assertEqual(dev.joined, (b"bancada", b"senha-forte-1"))
        self.assertIn('matilha "bancada"', out)
        self.assertIn("PC aqui = FFAE", out)
        st = json.loads(self._run(link, ["mesh", "--json", "status"]))
        self.assertEqual((st["net"], st["prov"]), ("bancada", 1))
        out = self._run(link, ["mesh", "leave"])
        self.assertIn('rede aberta "celer"', out)

    def test_res_ls_usa_os_subops(self):
        link, dev = make_link()
        link.hello()
        out = self._run(link, ["res", "ls"])
        self.assertIn("Celer-1CAE (1CAE) test api 40", out)

    def test_evento_parse(self):
        ev = C.parse_res_event(b"\x01\xbb\x02\x01W\x00oi")
        self.assertEqual(ev, {"ev": "msg", "from": "BB02", "fromName": "W", "raw": False, "data": b"oi"})
        ev = C.parse_res_event(b"\x02\x03\x03\x02\x1c\xae")
        self.assertEqual((ev["state"], ev["reason"], ev["node"]), ("refused", "busy", "1CAE"))
        self.assertEqual(C.parse_res_event(b"\x03\x01\x02\x01")["data"], b"\x02\x01")
        self.assertIsNone(C.parse_res_event(b""))

    def test_mesh_send_para_o_gateway_e_id(self):
        link, dev = make_link()
        link.hello()
        self._run(link, ["mesh", "send", "gw", "oi"])
        self._run(link, ["mesh", "send", "BB02", "ola"])
        self.assertEqual(dev.sent, [(0x1CAE, b"oi"), (0xBB02, b"ola")])

    def test_mesh_listen_mostra_eventos(self):
        link, dev = make_link()
        link.hello()
        dev.push_event(b"\x01\xbb\x02\x01W\x00oi pc")
        dev.push_event(b"\x01\xbb\x02\x01W\x01cru")
        out = self._run(link, ["mesh", "listen", "1"])
        self.assertIn("W (BB02): oi pc", out)
        self.assertIn("W (BB02) [cru]: cru", out)
        # so o listen pede para entrar como no virtual (o status nao pisca o pc-XXXX)
        self.assertEqual(dev.net_flags, [bytes([C.NET_ENTER])])
        self._run(link, ["mesh", "status"])
        self.assertEqual(dev.net_flags[-1], b"")

    def test_rele_de_outro_no_por_procuracao(self):
        link, dev = make_link()
        link.hello()
        out = self._run(link, ["res", "relay", "-n", "BB02", "rele1", "on"])
        self.assertEqual(dev.opened, (0xBB02, "rele1", '{"off": 1}'))
        self.assertEqual(dev.relay_ops, [b"\x01\x01", b"\x02"])
        self.assertIn("leitura: estado 1", out)
        self.assertEqual(dev.closed, 3)

    def test_recusa_do_dono_vira_erro(self):
        link, dev = make_link()
        link.hello()
        with self.assertRaises(C.CelerError) as cm:
            link.res_open_at(0xBB02, "ocupado")
        self.assertIn("busy", str(cm.exception))

    def test_convite_com_codigo(self):
        link, dev = make_link()
        link.hello()
        out = self._run(link, ["mesh", "invite", "Celer-AB3E", "--codigo", "123456"])
        self.assertEqual((dev.invited, dev.code_used), ("Celer-AB3E", b"123456"))
        self.assertIn("entrou na matilha", out)

    def test_convite_com_bond_dispensa_codigo(self):
        # bancada 2026-10-16: 2o convite entre as mesmas placas (bond do 1o)
        link, dev = make_link()
        link.hello()
        dev.bonded = True
        out = self._run(link, ["mesh", "invite", "Celer-AB3E"])  # sem --codigo: nao pergunta
        self.assertIn("sem codigo", out)
        self.assertFalse(hasattr(dev, "code_used"))

    def test_codigo_errado_vira_erro(self):
        link, dev = make_link()
        link.hello()
        err = io.StringIO()
        with redirect_stderr(err), self.assertRaises(SystemExit):
            self._run(link, ["mesh", "invite", "X", "--codigo", "000000"])

    def test_accept(self):
        link, dev = make_link()
        link.hello()
        self._run(link, ["mesh", "accept"])
        self.assertTrue(dev.accepting)
        self._run(link, ["mesh", "accept", "off"])
        self.assertFalse(dev.accepting)

    def test_snap_por_procuracao_baixa_e_apaga(self):
        link, dev = make_link()
        link.hello()
        fd, saida = tempfile.mkstemp(suffix=".jpg")
        os.close(fd)
        try:
            self._run(link, ["res", "snap", "-n", "5C26", saida, "-q", "20"])
            self.assertEqual(dev.media, (C.SUB["SNAP_AT"], 0x5C26, b"\x14"))
            with open(saida, "rb") as f:
                self.assertEqual(f.read(), b"JPEGouWAV" * 10)
        finally:
            os.unlink(saida)

    def test_wav_vira_pcm16k_mono(self):
        import wave
        fd, path = tempfile.mkstemp(suffix=".wav")
        os.close(fd)
        try:
            with wave.open(path, "wb") as w:
                w.setnchannels(2)
                w.setsampwidth(2)
                w.setframerate(32000)
                w.writeframes(struct.pack("<" + "hh" * 320, *([1000, 3000] * 320)))
            pcm = C.wav_to_pcm16k(path)
            amostras = struct.unpack("<%dh" % (len(pcm) // 2), pcm)
            self.assertEqual(len(amostras), 160)          # 32 kHz -> 16 kHz
            self.assertTrue(all(a == 2000 for a in amostras))  # media do estereo
        finally:
            os.unlink(path)

    def test_wav_8bit_vira_pcm16k(self):
        import wave
        fd, path = tempfile.mkstemp(suffix=".wav")
        os.close(fd)
        try:
            with wave.open(path, "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(1)
                w.setframerate(8000)
                w.writeframes(bytes([128, 255, 128, 0] * 20))
            pcm = C.wav_to_pcm16k(path)
            amostras = struct.unpack("<%dh" % (len(pcm) // 2), pcm)
            self.assertEqual(len(amostras), 160)    # 8 kHz -> 16 kHz dobra
            self.assertEqual(amostras[0], 0)        # 128 (silencio u8) -> 0
            self.assertEqual(max(amostras), 32512)  # 255 -> 127 << 8
            self.assertEqual(min(amostras), -32768)  # 0 -> -128 << 8
        finally:
            os.unlink(path)

    def test_wav_nao_pcm_vira_erro_claro(self):
        import wave
        fd, path = tempfile.mkstemp(suffix=".wav")
        os.close(fd)
        try:
            with wave.open(path, "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(16000)
                w.writeframes(struct.pack("<16h", *([100] * 16)))
            with open(path, "r+b") as f:
                f.seek(20)  # tag do formato no fmt canonico
                f.write(b"\x03\x00")  # IEEE float: o wave do Python recusa
            with self.assertRaises(C.CelerError) as cm:
                C.wav_to_pcm16k(path)
            self.assertIn("WAV invalido", str(cm.exception))
        finally:
            os.unlink(path)

    def test_wav_acima_do_teto_recusa_sem_decodificar(self):
        # header mentiroso: 40 s declarados e NENHUMA amostra no arquivo —
        # a recusa tem que vir do cabecalho (antes do readframes)
        rate, n = 16000, 16000 * 40
        hdr = (b"RIFF" + struct.pack("<I", 36) + b"WAVEfmt " +
               struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16) +
               b"data" + struct.pack("<I", n * 2))
        fd, path = tempfile.mkstemp(suffix=".wav")
        os.close(fd)
        try:
            with open(path, "wb") as f:
                f.write(hdr)
            with self.assertRaises(C.CelerError) as cm:
                C.wav_to_pcm16k(path)
            self.assertIn("40", str(cm.exception))
        finally:
            os.unlink(path)

    def test_snap_q_e_rec_segundos_fora_do_teto(self):
        link, dev = make_link()
        link.hello()
        fd, saida = tempfile.mkstemp(suffix=".jpg")
        os.close(fd)
        try:
            with self.assertRaises(C.CelerError):
                self._run(link, ["res", "snap", "-n", "5C26", saida, "-q", "300"])
            with self.assertRaises(C.CelerError):
                self._run(link, ["res", "rec", "-n", "5C26", "300", saida])
            self.assertFalse(hasattr(dev, "media"))  # nada saiu pelo fio
        finally:
            os.unlink(saida)

    def test_firmware_antigo_orienta_o_shell(self):
        link, dev = make_link()
        link.hello()
        dev.op_21 = lambda p: dev.reply(KL["RES_CTL"], b"recusado", 1)
        err = io.StringIO()
        with redirect_stderr(err), self.assertRaises(SystemExit):
            self._run(link, ["mesh", "status"])
        self.assertIn("shell mesh join", err.getvalue())


# ---------------------------------------------------------------- bridge WiFi
# Celer Debug Bridge: servidor TCP de verdade em 127.0.0.1 fazendo o
# handshake do firmware (banner + AUTH por token) e casando com o FakeDevice
# — valida o NetTransport do celerctl sem hardware.

class SockSerial:
    """FakeSerial conversando por socket: o reply() do device vira sendall."""

    def __init__(self, conn):
        self.conn = conn
        self.dev = None
        self.port = "FAKE_TCP"
        self.baudrate = None  # como o bridge: sem baud
        self.timeout = 3.0
        self.rx = b""

    def write(self, data):
        self.dev.on_bytes(data)
        if self.rx:
            out, self.rx = self.rx, b""
            self.conn.sendall(out)
        return len(data)

    def read(self, n):
        return self.conn.recv(n)

    def reset_input_buffer(self):
        pass

    def close(self):
        try:
            self.conn.close()
        except OSError:
            pass


class FakeBridge(threading.Thread):
    """Espelho do main/USBDevice/DebugBridge.cpp: banner "CELERBRIDGE 1",
    AUTH com 3 tentativas (NO/NO/ERR) e pipe binario para o FakeDevice.
    O 5o campo do banner e a identidade do device (MAC; devid=None emula
    firmware antigo, sem o campo)."""

    TOKEN = "tok12345"
    DEVID = "aabbccddeeff"

    def __init__(self, proto=2, chunk=4096, win=4, devid=DEVID):
        super().__init__(daemon=True)
        self.proto = proto
        self.chunk = chunk
        self.win = win
        self.devid = devid
        self.auth_fails = []
        self.dev = None
        self.srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(2)
        self.srv.settimeout(10.0)
        self.port = self.srv.getsockname()[1]

    def run(self):
        # varias conexoes em sequencia: o pair que renova token tenta 2x e os
        # testes de cache abrem mais de uma sessao
        while True:
            try:
                conn, _ = self.srv.accept()
            except OSError:
                return
            with conn:
                banner = f"CELERBRIDGE 1 test 127.0.0.1 {self.port}"
                if self.devid:
                    banner += f" {self.devid}"
                conn.sendall((banner + "\n").encode())
                if not self._auth(conn):
                    continue
                ser = SockSerial(conn)
                dev = FakeDevice(ser, proto=self.proto, chunk=self.chunk, win=self.win)
                ser.dev = dev
                self.dev = dev
                self._pipe(conn, ser)

    def _auth(self, conn):
        buf = b""
        fails = 0
        deadline = time.monotonic() + 5.0
        conn.settimeout(0.25)
        while time.monotonic() < deadline:
            try:
                data = conn.recv(64)
            except socket.timeout:
                continue
            if not data:
                return False
            buf += data
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                text = line.decode().strip()
                if text == f"AUTH {self.TOKEN}":
                    conn.sendall(b"OK\n")
                    return True
                self.auth_fails.append(text)
                fails += 1
                if fails >= 3:
                    conn.sendall(b"ERR\n")
                    return False
                conn.sendall(b"NO\n")
        return False

    def _pipe(self, conn, ser):
        # frames chegam inteiros no loopback (1 sendall = 1 recv), mas o
        # remontador custa pouco e cobre o caso de o kernel partir mesmo assim
        pending = b""
        first = True
        conn.settimeout(10.0)
        while True:
            try:
                data = conn.recv(65536)
            except OSError:
                return
            if not data:
                return
            pending += data
            while len(pending) >= 4:
                (ln,) = struct.unpack("<H", pending[2:4])
                v2 = (not first) and ser.dev.proto == 2
                total = (8 if v2 else 4) + ln
                if len(pending) < total:
                    break
                frame, pending = pending[:total], pending[total:]
                first = False
                ser.write(frame)


class TestNetBridge(unittest.TestCase):

    def setUp(self):
        # cache de tokens num tmp: nao suja o ~/.config de quem roda o teste
        self.tmp = tempfile.mkdtemp()
        self.old_xdg = os.environ.get("XDG_CONFIG_HOME")
        os.environ["XDG_CONFIG_HOME"] = self.tmp
        self.old_env_tok = os.environ.get("CELEROS_BRIDGE_TOKEN")
        os.environ.pop("CELEROS_BRIDGE_TOKEN", None)

    def tearDown(self):
        if self.old_xdg is None:
            os.environ.pop("XDG_CONFIG_HOME", None)
        else:
            os.environ["XDG_CONFIG_HOME"] = self.old_xdg
        if self.old_env_tok is not None:
            os.environ["CELEROS_BRIDGE_TOKEN"] = self.old_env_tok

    def start(self, **kw):
        br = FakeBridge(**kw)
        br.start()
        return br

    def test_endereco(self):
        self.assertTrue(C.is_net_addr("192.168.0.10"))
        self.assertTrue(C.is_net_addr("10.0.0.2:5555"))
        self.assertFalse(C.is_net_addr("/dev/ttyUSB0"))
        self.assertFalse(C.is_net_addr("K303AE"))  # serial-prefixo do S3
        self.assertEqual(C.split_net_addr("192.168.0.10"), ("192.168.0.10", 5555))
        self.assertEqual(C.normalize_net_addr("192.168.0.10"), "192.168.0.10:5555")

    def test_token_cache(self):
        addr = "192.168.0.10:5555"
        C.save_token(addr, "cache123")
        self.assertEqual(C.load_token_cache().get(addr), "cache123")
        self.assertEqual(C.net_token(addr, prompt=False), "cache123")
        os.environ["CELEROS_BRIDGE_TOKEN"] = "env123"
        self.assertEqual(C.net_token(addr, prompt=False), "env123")  # env vence
        os.environ.pop("CELEROS_BRIDGE_TOKEN", None)
        with self.assertRaises(C.CelerError):
            C.net_token("10.9.9.9:5555", prompt=False)  # sem cache, sem prompt

    def test_auth_e_hello_proto2(self):
        br = self.start()
        link = C.HostLink(f"127.0.0.1:{br.port}", token=FakeBridge.TOKEN)
        try:
            ident = link.hello()
            self.assertIn("proto 2", ident)
            self.assertIn("win 4", ident)
        finally:
            link.close()

    def test_token_errado_recusado(self):
        br = self.start()
        with self.assertRaises(C.CelerError) as ctx:
            C.HostLink(f"127.0.0.1:{br.port}", token="token-errado")
        self.assertIn("auth", str(ctx.exception))
        self.assertEqual(br.auth_fails, ["AUTH token-errado"])

    def test_banner_de_outro_servico(self):
        srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        srv.bind(("127.0.0.1", 0))
        srv.listen(1)
        srv.settimeout(5.0)
        port = srv.getsockname()[1]

        def say_hi():
            conn, _ = srv.accept()
            conn.sendall(b"SSH-2.0-OpenSSH\r\n")
            conn.close()

        threading.Thread(target=say_hi, daemon=True).start()
        with self.assertRaises(C.CelerError):
            C.HostLink(f"127.0.0.1:{port}", token="x")

    # ---- identidade no banner (id do device; ver DebugBridge.cpp macId) ----

    def test_parse_do_id(self):
        self.assertEqual(C.banner_devid("CELERBRIDGE 1 b 10.0.0.5 5555 aabbccddeeff"),
                         "aabbccddeeff")
        self.assertIsNone(C.banner_devid("CELERBRIDGE 1 b 10.0.0.5 5555"))  # fw antigo
        self.assertEqual(C.probe_devid("CELEROS 1.8.2|b|api 36|proto 2|tcp 5555|id AA1122334455"),
                         "aa1122334455")
        self.assertIsNone(C.probe_devid("CELEROS 1.8.2|b|api 36|proto 2|tcp 5555"))

    def test_fw_antigo_sem_id_continua_pelo_token_do_endereco(self):
        br = self.start(devid=None)
        addr = f"127.0.0.1:{br.port}"
        C.save_token(addr, FakeBridge.TOKEN)
        link = C.HostLink(addr)  # sem --token: so existe a chave do endereco
        try:
            self.assertIn("proto 2", link.hello())
        finally:
            link.close()

    def test_ip_mudou_autentica_pela_identidade_e_rekey(self):
        # device pareado no endereco antigo; DHCP mudou o IP (porta nova aqui)
        C.save_token("192.168.0.99:5555", FakeBridge.TOKEN, FakeBridge.DEVID)
        br = self.start()
        addr = f"127.0.0.1:{br.port}"
        link = C.HostLink(addr, prompt=False)  # cache do endereco novo: vazio
        try:
            self.assertIn("proto 2", link.hello())
        finally:
            link.close()
        cache = C.load_token_cache()
        self.assertEqual(cache.get(addr), FakeBridge.TOKEN)        # re-key
        self.assertEqual(cache.get("id:" + FakeBridge.DEVID), FakeBridge.TOKEN)

    def test_token_do_endereco_errado_cai_no_da_identidade(self):
        br = self.start()
        addr = f"127.0.0.1:{br.port}"
        C.save_token(addr, "digitado-trocado")                     # o typo da bancada
        C.save_token("id:" + FakeBridge.DEVID, FakeBridge.TOKEN)   # e a cura
        link = C.HostLink(addr)
        try:
            self.assertIn("proto 2", link.hello())
        finally:
            link.close()
        self.assertEqual(br.auth_fails, ["AUTH digitado-trocado"])  # 1 falha, 2a valendo
        self.assertEqual(C.load_token_cache().get(addr), FakeBridge.TOKEN)

    def test_token_rotacionado_no_device_orienta_o_pair(self):
        # "bridge reset" no device: o cache inteiro (endereco e identidade)
        # ficou velho — a mensagem tem que apontar para o pair
        br = self.start()
        addr = f"127.0.0.1:{br.port}"
        C.save_token(addr, "velho", FakeBridge.DEVID)
        with self.assertRaises(C.CelerError) as ctx:
            C.HostLink(addr)
        self.assertIn("celerctl pair", str(ctx.exception))
        self.assertEqual(br.auth_fails, ["AUTH velho"])

    def test_push_e_pull_por_tcp(self):
        br = self.start()
        link = C.HostLink(f"127.0.0.1:{br.port}", token=FakeBridge.TOKEN)
        try:
            link.hello()
            payload = os.urandom(9000)  # ~2 chunks com janela 4
            src = tmpfile(payload)
            link.write_file(src, "/local/arquivo.bin", progress=False)
            self.assertEqual(br.dev.files["/local/arquivo.bin"], payload)
            dest = os.path.join(self.tmp, "volta.bin")
            link.read_file("/local/arquivo.bin", dest, progress=False)
            with open(dest, "rb") as f:
                self.assertEqual(f.read(), payload)
        finally:
            link.close()

    def test_sem_token_nao_pergunta_em_probe(self):
        br = self.start()
        # probe (devices): prompt=False -> falha limpa, sem travar no input()
        self.assertIsNone(C.probe(f"127.0.0.1:{br.port}", fast=True))


class TestAppsDeps(unittest.TestCase):
    """apps deps: o plano de GC do cache /local/modules e a listagem E2E
    contra o FakeDevice (LS/STAT/READ/DELETE)."""

    def test_poda_so_raizes(self):
        # dir obsoleto sai inteiro: filhos nao viram tentativa (nem "falha")
        remote = {"velho": True, "velho/a.png": False, "velho/sub": True,
                  "velho/sub/b.png": False, "lixo.js": False, "assets": True}
        stale = ["velho", "velho/a.png", "velho/sub", "velho/sub/b.png", "lixo.js"]
        self.assertEqual(C._poda_raizes(stale, remote), ["lixo.js", "velho"])
        # prefixo de nome nao e filho: "velhona" nao cai junto com "velho"
        remote2 = {"velho": True, "velhona.js": False}
        self.assertEqual(C._poda_raizes(["velho", "velhona.js"], remote2), ["velho", "velhona.js"])

    def test_deps_local_do_sdk(self):
        # --deps-local: tools/sdk/engine entra no indice com a versao do modulo
        # (forma objeto `version: 'x'` OU atribuicao `E.version = 'x'` do shim)
        loc = C._local_sdk_deps()
        eng_dir = Path(C.__file__).resolve().parent / "sdk" / "engine"
        eng = (eng_dir / "celeros.engine.js").read_text()
        ver = re.search(r"version\s*[:=]\s*'([0-9.]+)'", eng).group(1)
        self.assertIn(ver, loc["celeros.engine"])
        self.assertTrue(loc["celeros.engine"][ver]["_local"].endswith("celeros.engine.js"))
        # familia CelerGame: as arestas do index.json viajam no indice local
        # (o resolve do install instala as transitivas junto). O esperado vem
        # do PROPRIO index.json: range fixo aqui ja driftou uma vez (engine
        # passou a exigir ^1.6.0 e o teste ficou no ^1.0.0).
        edges = json.loads((eng_dir / "index.json").read_text())
        self.assertEqual(loc["celeros.engine"][ver]["deps"].get("celeros.game"),
                         edges["celeros.engine"]["deps"]["celeros.game"])
        fxv = re.search(r"version\s*[:=]\s*'([0-9.]+)'",
                        (eng_dir / "celeros.game.fx.js").read_text()).group(1)
        self.assertEqual(loc["celeros.game.fx"][fxv]["deps"],
                         {"celeros.game": edges["celeros.game.fx"]["deps"]["celeros.game"]})
        self.assertIn("celeros.game", loc)
        # local mais novo vence o hub na mesma resolucao; mais velho nao
        # (indice com a familia INTEIRA do SDK local: o resolve segue as
        # arestas do engine e acha celeros.game* no indice)
        import celerhub
        idx = {"celeros.engine": {"1.0.0": {"url": "x", "deps": {}}}}
        for name, vers in loc.items():
            for v, m in vers.items():
                idx.setdefault(name, {}).setdefault(v, m)
        self.assertEqual(celerhub.resolve_dep_ranges({"celeros.engine": "^1.0.0"}, idx)["celeros.engine"], ver)
        # e o fecho transitivo do engine traz a familia junto (a versao e a
        # do proprio modulo do repo — nao fixar na mao: o bump da engine
        # quebra a expectativa chumbada)
        game = (Path(C.__file__).resolve().parent / "sdk" / "engine" / "celeros.game.js").read_text()
        gver = re.search(r"version\s*[:=]\s*'([0-9.]+)'", game).group(1)
        self.assertEqual(celerhub.resolve_dep_ranges({"celeros.engine": "^1.0.0"}, idx)["celeros.game"], gver)
        idx["celeros.engine"]["1.99.0"] = {"url": "y", "deps": {}}
        self.assertEqual(celerhub.resolve_dep_ranges({"celeros.engine": "^1.0.0"}, idx)["celeros.engine"], "1.99.0")

    def test_push_dep_pula_modulo_ja_no_cache(self):
        # cache versionado: modulo identico ja no device nao e reescrito
        # (so a releitura com crc32); ausente/diferente escreve e confere
        import tempfile as _tf
        with _tf.TemporaryDirectory() as td:
            src = Path(td) / "m.js"
            src.write_text("var a = 1;\n")

            class Lk:
                def __init__(self, tem):
                    self.tem, self.escritas, self.confs = tem, [], 0
                def simple(self, *a):
                    pass
                def write_file(self, l, r):
                    self.escritas.append(r)
                    self.tem = True
                def verify_file(self, l, r):
                    self.confs += 1
                    if not self.tem:
                        raise C.CelerError("ausente")
            for tem, esc in ((True, 0), (False, 1)):
                lk = Lk(tem)
                C._push_dep_module(lk, "m", "1.0.0", {"_local": str(src)})
                self.assertEqual(len(lk.escritas), esc)
                self.assertEqual(lk.confs, 1 + esc)

    def test_gc_plan_puro(self):
        modules = {"celeros.engine": {"1.2.1": 32000, "1.2.2": 32000},
                   "celeros.physics": {"1.4.0": 15000}}
        refs = {"Meu Jogo": {"celeros.engine": "1.2.1"},
                "Fisica": {"celeros.physics": "1.4.0", "celeros.engine": "9.9.9"}}
        orfas, ausentes, em_uso = C._gc_plan(modules, refs)
        # 1.2.2 nao tem dono; 9.9.9 nao esta no cache
        self.assertEqual(orfas, [("celeros.engine", "1.2.2")])
        self.assertEqual(ausentes, [("Fisica", "celeros.engine", "9.9.9")])
        self.assertEqual(em_uso, [("celeros.engine", "1.2.1"), ("celeros.physics", "1.4.0")])
        # sem orfas e sem ausentes: so o em_uso
        o2, a2, u2 = C._gc_plan({"m": {"1": 5}}, {"App": {"m": "1"}})
        self.assertEqual((o2, a2, u2), ([], [], [("m", "1")]))
        # app sem deps.json (refs vazio): tudo orfao
        o3, _, _ = C._gc_plan({"m": {"1": 5}}, {})
        self.assertEqual(o3, [("m", "1")])

    def _populate(self, dev):
        dev.dirs["/local/modules"] = ["celeros.engine"]
        dev.dirs["/local/modules/celeros.engine"] = ["1.2.1", "1.2.2"]
        dev.dirs["/local/apps"] = ["Meu Jogo"]
        js = b"var E = { version: 'x' };"
        dev.files["/local/modules/celeros.engine/1.2.1/celeros.engine.js"] = js
        dev.files["/local/modules/celeros.engine/1.2.2/celeros.engine.js"] = js
        dev.files["/local/apps/Meu Jogo/deps.json"] = b'{"celeros.engine": "1.2.1"}'

    def test_apps_deps_lista_uso_e_orfa(self):
        from types import SimpleNamespace
        import contextlib
        link, dev = make_link()
        link.hello()
        self._populate(dev)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            C._apps_deps(link, SimpleNamespace(gc=False, yes=False))
        texto = out.getvalue()
        self.assertIn("em uso: Meu Jogo", texto)
        self.assertIn("1.2.2", texto)
        self.assertIn("ORFA", texto)
        self.assertIn("--gc --yes", texto)

    def test_apps_deps_gc_remove_so_a_orfa(self):
        from types import SimpleNamespace
        import contextlib
        link, dev = make_link()
        link.hello()
        self._populate(dev)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            C._apps_deps(link, SimpleNamespace(gc=True, yes=True))
        self.assertIn("removida: celeros.engine 1.2.2", texto := out.getvalue())
        self.assertIn("/local/modules/celeros.engine/1.2.1/celeros.engine.js", dev.files)
        self.assertNotIn("/local/modules/celeros.engine/1.2.2/celeros.engine.js", dev.files)
        # a pasta do nome segue (ainda tem a 1.2.1 em uso)
        self.assertIn("/local/modules/celeros.engine", dev.dirs)

    def test_apps_deps_gc_sem_yes_recusa(self):
        from types import SimpleNamespace
        import contextlib
        link, dev = make_link()
        link.hello()
        self._populate(dev)
        err = io.StringIO()
        with redirect_stderr(err), contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaises(SystemExit):
                C._apps_deps(link, SimpleNamespace(gc=True, yes=False))
        self.assertIn("--yes", err.getvalue())
        # nada foi apagado
        self.assertIn("/local/modules/celeros.engine/1.2.2/celeros.engine.js", dev.files)

    def test_apps_deps_gc_falha_numa_nao_aborta_o_resto(self):
        # best-effort por orfa (mesmo contrato da poda do install): o device
        # recusar UM delete nao pode matar o gc na metade — as seguintes
        # ficam sem tentativa e o comando morre sem resumo
        from types import SimpleNamespace
        import contextlib
        link, dev = make_link()
        link.hello()
        js = b"var M = {};"
        dev.dirs["/local/modules"] = ["celeros.a", "celeros.b"]
        dev.dirs["/local/modules/celeros.a"] = ["1.0.0"]
        dev.dirs["/local/modules/celeros.b"] = ["1.0.0"]
        dev.dirs["/local/apps"] = []
        dev.files["/local/modules/celeros.a/1.0.0/celeros.a.js"] = js
        dev.files["/local/modules/celeros.b/1.0.0/celeros.b.js"] = js
        dev.fail_delete = {"/local/modules/celeros.a/1.0.0"}
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            C._apps_deps(link, SimpleNamespace(gc=True, yes=True))
        texto = out.getvalue()
        self.assertIn("removida: celeros.b 1.0.0", texto)  # a falha nao travou o loop
        self.assertIn("falharam: celeros.a 1.0.0", texto)
        self.assertIn("/local/modules/celeros.a/1.0.0/celeros.a.js", dev.files)
        self.assertNotIn("/local/modules/celeros.b/1.0.0/celeros.b.js", dev.files)


class TestV2Phys(unittest.TestCase):
    """tap --v: coordenada virtual do app (240x320) -> fisica do vidro —
    a conta que era feita de cabeca em toda placa da bancada."""

    def test_480x480(self):
        self.assertEqual(C._v2phys(120, 292, 480, 480), (240, 438))

    def test_320x240_cyd(self):
        self.assertEqual(C._v2phys(120, 160, 320, 240), (160, 120))

    def test_quinas_e_inteiro(self):
        self.assertEqual(C._v2phys(0, 0, 480, 480), (0, 0))
        self.assertEqual(C._v2phys(240, 320, 480, 480), (480, 480))
        x, y = C._v2phys(113, 199, 480, 480)
        self.assertIsInstance(x, int)
        self.assertIsInstance(y, int)


class TestAppsStore(unittest.TestCase):
    """`apps store PKG`: o caminho da loja sem UI — catalogo -> arquivos ->
    lint/push/deps — contra um hub HTTP local e o FakeDevice."""

    def setUp(self):
        main = b"var app = 1;\n"
        lib = b"var lib = 2;\n"
        dep = b"var E = { version: '9.9.9' };\nmodule.exports = E;\n"
        icon = b"\x89PNG-fake\x00"
        appjson = {
            "name": "Demo", "packageName": "celeros.demo", "version": "1.0.0",
            "api": 33, "deps": {"celeros.engine": "^9.9.0"},
            # igual ao app.json que o HUB serve de verdade: os campos
            # computados viajam junto (o install tem que tirar antes de
            # gravar, senao o device fica com um app.json que o
            # celerhub.validate recusa para sempre)
            "files": {"lib.js": {"size": len(lib),
                                 "md5": hashlib.md5(lib).hexdigest()}},
            "md5": hashlib.md5(main).hexdigest(), "size": len(main),
            "published_at": "2026-10-01T00:00:00", "publisher": "t",
            "zip": "/store/apps/celeros.demo/app.zip",
        }
        rota = {
            "/store/all.json": json.dumps({"apps": {
                "celeros.demo": {
                    "name": "Demo!", "version": "1.0.0", "api": 33,
                    "size": len(main),
                    "meta": "/store/apps/celeros.demo/app.json",
                    "app": "/store/apps/celeros.demo/main.js",
                    "md5": hashlib.md5(main).hexdigest(),
                    "icon": "/store/apps/celeros.demo/icon.png",
                    "files": {"lib.js": {"size": len(lib),
                                          "md5": hashlib.md5(lib).hexdigest()}},
                }}}).encode(),
            "/store/apps/celeros.demo/app.json": json.dumps(appjson).encode(),
            "/store/apps/celeros.demo/main.js": main,
            "/store/apps/celeros.demo/lib.js": lib,
            "/store/apps/celeros.demo/icon.png": icon,
        }
        # catalogo "com token": o mesmo + um app privado (o hub so o inclui
        # quando a credencial do tenant vai junto)
        priv_main = b"var priv = 1;\n"
        cat_pub = json.loads(rota["/store/all.json"])
        cat_priv = {"apps": dict(cat_pub["apps"])}
        cat_priv["apps"]["celeros.privado"] = {
            "name": "Privado", "version": "1.0.0", "api": 33,
            "size": len(priv_main),
            "meta": "/store/apps/celeros.privado/app.json",
            "app": "/store/apps/celeros.privado/main.js"}
        rota["/store/all.privado.json"] = json.dumps(cat_priv).encode()
        rota["/store/apps/celeros.privado/app.json"] = json.dumps({
            "name": "Privado", "packageName": "celeros.privado",
            "version": "1.0.0", "api": 33}).encode()
        rota["/store/apps/celeros.privado/main.js"] = priv_main
        rota["_pedidos"] = []
        self.priv_main = priv_main
        dep_base = "http://127.0.0.1:%d" % 0  # remontado abaixo com a porta
        dep_entry = {"9.9.9": {"size": len(dep), "md5": hashlib.md5(dep).hexdigest(),
                               "url": "PENDING"}}
        rota["/store/deps.json"] = json.dumps({"deps": {"celeros.engine": dep_entry}}).encode()
        self.rota = rota
        self.main, self.lib, self.dep, self.icon = main, lib, dep, icon

        from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

        rota_ref = self.rota

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):  # noqa: N802
                # o token vai na query (como a loja do device): separa antes
                # de resolver o path e guarda o pedido para as assercoes
                caminho, _, query = self.path.partition("?")
                rota_ref["_pedidos"].append(self.path)
                if caminho.startswith("/dep/celeros.engine.js"):
                    corpo = rota_ref["/dep/celeros.engine.js"]
                elif caminho == "/store/all.json" and "token=segredo" in query:
                    corpo = rota_ref["/store/all.privado.json"]
                else:
                    corpo = rota_ref.get(caminho)
                if corpo is None:
                    self.send_response(404)
                    self.end_headers()
                    return
                self.send_response(200)
                self.send_header("Content-Length", str(len(corpo)))
                self.end_headers()
                self.wfile.write(corpo)

            def log_message(self, *a):  # silencia o stderr do servidor
                pass

        self.httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        porta = self.httpd.server_address[1]
        rota["/store/deps.json"] = json.dumps({"deps": {"celeros.engine": {
            "9.9.9": {"size": len(dep), "md5": hashlib.md5(dep).hexdigest(),
                      "url": f"http://127.0.0.1:{porta}/dep/celeros.engine.js"}}}}).encode()
        rota["/dep/celeros.engine.js"] = dep
        self.thread = threading.Thread(target=self.httpd.serve_forever, daemon=True)
        self.thread.start()
        self.addCleanup(self.httpd.shutdown)
        self.env = {"CELER_HUB": f"http://127.0.0.1:{porta}"}

    def test_instala_pacote_e_deps_do_hub(self):
        from types import SimpleNamespace
        import contextlib
        link, dev = make_link()
        link.hello()
        args = SimpleNamespace(pkg="celeros.demo", sd=False, pula_lint=True,
                               pula_verify=False, run=False, deps_local=False,
                               hub=None)
        out = io.StringIO()
        saved = {k: os.environ.get(k) for k in self.env}
        os.environ.update(self.env)
        try:
            with contextlib.redirect_stdout(out):
                C._apps_store(link, args)
        finally:
            for k, v in saved.items():
                if v is None:
                    os.environ.pop(k, None)
                else:
                    os.environ[k] = v
        texto = out.getvalue()
        # pacote inteiro na pasta saneada ("Demo!" -> "Demo")
        for rel, corpo in [("app.json", None), ("main.js", self.main),
                           ("lib.js", self.lib), ("icon.png", self.icon)]:
            self.assertIn(f"/local/apps/Demo/{rel}", dev.files)
        self.assertEqual(dev.files["/local/apps/Demo/main.js"], self.main)
        self.assertEqual(dev.files["/local/apps/Demo/lib.js"], self.lib)
        # app.json do device sem os campos COMPUTADOS do hub (files/md5/size/
        # published_at/publisher/zip): `files` ficava para tras e o app.json
        # instalado era recusado por qualquer celerhub validate depois
        meta_inst = json.loads(dev.files["/local/apps/Demo/app.json"])
        for computado in ("files", "md5", "size", "published_at", "publisher", "zip"):
            self.assertNotIn(computado, meta_inst)
        self.assertEqual(meta_inst["packageName"], "celeros.demo")
        # deps: modulo no cache publico + deps.json apontando a versao
        self.assertIn("/local/modules/celeros.engine/9.9.9/celeros.engine.js", dev.files)
        self.assertEqual(json.loads(dev.files["/local/apps/Demo/deps.json"]),
                         {"celeros.engine": "9.9.9"})
        # rescan no fim (o launcher re-le a pasta)
        self.assertIn("rescan", dev.execs)
        self.assertIn("instalado: /local/apps/Demo", texto)
        # deps.json e do installer: nao pode aparecer na poda (o install
        # imprimia "poda: 1 obsoleto (deps.json)" em TODA instalacao)
        self.assertEqual([l for l in texto.splitlines() if "poda" in l], [])

    def test_pacote_desconhecido_morre_com_catalogo(self):
        from types import SimpleNamespace
        import contextlib
        link, dev = make_link()
        link.hello()
        args = SimpleNamespace(pkg="celeros.naoexiste", sd=False, pula_lint=True,
                               pula_verify=False, run=False, deps_local=False,
                               hub=None)
        saved = os.environ.get("CELER_HUB")
        os.environ.update(self.env)
        try:
            err = io.StringIO()
            with redirect_stderr(err), contextlib.redirect_stdout(io.StringIO()):
                with self.assertRaises(SystemExit):
                    C._apps_store(link, args)
        finally:
            if saved is None:
                os.environ.pop("CELER_HUB", None)
            else:
                os.environ["CELER_HUB"] = saved
        self.assertIn("celeros.demo", err.getvalue())  # dica do catalogo

    def _instala_privado(self, link, dev, **extra):
        """Roda _apps_store para o app PRIVADO do catalogo fake (ele so
        aparece entre os apps quando o token vai junto)."""
        from types import SimpleNamespace
        import contextlib
        link.hello()
        args = SimpleNamespace(pkg="celeros.privado", sd=False, pula_lint=True,
                               pula_verify=False, run=False, deps_local=False,
                               hub=None, hub_token=None)
        for k, v in extra.items():
            setattr(args, k, v)
        out, err = io.StringIO(), io.StringIO()
        os.environ.update(self.env)
        os.environ.pop("CELER_HUB_TOKEN", None)
        try:
            with contextlib.redirect_stdout(out), redirect_stderr(err):
                try:
                    C._apps_store(link, args)
                except SystemExit:
                    pass
        finally:
            pass
        return out.getvalue(), err.getvalue()

    def test_app_privado_com_hub_token(self):
        link, dev = make_link()
        _, err = self._instala_privado(link, dev, hub_token="segredo")
        self.assertEqual(err, "")
        self.assertEqual(dev.files["/local/apps/Privado/main.js"], self.priv_main)
        self.assertTrue(any("token=segredo" in p for p in self.rota["_pedidos"]),
                        self.rota["_pedidos"][:5])

    def test_app_privado_com_token_do_device(self):
        link, dev = make_link()
        dev.files["/local/hub_token.txt"] = b"segredo\n"
        _, err = self._instala_privado(link, dev)
        self.assertEqual(err, "")
        self.assertEqual(dev.files["/local/apps/Privado/main.js"], self.priv_main)

    def test_app_privado_sem_token_ensina_o_caminho(self):
        link, dev = make_link()
        _, err = self._instala_privado(link, dev)
        self.assertIn("nao esta no hub", err)
        self.assertIn("--hub-token", err)
        self.assertNotIn("/local/apps/Privado/main.js", dev.files)


class TestInstallAtomico(unittest.TestCase):
    """app.json e o ULTIMO arquivo do install: um push perdido no meio nao
    pode deixar o device anunciando a versao nova com o modulo velho — foi
    o que aconteceu num totem de bancada (app.json novo no disco e
    celeros.usb 1.0.0, o bug que a versao nova corrigia)."""

    def _app(self):
        src = Path(tempfile.mkdtemp()) / "App"
        src.mkdir()
        (src / "app.json").write_text(json.dumps({
            "name": "App", "packageName": "celeros.app", "version": "2.0.0",
            "api": 30}), encoding="utf-8")
        (src / "main.js").write_text("var a = 1;\n", encoding="utf-8")
        (src / "lib.js").write_text("var b = 2;\n", encoding="utf-8")
        return src

    def test_install_sd_exportado_em_native(self):
        link, dev = make_link()
        link.hello()
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "native" / "App"
            src.mkdir(parents=True)
            (src / "app.json").write_text('{"name":"App","api":70}', encoding="utf-8")
            (src / "main.clrn").write_bytes(b"CLRN")
            for folder in ("native", ".dev", "_dev"):
                (src / folder).mkdir()
                (src / folder / "extra.bin").write_bytes(b"ignorar")
            base = "/sd/apps/App/"
            dev.files[base + "main.clrn"] = b"anterior"
            _, err, code = run_cli(["apps", "install", str(src), "--sd", "--pula-lint"], link)
            self.assertEqual(code, 0, err)
            self.assertEqual(set(C._snapshot(src)), {"app.json", "main.clrn"})
            self.assertEqual({k[len(base):] for k in dev.files if k.startswith(base)},
                             {"app.json", "main.clrn"})
            self.assertEqual(dev.files[base + "main.clrn"], b"CLRN")

    def test_sd_check_rele_e_limpa(self):
        for proto in (1, 2):
            link, dev = make_link(proto=proto, chunk=512)
            link.hello()
            dev.files["/sd/campanha.json"] = b"salvo"
            before = dict(dev.files)
            out, err, code = run_cli(["sd-check"], link)
            self.assertEqual(code, 0, err)
            self.assertIn("8209 bytes", out)
            self.assertEqual(dev.files, before)

    def test_sd_check_falha_limpa_apenas_o_teste(self):
        link, dev = make_link()
        link.hello()
        old = link.write_file
        def corrupt(local, remote, progress=True):
            old(local, remote, progress=False)
            dev.files[remote] = b"!" * len(dev.files[remote])
        link.write_file = corrupt
        before = dict(dev.files)
        _, err, code = run_cli(["sd-check"], link)
        self.assertEqual(code, 1)
        self.assertIn("CRC32", err)
        self.assertEqual(dev.files, before)

    def test_sd_check_nao_confirma_se_a_limpeza_falhar(self):
        link, dev = make_link()
        link.hello()
        link.delete = Mock()
        out, err, code = run_cli(["sd-check"], link)
        self.assertEqual(code, 1)
        self.assertNotIn("SD OK", out)
        self.assertIn("/sd/ctl-", err)
        link.delete.assert_called_once()

    def test_sd_erros_na_preparacao_preservam_todo_o_app(self):
        for mode in ("crc", "ack", "leitura"):
            with self.subTest(mode=mode):
                link, dev = make_link()
                link.hello()
                src = self._app()
                for f in src.iterdir():
                    dev.files["/sd/apps/App/" + f.name] = b"anterior"
                before = dict(dev.files)
                old = link.write_file
                def fail(local, remote, progress=True):
                    old(local, remote, progress=False)
                    if Path(local).name == "main.js":
                        if mode == "ack":
                            raise C.CelerError("sem ACK")
                        dev.files[remote] = b"!" * len(dev.files[remote])
                link.write_file = fail
                if mode == "leitura":
                    link.verify_file = Mock(side_effect=C.CelerError("ponte caiu"))
                    link.write_file = Mock(side_effect=AssertionError("gravou apos falha"))
                _, err, code = run_cli(["apps","install",str(src),"--sd","--pula-lint","--run"], link)
                self.assertEqual(code, 1)
                self.assertIn("sd-check", err)
                self.assertEqual(dev.files, before)
                self.assertNotIn("rescan", dev.execs)

    def test_sd_retoma_apos_erro_na_segunda_troca(self):
        link, dev = make_link()
        link.hello()
        src = self._app()
        base = "/sd/apps/App/"
        for f in src.iterdir():
            dev.files[base + f.name] = b"anterior"
        rename = dev.op_0b
        def fail(payload):
            if payload.split(b"\0")[1] == b"/sd/apps/App/main.js":
                dev.reply(KL["RENAME"], b"erro de disco", 1)
            else:
                rename(payload)
        dev.op_0b = fail
        args = ["apps", "install", str(src), "--sd", "--pula-lint"]
        _, err, code = run_cli(args, link)
        self.assertEqual(code, 1, err)
        self.assertEqual(dev.files[base + "lib.js"], (src / "lib.js").read_bytes())
        self.assertEqual(dev.files[base + "main.js"], b"anterior")
        self.assertEqual(dev.files[base + "app.json"], b"anterior")
        self.assertFalse(any(k.startswith("/sd/ctl-") for k in dev.files))
        dev.op_0b = rename
        out, err, code = run_cli(args, link)
        self.assertEqual(code, 0, err)
        self.assertIn("1 identicos, 2 para atualizar", out)
        for f in src.iterdir():
            self.assertEqual(dev.files[base + f.name], f.read_bytes())

    def test_sd_retoma_sem_regravar_os_identicos(self):
        link, dev = make_link()
        link.hello()
        src = self._app()
        dev.files["/sd/apps/App/lib.js"] = (src/"lib.js").read_bytes()
        dev.files["/sd/apps/App/main.js"] = b"anterior"
        order = []
        rename = dev.op_0b
        def record(payload):
            order.append(payload.split(b"\0")[1])
            rename(payload)
        dev.op_0b = record
        out, err, code = run_cli(["apps","install",str(src),"--sd","--pula-lint"], link)
        self.assertEqual(code, 0, err)
        self.assertEqual(order, [b"/sd/apps/App/main.js", b"/sd/apps/App/app.json"])
        for f in src.iterdir():
            self.assertEqual(dev.files["/sd/apps/App/" + f.name], f.read_bytes())
        self.assertIn("3 verificados", out)

    def test_app_json_e_o_ultimo_arquivo(self):
        link, dev = make_link()
        link.hello()
        out, err, code = run_cli(
            ["apps", "install", str(self._app()), "--pula-lint"], link)
        self.assertEqual(code, 0, err)
        ordem = [p for p in dev.files if p.startswith("/local/apps/App/")]
        self.assertEqual(ordem[-1], "/local/apps/App/app.json")

    def test_app_sem_deps_remove_deps_json_antigo(self):
        # app que deixou de usar deps: o deps.json da versao anterior
        # apontaria para modulos que podem nao existir mais
        link, dev = make_link()
        link.hello()
        dev.dirs["/local/apps/App"] = []
        dev.files["/local/apps/App/deps.json"] = b'{"celeros.engine": "1.0.0"}'
        out, err, code = run_cli(
            ["apps", "install", str(self._app()), "--pula-lint"], link)
        self.assertEqual(code, 0, err)
        self.assertNotIn("/local/apps/App/deps.json", dev.files)
        self.assertIn("deps.json antigo removido", out)

    def test_falha_no_meio_nao_grava_app_json(self):
        link, dev = make_link()
        link.hello()
        src = self._app()
        original = link.write_file

        def write_falho(local_path, remote_path, progress=True):
            if remote_path.endswith("/main.js"):
                raise C.CelerError("sem ACK do device")
            return original(local_path, remote_path, progress=progress)

        link.write_file = write_falho
        out, err, code = run_cli(
            ["apps", "install", str(src), "--pula-lint"], link)
        self.assertEqual(code, 1)
        self.assertNotIn("/local/apps/App/app.json", dev.files)
        self.assertIn("app.json e gravado por ultimo", err)
        self.assertIn('shell "exit"', err)


# --------------------------------------------------- push-dep / deps-status
# Comandos novos do cache de deps (Round 4): resolucao de versao do
# push-dep, vereditos do deps-status e a forma CANONICA (o enxuto do
# jsstrip — o mesmo bytes que o publish-dep sobe e o install grava) que os
# dois comandos compartilham entre si e com o caminho normal do hub.

class TestPushDep(unittest.TestCase):
    """apps push-dep: versao do cache resolvida, push verificado por releitura."""

    ENGINE = Path(C.__file__).resolve().parent / "sdk" / "engine"

    def setUp(self):
        # forma canonica sem depender do node: o cru do repo (a variacao com
        # o jsstrip real tem teste proprio em TestEngineCanonical)
        self._canon = C._engine_deploy_bytes
        C._engine_deploy_bytes = lambda p: Path(p).read_bytes()

    def tearDown(self):
        C._engine_deploy_bytes = self._canon

    def _link(self, versoes, conteudo=b"velho"):
        link, dev = make_link()
        link.hello()
        dev.dirs["/local/modules/celeros.game"] = list(versoes)
        for v in versoes:
            dev.files[f"/local/modules/celeros.game/{v}/celeros.game.js"] = conteudo
        return link, dev

    def _run(self, link, name="celeros.game", ver=None):
        from types import SimpleNamespace
        import contextlib
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            C._apps_push_dep(link, SimpleNamespace(name=name, ver=ver))
        return out.getvalue()

    def _die(self, link, **kw):
        import contextlib
        err = io.StringIO()
        with redirect_stderr(err), contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaises(SystemExit):
                self._run(link, **kw)
        return err.getvalue()

    def test_versao_unica_automatica(self):
        link, dev = self._link(["1.0.0"])
        texto = self._run(link)
        cru = (self.ENGINE / "celeros.game.js").read_bytes()
        self.assertEqual(dev.files["/local/modules/celeros.game/1.0.0/celeros.game.js"], cru)
        self.assertIn("push-dep celeros.game 1.0.0", texto)
        self.assertIn("verificado", texto)

    def test_varias_versoes_exigem_ver(self):
        link, dev = self._link(["1.0.0", "1.2.0"])
        err = self._die(link)
        self.assertIn("use --ver", err)
        self.assertIn("1.0.0", err)
        self.assertIn("1.2.0", err)
        # nada foi sobrescrito
        self.assertEqual(dev.files["/local/modules/celeros.game/1.0.0/celeros.game.js"], b"velho")
        self.assertEqual(dev.files["/local/modules/celeros.game/1.2.0/celeros.game.js"], b"velho")

    def test_versao_desconhecida_recusada(self):
        link, dev = self._link(["1.0.0"])
        err = self._die(link, ver="9.9.9")
        self.assertIn("9.9.9", err)
        self.assertIn("1.0.0", err)  # lista as existentes na dica
        self.assertEqual(dev.files["/local/modules/celeros.game/1.0.0/celeros.game.js"], b"velho")

    def test_dep_ausente_no_repo(self):
        link, dev = make_link()
        link.hello()
        dev.dirs["/local/modules"] = ["celeros.naoexiste"]
        dev.dirs["/local/modules/celeros.naoexiste"] = ["1.0.0"]
        dev.files["/local/modules/celeros.naoexiste/1.0.0/celeros.naoexiste.js"] = b"x"
        err = self._die(link, name="celeros.naoexiste")
        self.assertIn("repo", err)

    def test_cache_da_dep_nao_existe_no_device(self):
        link, dev = make_link()
        link.hello()
        dev.dirs["/local/modules"] = ["celeros.outra"]
        err = self._die(link)
        self.assertIn("instale um app que usa a dep", err)

    def test_ver_escolhida_dentro_das_varias(self):
        link, dev = self._link(["1.0.0", "1.2.0"])
        self._run(link, ver="1.2.0")
        cru = (self.ENGINE / "celeros.game.js").read_bytes()
        self.assertEqual(dev.files["/local/modules/celeros.game/1.2.0/celeros.game.js"], cru)
        self.assertEqual(dev.files["/local/modules/celeros.game/1.0.0/celeros.game.js"], b"velho")


class TestDepsStatus(unittest.TestCase):
    """apps deps-status: vereditos ok / DRIFT / sem no repo / SEM O ARQUIVO,
    crc calculado dos bytes lidos do device."""

    ENGINE = Path(C.__file__).resolve().parent / "sdk" / "engine"

    def setUp(self):
        self._canon = C._engine_deploy_bytes
        C._engine_deploy_bytes = lambda p: Path(p).read_bytes()
        self.cru = (self.ENGINE / "celeros.game.js").read_bytes()

    def tearDown(self):
        C._engine_deploy_bytes = self._canon

    def _run(self, populate):
        from types import SimpleNamespace
        import contextlib
        link, dev = make_link()
        link.hello()
        populate(dev)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            C._apps_deps_status(link, SimpleNamespace())
        return out.getvalue(), link

    def test_os_quatro_vereditos(self):
        velho = b"engine antiga dos blocos pretos"

        def populate(dev):
            dev.dirs["/local/modules"] = ["celeros.game", "celeros.zz", "celeros.sfx"]
            dev.dirs["/local/modules/celeros.game"] = ["1.0.0", "1.2.0"]
            dev.dirs["/local/modules/celeros.game/1.0.0"] = ["celeros.game.js"]
            dev.dirs["/local/modules/celeros.game/1.2.0"] = ["celeros.game.js"]
            dev.files["/local/modules/celeros.game/1.0.0/celeros.game.js"] = self.cru
            dev.files["/local/modules/celeros.game/1.2.0/celeros.game.js"] = velho
            dev.dirs["/local/modules/celeros.zz"] = ["1.0.0"]
            dev.dirs["/local/modules/celeros.zz/1.0.0"] = ["celeros.zz.js"]
            dev.files["/local/modules/celeros.zz/1.0.0/celeros.zz.js"] = b"x"
            dev.dirs["/local/modules/celeros.sfx"] = ["1.0.0"]  # pasta sem o .js

        texto, _ = self._run(populate)
        self.assertIn("ok", texto)
        # DRIFT carrega o crc real dos bytes do device (e o do repo)
        self.assertIn(f"crc {zlib.crc32(velho) & 0xFFFFFFFF:08x} x "
                      f"{zlib.crc32(self.cru) & 0xFFFFFFFF:08x}", texto)
        self.assertIn("push-dep celeros.game", texto)
        self.assertIn("sem no repo", texto)             # celeros.zz
        self.assertIn("SEM O ARQUIVO NO CACHE", texto)  # celeros.sfx
        self.assertIn("drift: 1 arquivo(s)", texto)

    def test_tudo_ok_fecha_em_sincronia(self):
        def populate(dev):
            dev.dirs["/local/modules"] = ["celeros.game"]
            dev.dirs["/local/modules/celeros.game"] = ["1.0.0"]
            dev.dirs["/local/modules/celeros.game/1.0.0"] = ["celeros.game.js"]
            dev.files["/local/modules/celeros.game/1.0.0/celeros.game.js"] = self.cru
        texto, _ = self._run(populate)
        self.assertNotIn("DRIFT", texto)
        self.assertIn("cache em sincronia com o repo", texto)

    def test_falha_na_leitura_nao_crasha(self):
        # read_file caiu no meio (conexao/perda): veredito proprio, sem contar
        # drift — antes o f"{None:08x}" derrubava o comando em TypeError
        from types import SimpleNamespace
        import contextlib
        link, dev = make_link()
        link.hello()
        dev.dirs["/local/modules"] = ["celeros.game"]
        dev.dirs["/local/modules/celeros.game"] = ["1.0.0"]
        dev.dirs["/local/modules/celeros.game/1.0.0"] = ["celeros.game.js"]
        dev.files["/local/modules/celeros.game/1.0.0/celeros.game.js"] = b"qualquer"

        def explode(*a, **kw):
            raise C.CelerError("timeout lendo do dispositivo")
        link.read_file = explode
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            C._apps_deps_status(link, SimpleNamespace())
        texto = out.getvalue()
        self.assertIn("FALHA NA LEITURA", texto)
        self.assertIn("timeout lendo", texto)
        self.assertNotIn("DRIFT", texto)

    def test_cache_vazio(self):
        from types import SimpleNamespace
        import contextlib
        link, dev = make_link()
        link.hello()
        dev.dirs["/local/modules"] = []
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            C._apps_deps_status(link, SimpleNamespace())
        self.assertIn("cache de deps vazio", out.getvalue())


class TestEngineCanonical(unittest.TestCase):
    """_engine_deploy_bytes: o cache do device vive na forma ENXUTO (jsstrip,
    o que o publish-dep sobe e o install grava) — push-dep e deps-status
    usam esta forma, nao o cru do repo."""

    ENGINE = Path(C.__file__).resolve().parent / "sdk" / "engine"

    def test_e_o_enxuto_do_jsstrip(self):
        import shutil
        import celerhub
        if shutil.which("node") is None:
            self.skipTest("sem node no PATH")
        cru = (self.ENGINE / "celeros.game.js").read_bytes()
        canon = C._engine_deploy_bytes(self.ENGINE / "celeros.game.js")
        self.assertEqual(canon, celerhub.strip_js(self.ENGINE / "celeros.game.js"))
        self.assertNotEqual(len(canon), len(cru))  # enxuto ~metade do cru

    def test_sem_node_cai_no_cru_sem_quebrar(self):
        # o die() do celerhub (node ausente/jsstrip falhando) vira SystemExit:
        # o fallback devolve o cru — push-dep e deps-status seguem consistentes
        import celerhub
        real = celerhub.strip_js

        def morre(path):
            raise SystemExit(1)
        celerhub.strip_js = morre
        try:
            cru = (self.ENGINE / "celeros.game.js").read_bytes()
            self.assertEqual(C._engine_deploy_bytes(self.ENGINE / "celeros.game.js"), cru)
        finally:
            celerhub.strip_js = real


class TestEvalRoteiro(unittest.TestCase):
    """debug --eval: a sequencia p/e/c/q no stdin do cliente, com as pausas
    que cobrem o ciclo assincrono de pausa/eval/continue do Duktape."""

    class Stdin:
        def __init__(self):
            self.writes = []

        def write(self, b):
            self.writes.append(b)

        def flush(self):
            pass

    def test_sequencia_e_tempos(self):
        sleeps = []
        stdin = self.Stdin()
        C._roteiro_eval(stdin, "E.score", sleep=sleeps.append)
        self.assertEqual(stdin.writes, [b"p\n", b"e E.score\n", b"c\nq\n"])
        # p -> 4s (boot do app pesado), eval -> 2s (evento de pausa), c/q
        self.assertEqual(sleeps, [4.0, 2.0, 0.6])

    def test_pipe_fechado_nao_propaga(self):
        class Fechado(self.Stdin):
            def write(self, b):
                raise OSError("broken pipe")
        # cliente saiu antes: o roteiro termina em silencio (o proxy cuida)
        C._roteiro_eval(Fechado(), "x", sleep=lambda s: None)


class TestSvcCrash(unittest.TestCase):
    """svc/crash (API 42): atalhos do shell SEM aspas — o parser do device
    nao remove quote, entao o comando tem que sair com tokens simples."""

    def test_svc_list(self):
        link, dev = make_link()
        link.hello()
        dev.exec_out["svc list"] = (
            0, "svchost: heap vivo, 2 servico(s), 1 no ar, pump ha 12ms\n"
               "  celeros.demo      no ar      2 reinicio(s)\n")
        out, err, code = run_cli(["svc", "list"], link)
        self.assertEqual(dev.execs, ["svc list"])
        self.assertIn("pump ha 12ms", out)
        self.assertIn("celeros.demo", out)
        self.assertEqual(code, 0)

    def test_svc_info_stop_start_setup_sem_aspas(self):
        link, dev = make_link()
        link.hello()
        linhas = ["svc info celeros.demo", "svc stop celeros.demo",
                  "svc start celeros.demo", "svc setup celeros.demo"]
        for ln in linhas:
            dev.exec_out[ln] = (0, "ok\n")
        for argv in (["svc", "info", "celeros.demo"],
                     ["svc", "stop", "celeros.demo"],
                     ["svc", "start", "celeros.demo"],
                     ["svc", "setup", "celeros.demo"]):
            out, err, code = run_cli(argv, link)
            self.assertEqual(code, 0)
            self.assertIn("ok", out)
        self.assertEqual(dev.execs, linhas)  # nada de quote/escape no fio

    def test_svc_stop_nao_encontrado_sai_com_rc(self):
        link, dev = make_link()
        link.hello()
        dev.exec_out["svc stop celeros.nao"] = (1, "stop: servico nao encontrado\n")
        out, err, code = run_cli(["svc", "stop", "celeros.nao"], link)
        self.assertEqual(code, 1)
        self.assertIn("servico nao encontrado", out)

    def test_crash_default_e_com_n(self):
        link, dev = make_link()
        link.hello()
        dev.exec_out["crash"] = (0, "ultimo crash (arquivo de 2026-10-17):\n")
        dev.exec_out["crash 5"] = (0, "ultimas 5 linhas de /local/log/apps.log:\n")
        out, _, code = run_cli(["crash"], link)
        self.assertIn("ultimo crash", out)
        self.assertEqual(code, 0)
        out, _, code = run_cli(["crash", "5"], link)
        self.assertIn("ultimas 5 linhas", out)
        self.assertEqual(dev.execs, ["crash", "crash 5"])

    def test_help_documenta_os_comandos(self):
        top = C.build_parser().format_help()
        self.assertIn("svc", top)
        self.assertIn("crash", top)
        svc = C.build_parser().parse_args(["svc", "info", "celeros.demo"])
        self.assertEqual((svc.svc_cmd, svc.pkg), ("info", "celeros.demo"))


class TestTopSvc(unittest.TestCase):
    """Bloco "svc" do KL_STATS: linha svchost com o delta da janela; firmware
    antigo (sem o bloco, ou bloco que nao coube) segue sem a linha."""

    SVC_A = dict(STATS_SNAP_A, svc={"ticks": 10, "overruns": 0,
                                    "max_ms": 4, "sum_ms": 15})
    SVC_B = dict(STATS_SNAP_B, svc={"ticks": 30, "overruns": 1,
                                    "max_ms": 7, "sum_ms": 45})

    def test_linha_svchost_com_delta_da_janela(self):
        text = C._render_top(self.SVC_A, self.SVC_B, 0.3)
        # 20 giros, (45-15)/20 = 1.5 ms de media, 1 overrun na janela e o
        # pior giro do boot (maximo historico) em 7 ms
        self.assertIn("svchost: 20 giro(s) na janela (media 1.5ms, "
                      "1 overrun, pior do boot 7ms)", text)

    def test_firmware_antigo_sem_bloco_nao_imprime(self):
        text = C._render_top(STATS_SNAP_A, STATS_SNAP_B, 0.3)
        self.assertNotIn("svchost", text)

    def test_foto_anterior_sem_bloco_usa_base_zero(self):
        text = C._render_top(STATS_SNAP_A, self.SVC_B, 0.3)
        self.assertIn("30 giro(s)", text)

    def test_contadores_antigos_com_volta_em_32_bits(self):
        a = dict(STATS_SNAP_A, svc=dict(ticks=2**32 - 1, sum_ms=2**32 - 7, overruns=2**32 - 1))
        b = dict(STATS_SNAP_B, svc=dict(ticks=3, sum_ms=3, overruns=0))
        self.assertIn("4 giro(s) na janela (media 2.5ms, 1 overrun", C._svc_line(a, b))

    def test_sem_giros_na_janela(self):
        iguais = dict(STATS_SNAP_B, svc=dict(self.SVC_A["svc"]))
        text = C._render_top(self.SVC_A, iguais, 0.3)
        self.assertIn("sem giros na janela", text)
        self.assertIn("pior do boot 4ms", text)


class TestLogcat(unittest.TestCase):
    """logcat --since/--grep/--json: filtros client-side (o shell/FW nao
    recebe regex nem timestamp) e o aviso de ring rolado."""

    RING = (b"I (100) wifi: boot\n"
            b"I (250) app: iniciando\n"
            b"[app:demo] passo 1\n"
            b"W (900) wifi: sinal fraco\n"
            b"E (1000) crash: boom\n"
            b"  at foo (main.js:1)\n")

    def _link(self, ring=None):
        link, dev = make_link()
        link.hello()
        dev.log_ring = self.RING if ring is None else ring
        return link, dev

    def test_parse_since(self):
        self.assertEqual(C.parse_since("1234"), 1234)
        self.assertEqual(C.parse_since("1234ms"), 1234)
        self.assertEqual(C.parse_since("5s"), 5000)
        self.assertEqual(C.parse_since("2m"), 120000)
        self.assertEqual(C.parse_since("1,5s"), 1500)
        self.assertEqual(C.parse_since("-30s"), -30000)
        with self.assertRaises(C.CelerError):
            C.parse_since("ontem")

    def test_timestamp_da_linha(self):
        self.assertEqual(C.parse_log_ts("I (1234) wifi: ok"), ("I", 1234))
        self.assertEqual(C.parse_log_ts(" E (9) tag: y"), ("E", 9))
        self.assertEqual(C.parse_log_ts("[app:demo] oi"), (None, None))
        self.assertEqual(C.parse_log_ts("  at foo (main.js:1)"), (None, None))

    def test_filtro_since_absoluto_e_grep_regex(self):
        linhas = C._log_chunks(self.RING)
        got = C.filter_log_lines(linhas, since="200", grep="wifi|crash")
        self.assertEqual(got, [
            "W (900) wifi: sinal fraco",
            "E (1000) crash: boom",
            "  at foo (main.js:1)",  # continuacao acompanha o cabecalho
        ])

    def test_filtro_since_relativo_ao_log_mais_novo(self):
        linhas = C._log_chunks(self.RING)
        got = C.filter_log_lines(linhas, since="-200")
        self.assertEqual(got, ["W (900) wifi: sinal fraco",
                               "E (1000) crash: boom",
                               "  at foo (main.js:1)"])

    def test_dump_e2e_since_grep(self):
        link, dev = self._link()
        out, err, code = run_cli(
            ["logcat", "--dump", "--since", "200", "--grep", "wifi|crash"], link)
        self.assertEqual(code, 0)
        self.assertIn("W (900) wifi: sinal fraco", out)
        self.assertIn("E (1000) crash: boom", out)
        self.assertIn("  at foo (main.js:1)", out)
        self.assertNotIn("boot", out)          # antes do --since
        self.assertNotIn("iniciando", out)     # grep

    def test_dump_json(self):
        link, dev = self._link()
        out, err, code = run_cli(["logcat", "--dump", "--json"], link)
        self.assertEqual(code, 0)
        recs = [json.loads(ln) for ln in out.splitlines()]
        self.assertEqual(recs[0]["level"], "I")
        self.assertEqual(recs[0]["ts"], 100)
        self.assertEqual(recs[0]["text"], "I (100) wifi: boot")
        sem_ts = [r for r in recs if r["ts"] is None]
        self.assertEqual(sem_ts[0]["text"], "[app:demo] passo 1")

    def test_dump_firmware_antigo_cai_no_log_on(self):
        link, dev = self._link()
        dev.op_1d = lambda p: dev.reply(KL["LOG_DUMP"], b"opcode?", 1)
        out, err, code = run_cli(["logcat", "--dump", "--quiet-ms", "50"], link)
        self.assertEqual(code, 0)
        self.assertIn("I (100) wifi: boot", out)
        self.assertIn("E (1000) crash: boom", out)

    def test_aviso_de_ring_rolado(self):
        link, dev = self._link(ring=b"ho restante de uma linha\n"
                                    b"I (100) wifi: ok\n")
        out, err, code = run_cli(["logcat", "--dump"], link)
        self.assertEqual(code, 0)
        self.assertIn("pode ter rolado", err)
        self.assertIn("I (100) wifi: ok", out)

    def test_grep_invalido_falha_claro(self):
        link, dev = self._link()
        out, err, code = run_cli(["logcat", "--dump", "--grep", "["], link)
        self.assertEqual(code, 1)
        self.assertIn("--grep invalido", err)


class TestDebugEval(unittest.TestCase):
    """debug --eval sem app: falha imediata (o attach ficaria pendurado) e
    --app abre+anexa antes de avaliar."""

    @staticmethod
    def _args(argv):
        return C.build_parser().parse_args(argv)

    def _sem_app(self):
        snap = dict(STATS_SNAP_A, js={"active": 0, "launch_free": 0, "now_free": 0,
                                      "allocs": 0, "allocs_peak": 0})
        link, dev = make_link()
        link.hello()
        dev.stats_q = [snap]
        return link, dev

    def test_eval_sem_app_falha_rapido_com_receita(self):
        link, _dev = self._sem_app()
        out, err, code = run_cli(["debug", "--eval", "E.score"], link)
        self.assertEqual(code, 1)
        self.assertIn("nenhum app aberto", err)
        self.assertIn("celerctl apps run", err)
        self.assertIn("--app", err)

    def test_eval_com_stats_ativo_prossegue(self):
        link, dev = make_link()
        link.hello()
        dev.stats_q = [STATS_SNAP_A]  # js.active=1
        self.assertIsNone(C._debug_target(link, self._args(["debug", "--eval", "1"])))

    def test_app_aceita_posicional_e_flag(self):
        link, _dev = make_link()
        arg = self._args(["debug", "--app", "MeuApp", "--eval", "1"])
        self.assertEqual(C._debug_target(link, arg), "MeuApp")
        arg = self._args(["debug", "Outro", "--eval", "1"])
        self.assertEqual(C._debug_target(link, arg), "Outro")

    def test_eval_com_serve_recusa(self):
        link, _dev = make_link()
        with redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            C._debug_target(link, self._args(["debug", "--serve", "--eval", "1"]))


class TestAppsHint(unittest.TestCase):
    """apps run/pull/rm por nome de exibicao: a mensagem ensina a pasta real
    (sufixo do packageName) — o classico "WebPass nao abre, a pasta e
    webpass"."""

    META = {"name": "WebPass", "packageName": "celeros.webpass", "version": "1.0"}

    def _populate(self, dev, base="/local/apps", dirname="webpass"):
        dev.dirs[base] = [dirname]
        dev.files[f"{base}/{dirname}/app.json"] = json.dumps(self.META).encode()

    def test_run_por_nome_de_exibicao_abre_a_pasta_real(self):
        # antes so ENSINAVA a pasta ("WebPass nao abre, a pasta e webpass");
        # agora resolve nome de exibicao/packageName e abre a pasta certa.
        # pull/rm continuam exigindo o nome real (destrutivos).
        link, dev = make_link()
        link.hello()
        self._populate(dev)
        out, err, code = run_cli(["apps", "run", "WebPass"], link)
        self.assertEqual(code, 0, err)
        self.assertIn("abrindo: /local/apps/webpass", out)
        self.assertIn("run webpass", dev.execs)

    def test_pull_idem(self):
        link, dev = make_link()
        link.hello()
        self._populate(dev)
        out, err, code = run_cli(["apps", "pull", "WebPass"], link)
        self.assertEqual(code, 1)
        self.assertIn("celerctl apps pull webpass", err)

    def test_rm_aponta_o_sd_quando_a_copia_esta_la(self):
        link, dev = make_link()
        link.hello()
        self._populate(dev, base="/sd/apps")
        out, err, code = run_cli(["apps", "rm", "WebPass"], link)
        self.assertEqual(code, 1)
        self.assertIn("celerctl apps rm webpass --sd", err)

    def test_desconhecido_lista_as_pastas_instaladas(self):
        link, dev = make_link()
        link.hello()
        self._populate(dev)
        out, err, code = run_cli(["apps", "run", "NadaAVer"], link)
        self.assertEqual(code, 1)
        self.assertIn("apps instalados: webpass", err)
        self.assertIn("nome da PASTA", err)

    def test_run_pelo_package_name_inteiro(self):
        link, dev = make_link()
        link.hello()
        self._populate(dev)
        out, err, code = run_cli(["apps", "run", "celeros.webpass"], link)
        self.assertEqual(code, 0, err)
        self.assertIn("abrindo: /local/apps/webpass", out)
        self.assertIn("run webpass", dev.execs)

    def test_installzip_ensina_a_pasta_e_o_run(self):
        link, dev = make_link()
        link.hello()
        with tempfile.TemporaryDirectory() as td:
            zp = Path(td) / "app.zip"
            with zipfile.ZipFile(zp, "w") as z:
                z.writestr("app.json", json.dumps(self.META))
                z.writestr("main.js", "var x = 1;\n")
            out, err, code = run_cli(["apps", "installzip", str(zp)], link)
        self.assertEqual(code, 0)
        self.assertIn("instalado: /local/apps/WebPass", out)
        self.assertIn("packageName celeros.webpass", out)
        self.assertIn("celerctl apps run WebPass", out)
        self.assertIn("installzip /local/celeros_install.zip WebPass", dev.execs)

    def test_installzip_deps_vao_com_o_token_do_device(self):
        # dep privada via installzip: o indice vinha ANONIMO e a dep "nao
        # existia" — o token do /local/hub_token.txt (o mesmo da loja) segue
        # na chamada, como no apps install
        import celerhub
        from types import SimpleNamespace
        import contextlib
        link, dev = make_link()
        link.hello()
        dev.files["/local/hub_token.txt"] = b"tokdev\n"
        urls = []
        orig_http, orig_push = celerhub.http, C._push_dep_module
        celerhub.http = lambda m, u, *a, **k: (urls.append(u), (200, {"deps": {
            "celeros.game": {"1.0.0": {"url": "u", "md5": "", "size": 3}}}}))[1]
        C._push_dep_module = lambda *a, **k: None
        saved_env = os.environ.pop("CELER_HUB_TOKEN", None)
        try:
            with tempfile.TemporaryDirectory() as td:
                zp = Path(td) / "app.zip"
                with zipfile.ZipFile(zp, "w") as z:
                    z.writestr("app.json", json.dumps(
                        {"name": "Zip", "deps": {"celeros.game": "^1.0.0"}}))
                    z.writestr("main.js", "var x = 1;\n")
                out = io.StringIO()
                with contextlib.redirect_stdout(out):
                    C._apps_installzip(link, SimpleNamespace(zipfile=str(zp),
                                                             name=None))
        finally:
            celerhub.http = orig_http
            C._push_dep_module = orig_push
            if saved_env is not None:
                os.environ["CELER_HUB_TOKEN"] = saved_env
        self.assertTrue(any("token=tokdev" in u for u in urls), urls)

    def test_pull_destino_arquivo_vira_erro_claro(self):
        # destino existente que e ARQUIVO: any(iterdir()) estourava
        # NotADirectoryError com traceback
        link, dev = make_link()
        link.hello()
        self._populate(dev)
        alvo = Path(tempfile.mkdtemp()) / "ocupado"
        alvo.write_text("x", encoding="utf-8")
        out, err, code = run_cli(["apps", "pull", "webpass", str(alvo)], link)
        self.assertEqual(code, 1)
        self.assertIn("nao e pasta", err)

    def test_pull_do_device_para_diretorio_vira_erro_claro(self):
        # `pull /local/x /pasta/` abria "wb" na pasta e morria em
        # IsADirectoryError com cara de problema de conexao
        link, dev = make_link()
        link.hello()
        dev.files["/local/a.bin"] = b"x"
        pasta = tempfile.mkdtemp()
        out, err, code = run_cli(["pull", "/local/a.bin", pasta], link)
        self.assertEqual(code, 1)
        self.assertIn("e um diretorio", err)


class TestTokenVelho(unittest.TestCase):
    """Token do bridge velho (reflash/bridge reset): o cache e limpo, a
    mensagem ensina `shell bridge` e o pair renova na hora."""

    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.old_xdg = os.environ.get("XDG_CONFIG_HOME")
        os.environ["XDG_CONFIG_HOME"] = self.tmp
        self.old_env_tok = os.environ.get("CELEROS_BRIDGE_TOKEN")
        os.environ.pop("CELEROS_BRIDGE_TOKEN", None)

    def tearDown(self):
        if self.old_xdg is None:
            os.environ.pop("XDG_CONFIG_HOME", None)
        else:
            os.environ["XDG_CONFIG_HOME"] = self.old_xdg
        if self.old_env_tok is not None:
            os.environ["CELEROS_BRIDGE_TOKEN"] = self.old_env_tok

    def test_forget_token_limpa_endereco_identidade_e_valor(self):
        addr = "192.168.0.10:5555"
        C.save_token(addr, "velho", "aabbccddeeff")
        C.save_token("10.0.0.9:5555", "velho")
        C.forget_token(addr, "velho", "aabbccddeeff")
        cache = C.load_token_cache()
        self.assertNotIn(addr, cache)
        self.assertNotIn("id:aabbccddeeff", cache)
        self.assertNotIn("10.0.0.9:5555", cache)  # mesmo valor em outra chave
        self.assertEqual(cache, {})

    def test_auth_recusada_limpa_o_cache_e_orienta(self):
        br = FakeBridge()
        br.start()
        addr = f"127.0.0.1:{br.port}"
        C.save_token(addr, "velho", FakeBridge.DEVID)
        with self.assertRaises(C.CelerError) as ctx:
            C.HostLink(addr)
        msg = str(ctx.exception)
        self.assertIn("token velho?", msg)
        self.assertIn("no device: shell bridge", msg)
        cache = C.load_token_cache()
        self.assertNotIn(addr, cache)
        self.assertNotIn("id:" + FakeBridge.DEVID, cache)

    def test_cached_token_state_ok_e_velho(self):
        br = FakeBridge()
        br.start()
        addr = f"127.0.0.1:{br.port}"
        C.save_token(addr, FakeBridge.TOKEN, FakeBridge.DEVID)
        self.assertEqual(C._cached_token_state(addr, FakeBridge.DEVID), "ok")
        C.save_token(addr, "velho", FakeBridge.DEVID)
        self.assertEqual(C._cached_token_state(addr, FakeBridge.DEVID), "velho")
        self.assertNotIn(addr, C.load_token_cache())

    def test_pair_renova_token_do_cache_recusado(self):
        br = FakeBridge()
        br.start()
        addr = f"127.0.0.1:{br.port}"
        C.save_token(addr, "velho", FakeBridge.DEVID)
        from types import SimpleNamespace
        args = SimpleNamespace(addr=addr, port_sel=None, token=None)
        old_input = builtins.input
        builtins.input = lambda prompt="": FakeBridge.TOKEN
        out, err = io.StringIO(), io.StringIO()
        try:
            with redirect_stdout(out), redirect_stderr(err):
                C.cmd_pair(args)
        finally:
            builtins.input = old_input
        self.assertIn("pareado:", out.getvalue())
        self.assertIn("token do cache recusado", err.getvalue())
        self.assertEqual(C.load_token_cache().get(addr), FakeBridge.TOKEN)
        self.assertIn("AUTH velho", br.auth_fails)


class TestDepsCompartilhadas(unittest.TestCase):
    """Sync de dependencias (API 30) contra o FakeDevice: o caminho unico
    _sync_app_deps (install/dev/push de app) e o apps deps --upgrade."""

    HUB_IDX = {"deps": {"celeros.game": {
        "1.0.0": {"url": "https://hub/1.0.0.js", "md5": "", "size": 3},
        "1.3.0": {"url": "https://hub/1.3.0.js", "md5": "", "size": 3},
    }}}

    def setUp(self):
        import celerhub
        self._orig_http = celerhub.http
        self._orig_push = C._push_dep_module
        celerhub.http = lambda *a, **k: (200, self.HUB_IDX)

    def tearDown(self):
        import celerhub
        celerhub.http = self._orig_http
        C._push_dep_module = self._orig_push

    def test_sync_grava_deps_json_no_destino(self):
        link, dev = make_link()
        link.hello()  # negocia proto (WRITE_BEGIN nao tem retry)
        src = Path(tempfile.mkdtemp()) / "Meu App"
        src.mkdir()
        (src / "app.json").write_text(json.dumps(
            {"name": "Meu App", "deps": {"celeros.game": "^1.0.0"}}), encoding="utf-8")
        enviados = []
        C._push_dep_module = lambda lk, n, v, meta, **kw: enviados.append((n, v))
        args = C.build_parser().parse_args(["apps", "install", str(src)])
        out = C._sync_app_deps(link, src, "/local/apps/Meu App", args)
        self.assertEqual(out, {"celeros.game": "1.3.0"})  # maior satisfazendo
        self.assertEqual(enviados, [("celeros.game", "1.3.0")])
        lock = json.loads(dev.files["/local/apps/Meu App/deps.json"].decode())
        self.assertEqual(lock, {"celeros.game": "1.3.0"})

    def test_sync_sem_deps_nao_escreve_nada(self):
        link, dev = make_link()
        src = Path(tempfile.mkdtemp()) / "Simples"
        src.mkdir()
        (src / "app.json").write_text(json.dumps({"name": "Simples"}), encoding="utf-8")
        args = C.build_parser().parse_args(["apps", "install", str(src)])
        self.assertIsNone(C._sync_app_deps(link, src, "/local/apps/Simples", args))
        self.assertNotIn("/local/apps/Simples/deps.json", dev.files)

    def test_upgrade_regrava_lock_e_baixa_so_o_que_falta(self):
        link, dev = make_link()
        dev.dirs["/local/apps"] = ["Jogo", "Simples"]
        dev.files["/local/apps/Jogo/app.json"] = json.dumps(
            {"name": "Jogo", "deps": {"celeros.game": "^1.0.0"}}).encode()
        dev.files["/local/apps/Jogo/deps.json"] = json.dumps(
            {"celeros.game": "1.0.0"}).encode()
        dev.files["/local/apps/Simples/app.json"] = json.dumps(
            {"name": "Simples"}).encode()
        dev.dirs["/local/modules"] = ["celeros.game"]
        dev.dirs["/local/modules/celeros.game"] = ["1.0.0"]
        baixados = []
        C._push_dep_module = lambda lk, n, v, meta: baixados.append((n, v))
        out, err, code = run_cli(["apps", "deps", "--upgrade"], link)
        self.assertEqual(code, 0)
        self.assertEqual(baixados, [("celeros.game", "1.3.0")])  # 1.0.0 ja no cache
        lock = json.loads(dev.files["/local/apps/Jogo/deps.json"].decode())
        self.assertEqual(lock, {"celeros.game": "1.3.0"})
        self.assertIn("Jogo: celeros.game 1.0.0>1.3.0", out)
        self.assertNotIn("Simples", out)  # sem deps: nem entra no plano

    def test_upgrade_le_indice_com_token(self):
        # dep PRIVADA so existe no indice com credencial: o upgrade lia
        # /store/deps.json anonimo e o app com dep privada morria em "sem
        # resolucao no hub" (o install/store ja passavam o token)
        import celerhub
        link, dev = make_link()
        dev.dirs["/local/apps"] = ["Jogo"]
        dev.files["/local/apps/Jogo/app.json"] = json.dumps(
            {"name": "Jogo", "deps": {"celeros.game": "^1.0.0"}}).encode()
        dev.dirs["/local/modules"] = []
        urls = []
        orig_http = celerhub.http
        orig_push = C._push_dep_module
        orig_tok = os.environ.get("CELER_HUB_TOKEN")
        os.environ["CELER_HUB_TOKEN"] = "tk"

        def espionando(method, url, *a, **k):
            urls.append(url)
            return 200, self.HUB_IDX
        celerhub.http = espionando
        C._push_dep_module = lambda lk, n, v, meta: None
        try:
            out, err, code = run_cli(["apps", "deps", "--upgrade"], link)
        finally:
            celerhub.http = orig_http
            C._push_dep_module = orig_push
            if orig_tok is None:
                os.environ.pop("CELER_HUB_TOKEN", None)
            else:
                os.environ["CELER_HUB_TOKEN"] = orig_tok
        self.assertEqual(code, 0)
        self.assertTrue(any("/store/deps.json" in u and "token=tk" in u
                            for u in urls), urls)

    def test_upgrade_app_sem_resolucao_nao_aborta_os_outros(self):
        link, dev = make_link()
        dev.dirs["/local/apps"] = ["Quebrado", "Bom"]
        dev.files["/local/apps/Quebrado/app.json"] = json.dumps(
            {"name": "Quebrado", "deps": {"celeros.game": "^9.0.0"}}).encode()
        dev.files["/local/apps/Bom/app.json"] = json.dumps(
            {"name": "Bom", "deps": {"celeros.game": "^1.0.0"}}).encode()
        dev.dirs["/local/modules"] = []
        C._push_dep_module = lambda lk, n, v, meta: None
        out, err, code = run_cli(["apps", "deps", "--upgrade"], link)
        self.assertEqual(code, 0)
        self.assertIn("! Quebrado", out)
        self.assertIn("sem resolucao no hub", out)  # e nao so o exit code ("1")
        lock = json.loads(dev.files["/local/apps/Bom/deps.json"].decode())
        self.assertEqual(lock, {"celeros.game": "1.3.0"})

    def test_leitor_remoto_acima_do_teto_avisa_e_devolve_none(self):
        link, dev = make_link()
        dev.files["/local/apps/X/deps.json"] = b"{" + b" " * 20000
        out, err = io.StringIO(), io.StringIO()
        with redirect_stdout(out):
            r = C._read_remote_json(link, "/local/apps/X/deps.json")
        self.assertIsNone(r)
        self.assertIn("acima do teto", out.getvalue())


class TestGuardaDePlaca(unittest.TestCase):
    """`ota push` recusa um .bin compilado para outro chip.

    O bootloader recusa a imagem de outro alvo; gravar assim deixa o aparelho
    em rollback (ou sem boot) recuperavel so por USB. A guarda le o chip_id do
    cabecalho do .bin ANTES de comecar a escrever, entao o custo de errar cai
    de "bancada perdida" para uma mensagem.
    """

    def _img(self, chip_id):
        import struct
        import sys as _sys
        _sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
        import fw_image as F

        def az(t, n):
            raw = t.encode()[: n - 1]
            return raw + b"\x00" * (n - len(raw))

        buf = bytearray(4096)
        buf[0] = 0xE9
        buf[1] = 3
        struct.pack_into("<H", buf, 12, chip_id)
        b = F.APP_DESC_OFFSET
        struct.pack_into("<I", buf, b, F.APP_DESC_MAGIC)
        buf[b + 16:b + 48] = az("1.18.0", 32)
        buf[b + 48:b + 80] = az("CelerOS", 32)
        return bytes(buf)

    def _setup(self, board, chip_id, force=False):
        link, dev = make_link()
        link.hello()
        dev.ota = bytearray()   # o FakeDevice so cria no primeiro chunk
        dev.op_02 = lambda p: dev.reply(
            KL["INFO"],
            json.dumps({"version": "1.18.0", "board": board, "api": 62,
                        "app_part": "app1", "app_state": "valid"}).encode())
        path = tmpfile(self._img(chip_id))
        argv = ["ota", "push", path, "--no-reboot"]
        if force:
            argv.append("--force")
        return link, dev, path, argv

    def tearDown(self):
        C.open_link = C.open_link  # noqa: B018 (run_cli restaura o original)

    def test_chip_certo_grava(self):
        # "test" nao esta no manifest: a guarda nao opina e o push acontece
        link, dev, path, argv = self._setup("test", 0x0009)
        try:
            out, err, code = run_cli(argv, link)
        finally:
            os.unlink(path)
        self.assertEqual(code, 0, err)
        self.assertEqual(bytes(dev.ota), self._img(0x0009))

    def test_guition_s31_distingue_s3_antes_do_primeiro_chunk(self):
        for chip, ok in [(0x0020, True), (0x0009, False)]:
            with self.subTest(chip=chip):
                link, dev, path, argv = self._setup("guition-s31", chip)
                try:
                    _, err, code = run_cli(argv, link)
                finally:
                    os.unlink(path)
                self.assertEqual(code, 0 if ok else 1, err)
                self.assertEqual(bytes(dev.ota), self._img(chip) if ok else b"")

    def test_chip_errado_recusa_sem_gravar(self):
        link, dev, path, argv = self._setup("smartdisplay_4in", 0x0000)
        try:
            out, err, code = run_cli(argv, link)
        finally:
            os.unlink(path)
        self.assertEqual(code, 1)
        self.assertIn("recusado", err)
        self.assertIn("esp32", err)
        self.assertIn("esp32s3", err)
        self.assertEqual(bytes(dev.ota), b"", "nada pode ter ido ao slot")

    def test_chip_errado_com_force_grava(self):
        link, dev, path, argv = self._setup("smartdisplay_4in", 0x0000, force=True)
        try:
            out, err, code = run_cli(argv, link)
        finally:
            os.unlink(path)
        self.assertEqual(code, 0, err)
        self.assertIn("--force", err)
        self.assertEqual(len(bytes(dev.ota)), 4096)

    def test_arquivo_que_nao_e_imagem_recusa(self):
        junk = b"nao sou firmware" * 200
        path = tmpfile(junk)
        link, dev = make_link()
        link.hello()
        dev.ota = bytearray()
        dev.op_02 = lambda p: dev.reply(
            KL["INFO"], json.dumps({"board": "cyd", "version": "1.18.0"}).encode())
        try:
            out, err, code = run_cli(["ota", "push", path, "--no-reboot"], link)
        finally:
            os.unlink(path)
        self.assertEqual(code, 1)
        self.assertIn("nao e imagem de app", err)
        self.assertEqual(bytes(dev.ota), b"")


class TestDoctor(unittest.TestCase):
    """O checklist de bancada: o que ele consegue afirmar sem aparelho e o
    que ele le da placa quando ha uma."""

    def test_board_target_traduz_o_id_do_firmware(self):
        # o firmware anuncia o id do BoardProfile, que nem sempre e a chave do
        # boards.json ("smartdisplay_4in" e "smartdisplay")
        self.assertEqual(C._board_target("smartdisplay_4in"), "esp32s3")
        self.assertEqual(C._board_target("waveshare-amoled206"), "esp32s3")
        self.assertEqual(C._board_target("cyd"), "esp32")
        self.assertIsNone(C._board_target("placa-que-nao-existe"))

    def test_versao_dos_dois_cmake(self):
        raiz = Path(__file__).resolve().parent.parent
        proj, main_ver, api = C._read_cmake_versions(raiz)
        self.assertTrue(proj)
        self.assertEqual(proj, main_ver, "a versao vive em dois lugares e tem que bater")
        self.assertIsInstance(api, int)

    def test_chave_publica_do_firmware(self):
        raiz = Path(__file__).resolve().parent.parent
        pub = C._ota_pubkey_const(raiz)
        self.assertIsNotNone(pub)
        self.assertEqual(len(pub), 65)
        self.assertEqual(pub[0], 0x04)

    def test_pubkey_com_pem_errado_nao_casa(self):
        pub = C._ota_pubkey_const(Path(__file__).resolve().parent.parent)
        if not C._openssl_exe():
            self.skipTest("sem openssl no PATH")
        with tempfile.TemporaryDirectory() as td:
            chave = Path(td) / "outra.pem"
            subprocess.run([C._openssl_exe(), "ecparam", "-name", "prime256v1",
                            "-genkey", "-noout", "-out", str(chave)],
                           capture_output=True, check=True)
            self.assertFalse(C._pubkey_matches_private(pub, chave))

    def test_doctor_roda_sem_placa(self):
        # sem device conectado, o bloco de host roda e o de hardware e pulado
        orig_find = C.find_devices
        orig_net = C.find_net_devices
        C.find_devices = lambda verbose=False: []
        C.find_net_devices = lambda timeout=1.5: []
        args = C.build_parser().parse_args(["doctor"])
        out = io.StringIO()
        code = 0
        try:
            with redirect_stdout(out):
                try:
                    args.func(args)
                except SystemExit as e:
                    code = e.code if isinstance(e.code, int) else 1
        finally:
            C.find_devices = orig_find
            C.find_net_devices = orig_net
        texto = out.getvalue()
        self.assertIn("versao em CMakeLists.txt", texto)
        self.assertRegex(texto, r"chave publica do (?:OTA|firmware x chave privada do publish)")
        self.assertIn("checklist de hardware pulado", texto)
        self.assertIn(code, (0, 1))


class TestOtaCheckLocal(unittest.TestCase):
    """`ota check --file`: o manifesto e verificado de verdade, sem rede."""

    def test_mensagens_sem_acento_no_fw_image(self):
        import fw_image as F
        img = F.parse(b"\x00" * 4096)
        self.assertEqual(img.error, img.error.encode("ascii", "ignore").decode())

    def test_canal_desconhecido_sem_placa_morre(self):
        args = C.build_parser().parse_args(["ota", "check"])
        orig_open = C.open_link
        C.open_link = lambda a, quiet=False: (_ for _ in ()).throw(
            C.CelerError("sem device"))
        err = io.StringIO()
        code = 0
        try:
            with redirect_stderr(err):
                try:
                    args.func(args)
                except SystemExit as e:
                    code = e.code if isinstance(e.code, int) else 1
        finally:
            C.open_link = orig_open
        self.assertEqual(code, 1)
        self.assertIn("sem canal", err.getvalue())


class TestMonitor(unittest.TestCase):
    """`celerctl monitor`: a serial CRUA, para o log de boot que o logcat
    nunca ve (o hook do esp_log so existe depois do FileSystem::init).

    Sem placa: o que da para provar aqui e a sequencia do reset (ordem e
    polaridade, que e o que evita entrar em modo download), a decodificacao
    tolerante e o arquivo de saida com o buffer parcial.
    """

    def test_reset_ordem_e_polaridade(self):
        seq = C.MonitorHelpers.reset_sequence()
        # no CH340: DTR solto (False) = GPIO0 alto = boot normal; RTS ativo
        # (True) puxa o EN = reset. O DTR nunca fica ativo no pulso.
        self.assertEqual(seq[0], ("DTR", False))
        self.assertEqual(seq[1], ("RTS", True))
        self.assertEqual(seq[2], ("RTS", False))
        self.assertEqual(seq[3], ("DTR", False))
        self.assertFalse(any(v for lin, v in seq if lin == "DTR"),
                         "DTR ativo = GPIO0 baixo = modo download")

    def test_reset_invertido_troca_a_polaridade(self):
        seq = C.MonitorHelpers.reset_sequence(invert=True)
        self.assertEqual(seq[0], ("DTR", True))
        self.assertEqual(seq[1], ("RTS", False))
        self.assertEqual(seq[2], ("RTS", True))

    def test_decodifica_byte_invalido(self):
        # boot log tem byte invalido no meio (reset partindo um UTF-8)
        dado = b"I (100) boot: ok\n\xe1\xff lixo\n"
        texto = C.MonitorHelpers.decodifica(dado)
        self.assertIn("boot: ok", texto)
        self.assertIn("lixo", texto)

    def test_conta_linhas(self):
        self.assertEqual(C.MonitorHelpers.conta_linhas(b"a\nb\nc"), 2)
        self.assertEqual(C.MonitorHelpers.conta_linhas(b""), 0)

    def test_pulse_reset_usa_a_sequencia(self):
        class Ser:
            def __init__(self):
                self.eventos = []
            def setDTR(self, v):
                self.eventos.append(("DTR", v))
            def setRTS(self, v):
                self.eventos.append(("RTS", v))
        ser = Ser()
        orig = time.sleep
        time.sleep = lambda *_: None      # nao esperar os 120 ms do pulso
        try:
            C._pulse_reset(ser)
        finally:
            time.sleep = orig
        self.assertEqual(ser.eventos, C.MonitorHelpers.reset_sequence())

    def test_monitor_grava_arquivo_e_conta_linhas(self):
        # o arquivo guarda os bytes CRUS e o buffer parcial nao se perde
        class Ser:
            def __init__(self, chunks):
                self.chunks = list(chunks)
            def read(self, n):
                return self.chunks.pop(0) if self.chunks else b""
            def close(self):
                pass
            def setDTR(self, v):
                pass
            def setRTS(self, v):
                pass

        ser = Ser([b"I (1) boot: a\n", b"parcial sem quebra"])
        with tempfile.TemporaryDirectory() as td:
            destino = str(Path(td) / "boot.log")
            args = C.build_parser().parse_args(
                ["monitor", "/dev/ttyFAKE", "--out", destino, "--no-eco",
                 "--max-vazias", "3"])
            orig_open = C._open_raw_serial
            C._open_raw_serial = lambda port, baud: ser
            err = io.StringIO()
            try:
                with redirect_stderr(err):
                    code = args.func(args)
            finally:
                C._open_raw_serial = orig_open
            dados = Path(destino).read_bytes()
        self.assertEqual(code, 0)
        self.assertEqual(dados, b"I (1) boot: a\nparcial sem quebra")
        self.assertIn("1 linha", err.getvalue())

    def test_monitor_recusa_endereco_de_rede(self):
        args = C.build_parser().parse_args(["monitor", "192.168.0.50"])
        err = io.StringIO()
        code = 0
        with redirect_stderr(err):
            try:
                args.func(args)
            except SystemExit as e:
                code = e.code if isinstance(e.code, int) else 1
        self.assertEqual(code, 1)
        self.assertIn("serial cru", err.getvalue())


if __name__ == "__main__":
    unittest.main()
