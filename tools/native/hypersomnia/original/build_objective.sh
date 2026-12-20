#!/usr/bin/env bash
# Gera somente o teste local da S31, sem instalar ou alterar o pacote do jogo.
set -euo pipefail
a=$(cd "$(dirname "$0")" && pwd)
cd "$a/../../../.."
o=$PWD/build-hypersomnia/original
r=$PWD/build-hypersomnia/upstream/src
d=tools/native/hypersomnia/engine
mkdir -p "$o/HCTest040"
sed 's/Hypersomnia Core/HyperCore Test/;s/celeros.hypercore/celeros.hctest040/' "$a/app/app.json" > "$o/HCTest040/app.json"
cp "$a/objective_test.js" "$o/HCTest040/main.js"
python3 tools/native/build_core.py --target esp32s31 --io --compact core_objective --src "$a/objective_test.cpp" --src tools/native/runtime.c --src "$d/lz4_rv.c" --include "$o" --include "$r/3rdparty" --out "$o/HCTest040/core.bin"
node tools/app_lint/lint.js "$o/HCTest040"
