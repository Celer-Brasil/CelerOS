#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
d=tools/native/farois
b=build-aoe
mkdir -p "$b/Farois"
export TMPDIR="$PWD/$b"
python3 "$d/art.py"
g++ -std=c++17 -Wall -Wextra -Werror -I"$b" -DHOST -O2 "$d/check.cpp" -o "$b/check"
(cd "$b"; ulimit -c 0; ./check)
cp "$d"/app/* "$b/Farois/"
python3 tools/native/build_core.py --target esp32s31 --src "$d/game.cpp" --include "$b" --out "$b/Farois/farois.bin" --keep-elf "$b/farois.elf"
if [[ -f tools/app_lint/lint.js ]]; then
    node tools/app_lint/lint.js "$b/Farois"
fi
python3 "$d/package.py"
