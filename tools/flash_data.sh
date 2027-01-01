#!/usr/bin/env bash
# Gera a imagem LittleFS de data/ e grava na particao "littlefs".
# Uso: tools/flash_data.sh [smartdisplay|guition-s31|cyd|cyd-vspi|spotpear-dog|waveshare-watch|devkit|devkit-s3|esp32-cam] [PORTA]
# (PORTA default: /dev/ttyACM0 no spotpear-dog/waveshare-watch, /dev/ttyUSB0 nas outras)
# Requer ambiente ESP-IDF exportado (parttool via python do IDF).
set -euo pipefail

BOARD="${1:-smartdisplay}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

# Porta default por placa: o cao e o watch so tem o USB-Serial/JTAG nativo
# do S3 (/dev/ttyACM0); as outras usam conversor USB-serial (/dev/ttyUSB0).
# Com o default unico em ttyUSB0, "flash_data.sh spotpear-dog" gravava no
# OUTRO aparelho conectado (ex.: a SmartDisplay) sem erro nenhum.
case "$BOARD" in
  guition-s31|spotpear-dog|waveshare-watch) DEFAULT_PORT="/dev/ttyACM0" ;;
  *)            DEFAULT_PORT="/dev/ttyUSB0" ;;
esac
PORT="${2:-$DEFAULT_PORT}"
if [ ! -e "$PORT" ]; then
    echo "porta $PORT nao existe (passe a porta: $0 $BOARD /dev/ttyXXX)"; exit 1
fi
echo "placa: $BOARD  porta: $PORT"

case "$BOARD" in
  smartdisplay) PART_CSV="partitions_16MB_single.csv" ;;
  guition-s31|spotpear-dog|devkit-s3) PART_CSV="partitions_16MB.csv" ;;
  cyd)          PART_CSV="partitions_4MB_single.csv" ;;
  cyd-vspi|devkit) PART_CSV="partitions_4MB.csv" ;;
  esp32-cam)    PART_CSV="partitions_4MB_cam.csv" ;;
  waveshare-watch) PART_CSV="partitions_32MB.csv" ;;
  *) echo "board invalida: $BOARD (smartdisplay|guition-s31|cyd|cyd-vspi|spotpear-dog|waveshare-watch|devkit|devkit-s3|esp32-cam)"; exit 1 ;;
esac

# Tamanho vem do proprio CSV (fonte unica, sem duplicar valor aqui)
SIZE=$(awk -F',' '$1 ~ /^littlefs/ {gsub(/[[:space:]]/, "", $5); print $5}' "$ROOT/$PART_CSV")
if [ -z "$SIZE" ]; then echo "littlefs nao encontrada em $PART_CSV"; exit 1; fi
# Quem manda e a tabela gravada na placa: ha CYDs de dois slots (768 KB) e de
# slot unico (1408 KB) em uso, e a imagem tem de ter o tamanho da particao.
REAL=$(python "$IDF_PATH/components/partition_table/parttool.py" --port "$PORT" --quiet \
    get_partition_info --partition-name=littlefs --info size | tr -d '[:space:]' || true)
if [[ "$REAL" == 0x* && $((REAL)) -ne $((SIZE)) ]]; then
    echo "a placa tem a tabela antiga: littlefs de $((REAL / 1024)) KB (o padrao e $((SIZE / 1024)) KB)"
    SIZE="$REAL"
fi

# Mesma selecao de apps, icones e dependencias do pacote de release.
mkdir -p "$ROOT/build"
STAGE=$(mktemp -d "$ROOT/build/littlefs-stage-XXXXXX")
VERIFY=""
IMG=""
cleanup() {
    rm -rf "$STAGE"
    if [ -n "$VERIFY" ]; then rm -rf "$VERIFY"; fi
    if [ -n "$IMG" ]; then rm -f "$IMG"; fi
}
trap cleanup EXIT
EXTRA=()
if [ -n "${CELEROS_PRIVATE_DATA:-}" ]; then
    EXTRA=(--private "$CELEROS_PRIVATE_DATA")
fi
python3 "$ROOT/tools/factory_data.py" "$BOARD" "$STAGE" "${EXTRA[@]}"

# JS minificado na imagem: o hub ja publica/deploya minificado e o aparelho
# compila o mesmo codigo; aqui o ganho e de BLOCOS do LittleFS (um bloco de
# 4 KB por arquivo). Sem isso a CYD (768 KB) nao cabe desde o CelerKit 2.0.
if command -v node >/dev/null 2>&1; then
    node "$ROOT/tools/sdk/lib/minify_apps.js" "$STAGE" "$BOARD"
else
    echo "aviso: node ausente; JS da imagem sem minificar (a CYD pode nao caber)"
fi

IMG="$STAGE.img"
"$ROOT/tools/bin/mklittlefs.bin" -c "$STAGE" -s "$SIZE" "$IMG"
# O mklittlefs pode retornar sucesso quando falta espaco. Conferir todos
# os arquivos antes de substituir a particao da placa.
VERIFY=$(mktemp -d "$STAGE.verify.XXXXXX")
"$ROOT/tools/bin/mklittlefs.bin" -u "$VERIFY" -s "$SIZE" "$IMG" >/dev/null
diff -qr "$STAGE" "$VERIFY"
rm -rf "$VERIFY"; VERIFY=""
rm -rf "$STAGE"
python "$IDF_PATH/components/partition_table/parttool.py" \
    --port "$PORT" \
    write_partition --partition-name=littlefs --input "$IMG"
echo "OK: data/ gravado na particao littlefs ($BOARD, $SIZE bytes)"
rm -f "$IMG"; IMG=""
