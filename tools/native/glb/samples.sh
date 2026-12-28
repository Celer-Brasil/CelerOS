#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
mkdir -p build-visor3d
node open_apps/projects/Visor3D/test_ui.js
g++ -Itools/native/c3d -O1 -g -std=c++17 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all \
    open_apps/projects/Visor3D/test.cpp -lpng -o build-visor3d/test
node open_apps/projects/Visor3D/test.js "$@" | build-visor3d/test
