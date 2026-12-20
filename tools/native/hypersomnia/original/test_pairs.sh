#!/usr/bin/env bash
# Rodar depois de test.sh. As duas compilacoes usam a mesma configuracao do host.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../../../.."
out=$PWD/build-hypersomnia/original
export PYTHONDONTWRITEBYTECODE=1 HYPER_HOST=1 HYPER_NO_TREE=0
case "${1:-}" in
    --rays) option=HYPER_NO_RAY_INDEX; export HYPER_VALIDATE_INDEX=1 ;;
    "") option=HYPER_NO_EARLY_PAIRS ;;
    *) echo "Uso: bash test_pairs.sh [--rays]" >&2; exit 2 ;;
esac
ref=$(mktemp "$out/pares.XXXXXXXX")
trap 'rm -f "$ref"' EXIT
for stage in gravar comparar; do
    if [[ "$stage" == gravar ]]; then
        env "$option=1" python3 "$here/build.py"
    else
        env "$option=0" python3 "$here/build.py"
    fi
    g++ -std=gnu++20 -O2 -Wall -Wextra -Wl,--gc-sections -I"$out" -Ibuild-hypersomnia/upstream/src/3rdparty \
        "$here/pairs_test.cpp" "$out/host/libhypersomnia.a" "$out/lz4.o" -o "$out/host/pairs_test"
    "$out/host/pairs_test" "$out" "$stage" "$ref"
done
if [[ "$option" == HYPER_NO_RAY_INDEX ]]; then
    src=build-hypersomnia/upstream/src
    g++ -std=gnu++20 -O2 -pthread -Wl,--gc-sections -DHEADLESS=1 -DFORCE_DISABLE_STREFLOP=1 \
        -DFORCE_DISABLE_ENSURE=1 -DHYPER_VALIDATE_INDEX -Wno-changes-meaning -I"$out" -I"$src" -I"$src/3rdparty" \
        "$here/ray_index_test.cpp" "$out/host/libhypersomnia.a" -o "$out/host/ray_index_test"
    "$out/host/ray_index_test"
fi
