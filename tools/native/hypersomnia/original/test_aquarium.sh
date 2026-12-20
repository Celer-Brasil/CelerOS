#!/usr/bin/env bash
# Compara o fluxo dos cardumes com o modulo original ligado antes da biblioteca.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../../../.."
out=$PWD/build-hypersomnia/original
host=$out/host
src=build-hypersomnia/upstream/src
g++ -std=gnu++20 -O1 -Wno-changes-meaning -DHEADLESS=1 -DNDEBUG -DFORCE_DISABLE_STREFLOP=1 \
    -DFORCE_DISABLE_ENSURE=1 -ffunction-sections -fdata-sections -I"$out" -I"$src" -I"$src/3rdparty" \
    -c "$src/game/stateless_systems/movement_path_system.cpp" -o "$host/school_pc.o"
compare_school() {
    local name=$1
    shift
    g++ -std=gnu++20 -O2 -Wall -Wextra -Wl,--gc-sections -I"$out" -I"$src/3rdparty" \
        "$here/aquarium_test.cpp" "$@" "$host/libhypersomnia.a" "$out/lz4.o" -o "$host/$name"
    "$host/$name" "$out" "$host/$name.raw"
}
compare_school aquarium_pc "$host/school_pc.o"
compare_school aquarium_test
cmp "$host/aquarium_pc.raw" "$host/aquarium_test.raw"
echo "Aquarios, 3000 estados identicos ao sistema de movimento original"
