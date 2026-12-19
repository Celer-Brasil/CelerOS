#!/usr/bin/env python3
"""Confere se os build*/sdkconfig da bancada seguem os sdkconfig.defaults.

O ESP-IDF so aplica um default NOVO a um sdkconfig que ainda nao tem a
chave: mudar um valor em sdkconfig.defaults (ou boards/<b>/sdkconfig.defaults)
nao chega a um build dir que ja existe. Foi assim que a receita de RAM
(pilha da main 32 -> 24 KB) ficou de fora do relogio e do cao na bancada
enquanto o CI (build limpo) a tinha (2026-10-08).

Para cada build*/ com CMakeCache.txt: le CELEROS_BOARD, junta
sdkconfig.defaults + boards/<placa>/sdkconfig.defaults (a placa vence) e
compara cada chave declarada com o sdkconfig do build. O carimbo
CONFIG_CELEROS_SDKCONFIG_BOARD (6dcc17df) tem diagnostico proprio: ausente =
sdkconfig anterior ao commit (o reconfigure o adota sozinho); de outra placa =
exatamente o caso do 4848 sem toque (TinyUSB tomou o GPIO19 do GT911). Sai
com 1 se houver divergencia.

    python3 tools/sdkconfig_check.py            # todos os build*/
    python3 tools/sdkconfig_check.py build-dog  # so esse

Corrigir: apague o build*/sdkconfig (o configure o regenera dos defaults) ou
edite a linha no sdkconfig do build.
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LINE = re.compile(r"^(CONFIG_[A-Za-z0-9_]+)=(.*)$")
UNSET = re.compile(r"^# (CONFIG_[A-Za-z0-9_]+) is not set$")
# Carimbo da placa gravado pelo boards/<b>/sdkconfig.defaults (6dcc17df); o
# main/CMakeLists.txt recusa o configure quando ele nao bate com CELEROS_BOARD.
STAMP = "CONFIG_CELEROS_SDKCONFIG_BOARD"


def unquote(val):
    return val.strip('"')


def parse(path):
    """chave -> valor ('n' para 'is not set')."""
    out = {}
    if not path.is_file():
        return out
    for raw in path.read_text(errors="replace").splitlines():
        line = raw.strip()
        m = LINE.match(line)
        if m:
            out[m.group(1)] = m.group(2)
            continue
        m = UNSET.match(line)
        if m:
            out[m.group(1)] = "n"
    return out


def board_of(build):
    """CELEROS_BOARD do CMakeCache (None se o dir nao foi configurado por este
    projeto). Era "smartdisplay" quando a chave faltava — chute que reportava
    divergencia contra os defaults da placa ERRADA num dir estranho."""
    cache = build / "CMakeCache.txt"
    if not cache.is_file():
        return None
    m = re.search(r"^CELEROS_BOARD:\w+=(.+)$", cache.read_text(errors="replace"), re.M)
    return m.group(1).strip() if m else None


def check(build):
    board = board_of(build)
    if board is None:
        return None
    # A origem da chave importa: uma chave escrita no defaults DA PLACA e que
    # o kconfig ignorou foi um pedido explicito para ESTE alvo que nao valeu
    # (o caso do CONFIG_LV_USE_BTNMATRIX do LVGL 8 sobrevivendo ao 9). No
    # defaults da RAIZ a mesma coisa e esperada: ele carrega opcoes de todas
    # as placas e o kconfig de um alvo nao conhece as dos outros.
    root_defaults = parse(ROOT / "sdkconfig.defaults")
    folder = ROOT / "boards" / board
    board_defaults = parse(folder / "sdkconfig.defaults")
    # O perfil e uma escolha explicita do build. Conferir tambem as
    # chaves do overlay, sem inferir o perfil do sdkconfig a validar.
    cache = (build / "CMakeCache.txt").read_text(errors="replace")
    sources = re.search(r"^SDKCONFIG_DEFAULTS:\w+=(.+)$", cache, re.M)
    audio = folder / "sdkconfig.audio"
    if sources and audio.is_file() and any(
        (ROOT / path).resolve() == audio.resolve()
        for path in sources.group(1).strip().split(";")
    ):
        overlay = parse(audio)
        if overlay.get("CONFIG_BT_NIMBLE_ENABLED") == "n":
            # Sem NimBLE, o Kconfig oculta os subitens do host padrao.
            board_defaults = {k: v for k, v in board_defaults.items()
                              if not k.startswith("CONFIG_BT_NIMBLE_")}
        board_defaults.update(overlay)
    want = dict(root_defaults)
    want.update(board_defaults)
    have = parse(build / "sdkconfig")
    if not have:
        return None
    diffs = []
    unknown = []        # nao existe neste IDF/alvo, vindo do defaults da raiz
    dead_board = []     # nao existe neste IDF/alvo, vindo do defaults DA PLACA
    for key, val in sorted(want.items()):
        if key == STAMP:
            continue  # diagnostico proprio, devolvido a parte
        if key not in have:
            # nem "=..." nem "is not set": a opcao nao existe neste IDF/alvo
            # (renomeada ou de outro chip). No defaults da PLACA so reprova
            # quando havia um PEDIDO de verdade (=y, um numero, uma string):
            # um "# CONFIG_X is not set" de simbolo inexistente e sujeira
            # inofensiva e nao pode derrubar o CI de todas as placas.
            if key in board_defaults:
                if val != "n":
                    dead_board.append(key)
                else:
                    unknown.append(key)
            else:
                unknown.append(key)
            continue
        if have[key] != val:
            diffs.append((key, val, have[key]))
    # Carimbo: None = sdkconfig anterior ao 6dcc17df (o reconfigure o adota
    # sozinho — a divergencia de verdade esta nas chaves de cima). Preenchido
    # com outra placa = o caso do 4848 sem toque: nao confiar no conteudo.
    stamp = have.get(STAMP)
    return board, diffs, unknown, (unquote(stamp) if stamp is not None else None), dead_board


def main(args):
    builds = [ROOT / a for a in args] if args else sorted(ROOT.glob("build*/"))
    bad = 0
    for b in builds:
        r = check(b)
        if r is None:
            continue
        board, diffs, unknown, stamp, dead_board = r
        if unknown:
            print("%-16s %-16s aviso: chave(s) que o IDF nao conhece: %s" % (b.name, board, ", ".join(unknown)))
        if dead_board:
            # o build dir pode estar VELHO (o defaults mudou depois dele): a
            # chave nem chegou a ser vista pelo kconfig. So reprova quando o
            # sdkconfig do build e posterior ao defaults — senao o gate
            # acusaria todo mundo que nao apagou o build depois deste commit.
            try:
                novo = (ROOT / "boards" / board / "sdkconfig.defaults").stat().st_mtime
                velho = (b / "sdkconfig").stat().st_mtime
            except OSError:
                novo = velho = 0
            if velho >= novo:
                bad += 1
                print("%-16s %-16s CHAVE MORTA no defaults da placa: %s — o "
                      "kconfig desta versao nao conhece o simbolo e a opcao "
                      "simplesmente nao vale (typo ou nome de outra versao do "
                      "componente)." % (b.name, board, ", ".join(dead_board)))
            else:
                print("%-16s %-16s aviso: chave(s) do defaults da placa que o "
                      "IDF nao conhece: %s (sdkconfig do build e anterior ao "
                      "defaults: apague-o e reconfigure para confirmar)"
                      % (b.name, board, ", ".join(dead_board)))
        if stamp is not None and stamp != board:
            bad += 1
            print("%-16s %-16s CARIMBO de outra placa: '%s' != '%s' — sdkconfig "
                  "estrangeiro (o caso do 4848 sem toque: o TinyUSB toma o "
                  "GPIO19 do GT911). Apague o %s/sdkconfig."
                  % (b.name, board, stamp, board, b.name))
            if diffs:
                print("    + %d divergencia(s) alem do carimbo:" % len(diffs))
                for key, val, got in diffs:
                    print("        %s: defaults=%s build=%s" % (key, val, got))
            continue
        if stamp is None:
            print("%-16s %-16s aviso: sdkconfig anterior ao carimbo de 6dcc17df "
                  "(o reconfigure adota '%s' sozinho; divergencias de baixo "
                  "podem ser heranca de outra placa)" % (b.name, board, board))
        if not diffs:
            print("%-16s %-16s ok" % (b.name, board))
            continue
        bad += 1
        print("%-16s %-16s %d divergencia(s) com os defaults:" % (b.name, board, len(diffs)))
        for key, val, got in diffs:
            print("    %s: defaults=%s build=%s" % (key, val, got))
    if bad:
        print("\ncorrija apagando o <build>/sdkconfig (regenera dos defaults) ou editando a linha")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
