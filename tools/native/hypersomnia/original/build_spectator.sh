#!/usr/bin/env bash
# Gerar apos package.py. O teste de espectador nao integra o ZIP.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../../../.."
out=$PWD/build-hypersomnia/original
app=$out/touch/HyperCore
dest=$out/HCWatch
mkdir -p "$dest"
sed 's/Hypersomnia Core/HyperCore Camera/;s/celeros.hypercore/celeros.hcwatch/' "$app/app.json" > "$dest/app.json"
cp "$here/spectator_test.js" "$dest/main.js"
cp "$app/core.bin" "$dest/core.bin"
node tools/app_lint/lint.js "$dest"
