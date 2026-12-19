"""Bancada do launcher: iniciar na primeira pagina, com ao menos duas paginas."""
import argparse
from pathlib import Path
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from celerctl import HostLink

WIDTH = 1024
ROW = 2 * WIDTH
TOP = 123  # sy(56) + sy(10)
BOTTOM = 548  # H - sy(28)
HOLD_MS = 2200


def capture(link):
    w, h, raw = link.screenshot()
    if (w, h) != (WIDTH, 600):
        raise SystemExit("Resolucao inesperada")
    return raw[TOP * ROW:BOTTOM * ROW], raw[BOTTOM * ROW:]


def compare(frame, expected, label):
    if frame != expected:
        i = next(k for k, (a, b) in enumerate(zip(frame, expected)) if a != b)
        raise SystemExit(f"{label} divergiu em x={i % ROW // 2}, y={TOP + i // ROW}")
    print(f"OK {label}", flush=True)


def move(link, start, offsets, left, right, forward):
    # Cada posicao fica imovel durante a leitura por faixas da USB.
    samples = [(True, start, 328, 0)]
    xs = [start - d if forward else start + d for d in offsets]
    samples.extend((True, x, 328, HOLD_MS if i else 180) for i, x in enumerate(xs))
    samples.append((False, 0, 0, HOLD_MS))
    t = time.monotonic()
    link.touch(samples)
    for i, d in enumerate(offsets):
        time.sleep(max(0, t + 0.85 + i * HOLD_MS / 1000 - time.monotonic()))
        grid, footer = capture(link)
        if time.monotonic() - t >= (i + 1) * HOLD_MS / 1000:
            raise SystemExit("Captura lenta demais para a pausa entre movimentos")
        off = 2 * (d if forward else WIDTH - d)
        expected = b"".join(left[0][r + off:r + ROW] + right[0][r:r + off]
                             for r in range(0, len(grid), ROW))
        compare(grid + footer, expected + (left if forward else right)[1],
                f"arrasto {start} -> {xs[i]}")
    time.sleep(max(0, t + 1.0 + len(xs) * HOLD_MS / 1000 - time.monotonic()))


def sweep(link, cycles):
    # Sem pausas para a USB ler pixels. Observar no vidro se o cabecalho
    # cruza a borda ou surge uma quebra horizontal entre linhas da grade.
    underruns = 0
    for i in range(2 * cycles):
        xs = (880, 815, 745, 680, 605, 540, 480, 410, 345, 280, 220, 150, 90, 45)
        samples = [(True, WIDTH - x if i % 2 else x, 328,
                    0 if j == 0 else 115 if j == 1 else 44) for j, x in enumerate(xs)]
        link.touch(samples + [(False, 0, 0, 90)])
        # ESP_EARLY_LOGE sai pela USB crua, fora do logcat. Ler apenas
        # depois do ACK e sem comandos em voo, antes do proximo gesto.
        deadline = time.monotonic() + 1.04
        raw = bytearray()
        while time.monotonic() < deadline:
            waiting = link.ser.in_waiting
            if waiting:
                raw.extend(link.ser.read(waiting))
            time.sleep(0.01)
        underruns += raw.count(b"LCD underrun")
    if underruns:
        raise SystemExit(f"LCD sem dados {underruns} vezes em {2 * cycles} arrastos")
    print("OK sem avisos de LCD underrun na USB")


def run(link, cycles):
    link.hello()
    if link.info()["board"] != "guition-s31" or link.stats()["js"]["active"]:
        raise SystemExit("Abrir o launcher da Guition S31 antes do teste")
    left = capture(link)
    link.touch([(True, 860, 328, 0), (True, 230, 328, 180), (False, 0, 0, 180)])
    time.sleep(1.3)
    right = capture(link)
    if left[1] == right[1]:
        raise SystemExit("Nao houve mudanca de pagina")
    move(link, 140, [189, 527, 342], left, right, False)
    compare(b"".join(capture(link)), b"".join(left), "volta para a primeira pagina")
    move(link, 860, [360, 596, 202], left, right, True)
    compare(b"".join(capture(link)), b"".join(left), "cancelamento abaixo de 1/4 da tela")
    # Volta rapida passando pela origem. Mesmo terminando dentro da celula
    # inicial, o release nao pode virar um tap e abrir o aplicativo.
    link.touch([(True, 430, 328, 0), (True, 174, 328, 140),
                (True, 444, 328, 130), (False, 0, 0, 110)])
    time.sleep(1.1)
    compare(b"".join(capture(link)), b"".join(left), "retorno rapido sem abrir app")
    link.touch([(True, 180, 328, 0), (True, 640, 328, 150), (False, 0, 0, 170)])
    time.sleep(1.1)
    compare(b"".join(capture(link)), b"".join(left), "limite da primeira pagina")
    if cycles:
        print("Observar o painel durante as trocas de pagina", flush=True)
        sweep(link, cycles)
        compare(b"".join(capture(link)), b"".join(left), f"apos {2 * cycles} arrastos")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("--cycles", type=int, default=0, help="idas e voltas para inspecao no painel")
    args = parser.parse_args()
    device = HostLink(args.port)
    try:
        run(device, args.cycles)
    finally:
        device.close()
