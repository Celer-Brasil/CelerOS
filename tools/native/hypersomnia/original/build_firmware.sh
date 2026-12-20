#!/usr/bin/env bash
set -eu
repo=$(cd "$(dirname "$0")/../../../.." && pwd)
export PYTHONDONTWRITEBYTECODE=1
idf="${HYPER_IDF:-$HOME/esp/v6.2-beta1/esp-idf}"
source "$idf/export.sh" >/dev/null
cd "$repo"
python3 tools/native/hypersomnia/original/build.py
python3 tools/native/hypersomnia/original/firmware.py
cd build-hypersomnia/original/firmware
export IDF_TARGET=esp32s31
idf.py -B build62 -DIDF_TARGET=esp32s31 -DCELEROS_BOARD=guition-s31 \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/guition-s31/sdkconfig.defaults;boards/guition-s31/sdkconfig.audio;boards/guition-s31/sdkconfig.clrn" reconfigure
ninja -C build62 -j "${JOBS:-7}" app
