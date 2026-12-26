#!/usr/bin/env python3
"""Mede o rescan do launcher no aparelho com a grade aberta e a tela acesa.

    python3 test/bench_launcher.py -p /dev/ttyUSB1

O rescan normal do sistema redescobre servicos e coleta modulos orfaos.
Compare com os mesmos apps, pagina, cartao e transporte. O tempo ocupado
inclui o redesenho e os servicos do loop na janela, sem a espera ociosa.
"""
import argparse
from pathlib import Path
import statistics
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import celerctl  # noqa: E402


def snapshot(link):
    s = link.stats()
    if s["js"]["active"] or "kui" not in s:
        raise SystemExit("Abra a grade do launcher antes de medir.")
    return s["loop"]["busy_us"], s["kui"]["full"]


def measure(link):
    start, frames = snapshot(link)
    rc, out = link.exec("rescan")
    if rc:
        raise SystemExit(out)
    deadline = time.monotonic() + 12
    while time.monotonic() < deadline:
        time.sleep(0.1)
        if snapshot(link)[1] > frames:
            # O Kui contabiliza o quadro antes do fechamento do giro do OS.
            time.sleep(0.1)
            end, count = snapshot(link)
            if count != frames + 1 or end <= start:
                raise SystemExit("Janela invalida. Repita sem interagir com a tela.")
            return (end - start) / 1000
    raise SystemExit("Sem redesenho completo. Confira a tela e o launcher.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-p", dest="port", required=True, help="porta serial ou IP")
    parser.add_argument("-b", dest="baud", type=int, default=921600)
    args = parser.parse_args()
    link = celerctl.open_link(args)
    try:
        info = link.info()
        print(info["board"], info["version"], "API", info["api"])
        times = []
        for _ in range(5):
            time.sleep(0.6)
            times.append(measure(link))
            print(f"rescan + quadro: {times[-1]:.2f} ms")
        print(f"mediana: {statistics.median(times):.2f} ms")
    finally:
        link.close()


if __name__ == "__main__":
    main()
