"""Mede janelas de 3 s em capturas consecutivas de logcat --dump da mesma partida."""

import argparse
from pathlib import Path
import re
from statistics import mean, median

COLUMNS = ("passos", "fps", "espera", "tela", "duplos", "personagens", "x")


def collect(paths):
    start = None
    rows = {}
    for path in paths:
        lines = path.read_text(errors="replace").splitlines()
        # O inicio de uma captura pode incluir restos da partida anterior.
        for i, line in reversed(list(enumerate(lines))):
            if "HyperCore arena_mode " not in line:
                continue
            header = line.split("HyperCore ", 1)[1]
            if start is not None and start != header:
                raise ValueError(f"{path} mudou de partida")
            start = header
            lines = lines[i + 1 :]
            break
        if start is None:
            raise ValueError(f"{path} sem inicio da partida")
        samples = []
        timing = None
        for line in lines:
            if "HyperCore ms " in line:
                timing = line
            elif timing and "HyperCore fps=" in line:
                fields = dict(re.findall(r"(\w+)=(-?\d+)", timing + " " + line))
                samples.append({key: int(fields[key]) for key in COLUMNS})
                timing = None
        if not samples:
            raise ValueError(f"{path} sem amostras completas")
        # As capturas devem se sobrepor. Nao interpolar janelas perdidas.
        if rows and samples[0]["passos"] not in rows:
            raise ValueError(f"{path} sem sobreposicao")
        for i, row in enumerate(samples):
            tick = row["passos"]
            if i and tick <= samples[i - 1]["passos"]:
                raise ValueError(f"{path} passos fora de ordem")
            if tick in rows:
                if rows[tick] != row:
                    raise ValueError(f"{path} divergiu no passo {tick}")
            elif rows and tick < next(reversed(rows)):
                raise ValueError(f"{path} fora de ordem")
            else:
                rows[tick] = row
    return start, list(rows.values())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="+", type=Path)
    parser.add_argument("-n", type=int, default=21, help="primeiras janelas a medir")
    args = parser.parse_args()
    start, rows = collect(args.files)
    if not 1 <= args.n <= len(rows):
        parser.error(f"disponiveis {len(rows)} janelas")
    rows = rows[: args.n]
    print(start)
    print("janela", *rows[0])
    for i, row in enumerate(rows, 1):
        print(i, *row.values())
    screen = [row["tela"] for row in rows]
    recovered = sum(row["duplos"] for row in rows)
    print(
        f"Tela media {mean(screen):.2f} ms por quadro, mediana {median(screen)} ms,"
        f" {recovered} quadros com dois passos"
    )
    fps = [row["fps"] for row in rows]
    print(
        f"FPS media {mean(fps):.2f} mediana {median(fps)} faixa {min(fps)} a {max(fps)}"
    )


if __name__ == "__main__":
    main()
