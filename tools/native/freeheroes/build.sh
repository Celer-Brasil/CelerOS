#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
d=tools/native/freeheroes
b=build-freeheroes
mkdir -p "$b/FreeHeroes" "$b/scenes/v030"
# Versoes 0.2 guardavam esses arquivos dentro do app.
rm -f "$b/FreeHeroes/map.bin" "$b/FreeHeroes/city.bin"
export TMPDIR="$PWD/$b"
cxx=(g++ -std=c++17 -O2 -Wall -Wextra -Werror)
"${cxx[@]}" "$d/pack.cpp" -o "$b/pack" $(pkg-config --cflags --libs libpng freetype2)
cp "$d"/app/* "$b/FreeHeroes/"
python3 - "$d" "$b/FreeHeroes/credits.json" <<'PY'
from pathlib import Path
import json, sys
d = Path(sys.argv[1])
files = [d / "core/LICENSE", *sorted((d / "art").glob("*.txt"))]
Path(sys.argv[2]).write_text(json.dumps({p.name: p.read_text() for p in files}, ensure_ascii=False))
PY
(cd "$b"; ./pack)
"${cxx[@]}" -I"$b" "$d/check.cpp" -o "$b/check"
(cd "$b"; ulimit -c 0; ./check)
python3 tools/native/build_core.py --target esp32s31 --src "$d/game.cpp" --include "$b" --out "$b/FreeHeroes/battle.bin" --keep-elf "$b/battle.elf"
if command -v node >/dev/null; then node "$d/test_loader.js"; fi
if [[ -f tools/app_lint/lint.js ]]; then node tools/app_lint/lint.js "$b/FreeHeroes"; fi
