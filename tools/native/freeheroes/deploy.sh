#!/usr/bin/env bash
# Instala os recursos antes do app. Cada push confere o CRC no cartao.
set -euo pipefail
cd "$(dirname "$0")/../../.."
port=${1:-/dev/ttyACM0}
ctl=(python3 tools/celerctl.py -p "$port")
bash tools/native/freeheroes/build.sh
for dir in /sd/freeheroes /sd/freeheroes/v030; do
    "${ctl[@]}" shell "mkdir $dir" || "${ctl[@]}" shell "ls $dir"
done
for file in build-freeheroes/scenes/v030/*.bin; do
    "${ctl[@]}" push "$file" "/sd/freeheroes/v030/${file##*/}"
done
"${ctl[@]}" apps install build-freeheroes/FreeHeroes --sd
