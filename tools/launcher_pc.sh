#!/bin/bash
# Runs the phone's launcher on this PC, as the phone does: Node 18 without a JIT compiler. Open the address it prints.
#   launcher_pc.sh NODE18 FILES_FOLDER DATA_FOLDER BINARIES_FOLDER   (after ios_launcher.py made build/launcher-app)
set -euo pipefail
cd "$(dirname "$0")/.."
w() { cygpath -m "$1"; }
mkdir -p "$2" "$3"
export ORRE_LAUNCHER=$(w "$PWD/build/launcher-app/launcher") ORRE_GAMES=$(w "$PWD/build/launcher-app/games") ORRE_BINARIES=$(w "$4")
export ORRE_FILES=$(w "$2") ORRE_DATA=$(w "$3") ORRE_TOKEN=${ORRE_TOKEN:-0123456789abcdef} ORRE_PORT=${ORRE_PORT:-8391}
exec "$1" --jitless --require "$(w "$PWD/tools/ios_no_icu.js")" "$(w "$PWD/build/launcher-app/phone/start.js")"
