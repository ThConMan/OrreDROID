#!/bin/sh
# Checks the touch controls (host/touch.c) on the PC without the game, and draws them: tools/touch_test.sh [folder for the pictures]
set -e
cd "$(dirname "$0")/.."
OUT=${1:-build/touch-test}
mkdir -p "$OUT"
gcc -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-function -ffunction-sections -fdata-sections -Wl,--gc-sections -I host -I ext/port_headers -I ext/inter -Wa,-Iext/inter \
    tools/touch_test.c host/hdfont.c -lm -o "$OUT/touch_test"
COLO_TOUCH=1 COLO_TOUCH_LAYOUT="$OUT/touch.txt" "$OUT/touch_test" "$OUT"
