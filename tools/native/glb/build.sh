#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/../../.."
out=build-visor3d/Visor3D
mkdir -p "$out"
cp open_apps/projects/Visor3D/app/{app.json,main.js,glb.js,painel.js} "$out/"
python3 tools/native/build_core.py --target esp32s31 --io --video --swap \
    --include tools/native/c3d --src open_apps/projects/Visor3D/core.cpp --out "$out/visor.bin" --keep-elf build-visor3d/visor.elf
node tools/app_lint/lint.js "$out"
