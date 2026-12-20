#!/usr/bin/env bash
# Gerar apos test.sh. Aplicativo de bancada separado do jogo.
set -euo pipefail
a=$(cd "$(dirname "$0")" && pwd)
cd "$a/../../../.."
o=$PWD/build-hypersomnia/original
r=$PWD/build-hypersomnia/upstream/src
dst="$o/HCTiming"
solo=false
mini=false
run=false
pace=false
test=timing
case "${1:-}" in
    --solo) solo=true ;;
    --minilab) mini=true ;;
    --run) run=true ;;
    --pace) run=true; pace=true ;;
    --water) test=water ;;
    --flash) test=flash ;;
    --open) test=startup ;;
    "") ;;
    *) echo "Uso: bash build_timing.sh [--solo|--minilab|--run|--pace|--open|--water|--flash]" >&2; exit 2 ;;
esac
mkdir -p "$dst"
sed 's/Hypersomnia Core/HyperCore Tempo/;s/celeros.hypercore/celeros.hctiming/' \
    "$o/touch/HyperCore/app.json" > "$dst/app.json"
sed "s/var solo = false, mini = false, run = false, pace = false;/var solo = $solo, mini = $mini, run = $run, pace = $pace;/" "$a/$test.js" > "$dst/main.js"
python3 tools/native/build_core.py --target esp32s31 --io --compact "core_$test" \
    --src "$a/$test.cpp" --src tools/native/runtime.c --src tools/native/hypersomnia/engine/lz4_rv.c \
    --include "$o" --include "$r/3rdparty" --out "$dst/core.bin"
node tools/app_lint/lint.js "$dst"
