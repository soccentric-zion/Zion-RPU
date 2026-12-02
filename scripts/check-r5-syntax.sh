#!/usr/bin/env bash
# Syntax/type check of the Cortex-R5F port with arm-none-eabi-gcc against the stub headers.
# usage: check-r5-syntax.sh <generated-schema-dir> <flatcc-include-dir>
# This does NOT link and does NOT use the real BSP: see app/xilinx_r5/stubs/README.md.
set -eu
GEN=${1:?generated headers dir}; FLATCC_INC=${2:?flatcc include dir}
HERE=$(cd "$(dirname "$0")/.." && pwd)
CC=${ARM_CC:-arm-none-eabi-gcc}
command -v "$CC" >/dev/null || { echo "SKIP: $CC not found"; exit 77; }
FLAGS="-mcpu=cortex-r5 -mfpu=vfpv3-d16 -mfloat-abi=hard -marm -std=gnu11 -Wall -Wextra -Wno-unused-parameter -fsyntax-only"
rc=0
for f in "$HERE"/app/xilinx_r5/src/*.c; do
    echo "CC  ${f#$HERE/}"
    $CC $FLAGS -DZL_IO_PERIOD_MIN_US=1000u -DZION_RPU_BUILD_ID=\"check\" \
        -I"$HERE/app/xilinx_r5/include" -I"$HERE/app/xilinx_r5/stubs" -I"$HERE/lib/include" \
        -isystem "$GEN" -isystem "$FLATCC_INC" "$f" || rc=1
done
exit $rc
