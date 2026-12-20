"""Confere os blocos de 90 passos do HCTiming na S31."""

import argparse
from pathlib import Path


def load(path, tag, count, frames_per_block):
    blocks = [{}] if tag == "HCSOLO " else [{}, {}]
    done = False
    for line in path.read_text(errors="replace").splitlines():
        _, marker, data = line.partition(tag)
        if not marker:
            continue
        if data.strip() == "OK":
            done = True
            continue
        if data.startswith("FALHA"):
            raise ValueError(data)
        mode, tick, setup, draw, wait, late, peak, signature, *cpu = map(int, data.split())
        if (
            mode not in range(len(blocks))
            or cpu not in ([], [0], [1])
            or not 0 <= late <= frames_per_block
            or min(setup, draw, wait, peak) < 0
        ):
            raise ValueError(line)
        item = (setup + draw + wait, late, peak, signature, setup, draw, wait, *cpu)
        # logcat --dump pode repetir amostras. Misturar duas partidas invalida o ensaio.
        if blocks[mode].setdefault(tick, item) != item:
            raise ValueError(f"{path} tem amostras conflitantes no passo {tick}")
    expected = set(range(90, 90 * count + 1, 90))
    if not done or any(set(series) != expected for series in blocks):
        raise ValueError(f"{path} incompleto")
    return blocks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument(
        "--solo", action="store_true", help="2700 passos com movimento e tiro"
    )
    modes.add_argument(
        "--minilab", action="store_true", help="540 passos de Desarme PC com Metropolis"
    )
    modes.add_argument(
        "--run",
        action="store_true",
        help="540 passos de Desarme PC 3 x 3 em Cyberaqua com movimento e tiro",
    )
    modes.add_argument(
        "--pace",
        action="store_true",
        help="540 passos em 432 quadros com recuperacao em Cyberaqua",
    )
    parser.add_argument("files", type=Path, nargs="+")
    args = parser.parse_args()
    if args.pace:
        tag, count, size = "HCPACE ", 6, 72
    elif args.run:
        tag, count, size = "HCRUN ", 6, 90
    elif args.minilab:
        tag, count, size = "HCMINI ", 6, 90
    elif args.solo:
        tag, count, size = "HCSOLO ", 30, 90
    else:
        tag, count, size = "HCTIME ", 12, 90
    frames = count * size
    budget = "33/66" if args.pace else "33"
    reference = {}
    for path in args.files:
        for mode, series in enumerate(load(path, tag, count, size)):
            for tick, (_, _, _, signature, *_) in series.items():
                if reference.setdefault(tick, signature) != signature:
                    raise ValueError(f"{path} fase {mode} divergiu no bloco ate {tick}")
            elapsed, late, peak, _, setup, paint, pending, *cpus = zip(*series.values(), strict=True)
            cpu = ",".join(map(str, sorted(set(cpus[0])))) if cpus else "?"
            print(
                path.name,
                f"CPU {cpu}",
                "paralelo" if mode else "sem desenho",
                f"media {sum(elapsed) / frames:.2f} ms, {sum(late)} acima de {budget} ms, pico {max(peak)} ms",
            )
            if (args.run or args.pace) and mode:
                print(
                    f"Envio apos bloco inicial {sum(setup) - series[90][4]} ms em {frames - size} quadros, "
                    f"tela {sum(paint) / frames:.2f} ms, espera {sum(pending) / frames:.2f} ms"
                )
            if args.solo:
                action = sum(data[0] for tick, data in series.items() if tick > 1980)
                print(f"Passos 1981 a 2700, media {action / 720:.2f} ms")
            if args.minilab:
                span, _, _, _, start, draw, wait, *_ = series[450]
                print(
                    f"Passos 361 a 450, media {span / 90:.2f} ms, "
                    f"inicio {start / 90:.2f}, tela {draw / 90:.2f}, espera {wait / 90:.2f}"
                )
    print(f"{count} blocos completos por fase")
    if len(args.files) > 1 or not args.solo:
        print("Resumos dos estados coincidem")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(str(error)) from None
