#!/usr/bin/env python3
"""Monta o conteudo LittleFS comum ao flash local e ao pacote de release."""

import argparse
import json
import re
import shutil
from pathlib import Path

import gen_boards

ROOT = Path(__file__).resolve().parent.parent
IGNORE = shutil.ignore_patterns(".dev", "test.js", "AGENTS.md", "README.md", "jsconfig.json", "*.d.ts")


def stage_data(board, stage, private=None, root=ROOT):
    """Copia somente os apps selecionados e os recursos que eles usam."""
    names = gen_boards.factory_apps(root, board, gen_boards.load(root)[board])
    sources = (root / "data", root / "boards" / board / "data")
    if any(stage.iterdir()):
        raise ValueError("a pasta de destino deve estar vazia")
    for name in names:
        rel = Path("apps") / name
        for base in sources:
            if (base / rel).is_dir():
                shutil.copytree(base / rel, stage / rel, dirs_exist_ok=True, ignore=IGNORE)

    # Apenas o flash local aceita conteudo extra, inclusive configuracao e
    # versoes privadas de modulos. Resolver as deps depois das sobreposicoes.
    if private:
        shutil.copytree(private, stage, dirs_exist_ok=True, ignore=IGNORE)

    def resource(rel):
        if (stage / rel).is_file():
            return
        for base in reversed(sources):
            if (base / rel).is_file():
                (stage / rel).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(base / rel, stage / rel)
                return
        raise ValueError(f"{board}: recurso ausente: {rel}")

    for manifest in stage.glob("apps/*/app.json"):
        app = manifest.parent
        meta = json.loads(manifest.read_text(encoding="utf-8"))
        icon = meta.get("icon")
        if icon and not (app / "icon.png").is_file() and not (app / "icon.bin").is_file():
            if not re.fullmatch(r"[\w.-]+", icon):
                raise ValueError(f"{app.name}: icone invalido: {icon}")
            resource(Path("icons") / (icon + ".png"))

        # deps.json ja inclui o fecho transitivo gerado por factory_deps.js.
        lock = app / "deps.json"
        deps = json.loads(lock.read_text(encoding="utf-8")) if lock.is_file() else {}
        for mod in meta.get("deps", {}):
            if mod not in deps:
                raise ValueError(f"{app.name}: falta {mod} em deps.json")
        for mod, version in deps.items():
            if not re.fullmatch(r"[\w-][\w.-]*", mod) or not re.fullmatch(r"\d+\.\d+\.\d+", version):
                raise ValueError(f"{app.name}: dependencia invalida: {mod}@{version}")
            resource(Path("modules") / mod / version / (mod + ".js"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("board", choices=gen_boards.load())
    parser.add_argument("stage", type=Path)
    parser.add_argument("--private", type=Path)
    args = parser.parse_args()
    try:
        stage_data(args.board, args.stage, args.private)
    except (OSError, ValueError) as error:
        parser.error(str(error))
