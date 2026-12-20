#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
b=build-freeheroes
up="$b/upstream"
rev=01537e2a8f529285c43ffbda567c188450b0edbd
if [[ ! -d "$up" ]]; then
    git init -q "$up"
    git -C "$up" fetch --depth 1 https://github.com/mapron/FreeHeroes.git "$rev"
    git -C "$up" checkout -q --detach FETCH_HEAD
fi
[[ "$(git -C "$up" rev-parse HEAD)" == "$rev" ]]
# Isola o caminho sem Qt, exportacao de DLL, profiler ou banco de criaturas.
stub="$b/stub"
mkdir -p "$stub/MernelPlatform"
echo '#define CORELOGIC_EXPORT' > "$stub/CoreLogicExport.hpp"
touch "$stub/MernelPlatform/Profiler.hpp"
cat > "$stub/LibraryMapBank.hpp" <<'STUB'
namespace Reference::Core {
enum class FieldLayout { Standard, Object, Churchyard1, Churchyard2, Ruins, Spit };
enum class FieldLayoutPos { None = -1, TR = 0, R, BR, BL, L, TL, T, B };
enum class ArtifactSlotType { BmShoot };
}
STUB
TMPDIR="$PWD/$b" g++ -std=c++20 -O2 -I"$stub" -I"$up/src/Core/Logic" -I"$up/src/Core/GameObjects" tools/native/freeheroes/compare.cpp -o "$b/compare"
"$b/compare"
