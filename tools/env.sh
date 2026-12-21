# The build's environment (sourced by build.sh; source it to run one step by hand).
# Sets P (this checkout), DECOMP, PY, JOBS, WIN, MAC and the COLO_* variables.
P=${P:-$COLO_PORT}; [ -n "$P" ] || { echo "env.sh: set P (or COLO_PORT) to the checkout first" >&2; return 1; }
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) WIN=1 ;; *) WIN= ;; esac
case "$(uname -s)" in Darwin) MAC=1 ;; *) MAC= ;; esac
mixed() { if [ -n "$WIN" ]; then cygpath -m "$1"; else echo "$1"; fi; }
P=$(mixed "$P")
# COLO_GAME: colosseum (the default) or xd; tools/game.py has the rest of what differs
case "${COLO_GAME:=colosseum}" in xd) GAME_ID=GXXE01 GAME_DECOMP=pkmn-xd ;; *) GAME_ID=GC6E01 GAME_DECOMP=pkmn-colosseum ;; esac
export COLO_GAME
# this game's build files (tools/game.py says the same): build/ for Colosseum, build/xd-game for XD
case "$COLO_GAME" in xd) GB=$P/build/xd-game ;; *) GB=$P/build ;; esac
DECOMP=$(mixed "${DECOMP:-$(dirname "$P")/$GAME_DECOMP}")
export COLO_PORT=$P DECOMP
PY=${PYTHON:-python3 -X utf8}
export PYTHON=$PY
JOBS=${JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}
if [ -n "$WIN" ]; then
    export COLO_TARGET=windows PYTHONUTF8=1
    # llvm-mingw's clang: it runs on every Windows MSYS2 does, where zig.exe needs Windows 8 or later
    if [ -z "$COLO_CLANG" ]; then
        L=llvm-mingw-20250114-msvcrt-x86_64
        if [ ! -x "$P/build/deps/$L/bin/clang-19.exe" ]; then
            mkdir -p "$P/build/deps"
            echo "downloading $L (its clang 19 compiles the game)"
            curl -fsSLo "$P/build/deps/llvm.zip" https://github.com/mstorsjo/llvm-mingw/releases/download/20250114/$L.zip
            (cd "$P/build/deps" &&
                echo "f63f9657ec5642f456e1788d9083b530d0424dcad7a9a96d92208f2eb98cbf33  llvm.zip" | sha256sum -c --quiet - &&
                unzip -q llvm.zip "$L/bin/*" "$L/lib/clang/*" && rm llvm.zip)
        fi
        export COLO_CLANG="\"$P/build/deps/$L/bin/clang-19.exe\"" COLO_CLANG_INC="$P/build/deps/$L/lib/clang/19/include"
    fi
elif [ -n "$MAC" ]; then
    # macOS: native for the Mac it builds on (COLO_ARCH: arm64 on Apple silicon, x86_64 on Intel, or
    # for Rosetta 2 on Apple silicon; host/macos.c). zig's clang 19 compiles the game (befix.py reads
    # its IR); Apple's clang the host; Homebrew's LLVM and lld link the game image.
    export COLO_ARCH=${COLO_ARCH:-$(uname -m)}
    if [ -z "$COLO_CLANG" ]; then
        case "$(uname -m)" in arm64) ZA=aarch64 ;; *) ZA=x86_64 ;; esac
        Z=$P/build/deps/zig-$ZA-macos-0.14.1
        if [ ! -x "$Z/zig" ]; then
            mkdir -p "$P/build/deps"
            echo "downloading zig 0.14.1 (its clang 19 compiles the game)"
            curl -fsSLo "$P/build/deps/zig.tar.xz" https://ziglang.org/download/0.14.1/zig-$ZA-macos-0.14.1.tar.xz
            (cd "$P/build/deps" && tar xf zig.tar.xz && rm zig.tar.xz)
        fi
        export COLO_CLANG="\"$Z/zig\" clang" COLO_CLANG_INC="$Z/lib/include"
    fi
    export MACOSX_DEPLOYMENT_TARGET=${MACOSX_DEPLOYMENT_TARGET:-11.0}
elif [ -z "$COLO_CLANG" ] && [ -x /mnt/10tbhdd/colosseum-port/colo-tools/clang ]; then
    export COLO_CLANG=/mnt/10tbhdd/colosseum-port/colo-tools/clang
    export COLO_CLANG_INC=/mnt/10tbhdd/colosseum-port/colo-tools/venv/lib/python3.12/site-packages/ziglang/lib/include
fi
