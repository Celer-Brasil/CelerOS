#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../../../.."
out=$PWD/build-hypersomnia/original
export PYTHONDONTWRITEBYTECODE=1
node "$here/touch_test.js"
node "$here/hid_test.js"
node "$here/pacing_test.js"
python3 "$here/package.py"
HYPER_HOST=1 python3 "$here/build.py"
if [[ ${HYPER_NO_WAYGRID:-0} != 1 ]]; then
    g++ -std=gnu++20 -O2 -DHEADLESS=1 -DFORCE_DISABLE_STREFLOP=1 -DFORCE_DISABLE_ENSURE=1 \
        -I"$out" -Ibuild-hypersomnia/upstream/src \
        -Ibuild-hypersomnia/upstream/src/3rdparty "$here/waypoint_grid_test.cpp" -o "$out/host/waypoint_grid_test"
    "$out/host/waypoint_grid_test"
fi
bash "$here/test_aquarium.sh"
for test in probe shop_test magic_test objective_test gungame_test matrix match_test feed_test spectator_test; do
    g++ -std=gnu++20 -O2 -Wall -Wextra -Wl,--gc-sections -I"$out" -Ibuild-hypersomnia/upstream/src/3rdparty \
        "$here/$test.cpp" "$out/host/libhypersomnia.a" "$out/lz4.o" -o "$out/host/$test"
    "$out/host/$test" "$out"
done
# A inspecao do mundo usa as mesmas definicoes do servico em service.cpp.
src=build-hypersomnia/upstream/src
for test in geometry_test belt_test; do
    g++ -std=gnu++20 -O1 -Wno-changes-meaning -DHEADLESS=1 -DBUILD_TEST_SCENES=1 -DFORCE_DISABLE_STREFLOP=1 \
        -DFORCE_DISABLE_ENSURE=1 -DNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections \
        -I"$out" -I"$src" -I"$src/3rdparty" "$here/$test.cpp" \
        "$out/host/libhypersomnia.a" "$out/lz4.o" -o "$out/host/$test"
    "$out/host/$test" "$out"
done
