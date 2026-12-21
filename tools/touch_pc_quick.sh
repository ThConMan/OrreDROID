#!/bin/bash
# After tools/touch_pc.sh: only these host files again, and the link:   . tools/ios_env.sh; tools/touch_pc_quick.sh autosave card
set -e
cd "$(dirname "$0")/.."
P=$(pwd -W 2>/dev/null || pwd); X=$P/ext/sms_gx; OUT=$P/build/pc-touch
GAME=${GAME:-$(cygpath -m "$APPDATA")/colosseum-launcher/game}
for f in "$@"; do
    gcc -std=gnu11 -c -O2 -g -fno-strict-aliasing -Wall -Wno-unused-function -Wno-unused-variable -Wno-format-truncation -D_POSIX_THREAD_SAFE_FUNCTIONS=200112L -D_FILE_OFFSET_BITS=64 \
        -I$P/host -I$X/include -I$X/src -I$X/port_include -I$P/ext/port_headers/port_include -I$P/ext/dolphin_sdk/include -I$P/ext/port_headers -I$(cygpath -m "$(dirname "$(command -v gcc)")/..")/include/SDL2 host/$f.c -o "$OUT/$f.o"
done
# (a test game Windows is still closing keeps its file: out of the way)
rm -f "$OUT"/old-*.exe 2>/dev/null || true
mv "$OUT/colosseum-touch.exe" "$OUT/old-$$.exe" 2>/dev/null || true
(cd "$GAME" && g++ "@$OUT/cmd.rsp")
