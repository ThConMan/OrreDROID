# Build the game's code for iPhone on Windows, with the tools Orre Launcher downloads (source this file).
#   MSYS=path to the launcher's msys64 folder
MSYS=${MSYS:-$(ls -d "$(cygpath -u "$APPDATA")"/colosseum-launcher/build-tools/windows-x64-*/msys64 | tail -1)}
export COLO_PORT=$(cygpath -m "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)")
export COLO_TARGET=ios COLO_GAME=${COLO_GAME:-colosseum} PYTHONUTF8=1
export COLO_CLANG="\"$(cygpath -m "$MSYS")/llvm-mingw/bin/clang-19.exe\"" COLO_CLANG_INC=$(cygpath -m "$MSYS")/llvm-mingw/lib/clang/19/include
export PATH=$MSYS/mingw64/bin:$PATH
