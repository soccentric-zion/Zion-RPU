#!/usr/bin/env bash
# Cross-compile the portable library (lib/) for the Cortex-R5F and report code size.
# usage: check-arm-lib.sh <generated-schema-dir> <flatcc-include-dir>
set -eu
GEN=${1:?generated headers dir}; FLATCC_INC=${2:?flatcc include dir}
HERE=$(cd "$(dirname "$0")/.." && pwd)
CC=${ARM_CC:-arm-none-eabi-gcc}
command -v "$CC" >/dev/null || { echo "SKIP: $CC not found"; exit 77; }
OUT=$(mktemp -d "${TMPDIR:-/tmp}/zrpu-arm.XXXXXX"); trap 'rm -rf "$OUT"' EXIT
FLAGS="-mcpu=cortex-r5 -mfpu=vfpv3-d16 -mfloat-abi=hard -marm -std=gnu11 -Os -ffunction-sections -fdata-sections \
       -Wall -Wextra -Wconversion -Werror -DZL_IO_PERIOD_MIN_US=1000u"
for f in "$HERE"/lib/src/*.c "$HERE"/lib/src/ipc/*.c; do
    $CC $FLAGS -I"$HERE/lib/include" -isystem "$GEN" -isystem "$FLATCC_INC" -c "$f" -o "$OUT/$(basename "$f" .c).o"
done
echo "Cortex-R5F object sizes (text data bss):"
"${CC%gcc}size" "$OUT"/*.o
