#!/bin/sh
# Build the Linux port from a clean checkout, as CI does it (.gitlab-ci.yml), and package it.
#
# Fetches what the build reads besides this repository, at fixed commits: the decomp
# (pkmn-colosseum, its configure.py run for build.ninja) and, into a venv, ninja and zig's
# clang (the game code's compiler). No game files are needed: the REL layout comes from
# tools/rel_headers.json (tools/rels.py). Needs gcc/g++, cmake, git, python3 with venv,
# objcopy, rsync, SDL2's and EGL's development files.
#
#   COLO_CI_DEPS=dir   where the dependencies go (default build/ci-deps)
#   COLO_UNIT_CACHE=dir  what game units compile to (default the dependencies' unit-cache; empty for none)
#   JOBS=n             parallel jobs
#   COLO_GAME=xd       Pokémon XD instead (its decomp, Pokemon-XD-Decomp, at XD_DECOMP_REF; no game files either)
# Writes build/colosseum-linux-x86_64.tar.gz (XD: build/xd-linux-x86_64.tar.gz).
set -eu
P=$(cd "$(dirname "$0")/../.." && pwd)
DEPS=${COLO_CI_DEPS:-$P/build/ci-deps}

DECOMP_REPO=https://github.com/chasem-dev/pkmn-colosseum.git
DECOMP_REF=c2684d5dfc059603c7cb4c0063a9c383b5de8111
XD_DECOMP_REPO=https://github.com/chasem-dev/Pokemon-XD-Decomp.git
XD_DECOMP_REF=919b71308ac76bf788b5ad8b67c8f7830793eaf1
if [ "${COLO_GAME:-}" = xd ]; then GAME=xd DNAME=pkmn-xd; DECOMP_REPO=$XD_DECOMP_REPO DECOMP_REF=$XD_DECOMP_REF; else GAME=colosseum DNAME=pkmn-colosseum; fi
NINJA_VERSION=1.13.2
ZIG_VERSION=0.17.0   # the ziglang package: its clang compiles the game code

# a repository at one commit, shallow
fetch() {
    [ -d "$1/.git" ] || { git init -q "$1" && git -C "$1" remote add origin "$2"; }
    git -C "$1" fetch -q --depth 1 origin "$3"
    git -C "$1" checkout -q --force FETCH_HEAD
}
mkdir -p "$DEPS"
# its checkouts may belong to another user (a restored CI cache): git is to trust them, in this script only
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=safe.directory GIT_CONFIG_VALUE_0='*'
echo "== dependencies"
fetch "$DEPS/$DNAME" "$DECOMP_REPO" "$DECOMP_REF"
(cd "$DEPS/$DNAME" && python3 configure.py > /dev/null)   # build.ninja, which tools/colo-tools/manifest.py reads
[ -x "$DEPS/venv/bin/python" ] || python3 -m venv "$DEPS/venv"
"$DEPS/venv/bin/python" -m pip install -q "ninja==$NINJA_VERSION" "ziglang==$ZIG_VERSION"
Z=$("$DEPS/venv/bin/python" -c 'import os, ziglang; print(os.path.dirname(ziglang.__file__))')
echo "decomp $(git -C "$DEPS/$DNAME" rev-parse --short HEAD), $("$Z/zig" clang --version | head -1)"

echo "== build"
export PATH="$DEPS/venv/bin:$PATH"
export DECOMP="$DEPS/$DNAME" COLO_PORT="$P"
export COLO_CLANG="\"$Z/zig\" clang" COLO_CLANG_INC="$Z/lib/include"
export COLO_UNIT_CACHE="${COLO_UNIT_CACHE-$DEPS/unit-cache}"
"$P/build.sh"
# a reused entry gets a new time: without this each change to the tools would add to the cache for good
[ -z "$COLO_UNIT_CACHE" ] || find "$COLO_UNIT_CACHE" -type f -mtime +14 -delete

echo "== package"
OUT=$P/build/$GAME-linux-x86_64
rm -rf "$OUT" && mkdir -p "$OUT/build"
cp "$P/build/$GAME" "$OUT/build/"
cp "$P/run.sh" "$P/bindings.txt" "$P/README.md" "$OUT/"
mkdir -p "$OUT/licenses" && cp "$P/ext/inter/LICENSE.txt" "$OUT/licenses/Inter-OFL.txt"
cp "$P/ext/mgba/LICENSE" "$OUT/licenses/mGBA-MPL-2.0.txt"   # the GBA core (ext/mgba)
strip --strip-debug "$OUT/build/$GAME"
tar -C "$P/build" -czf "$OUT.tar.gz" "$GAME-linux-x86_64"
ls -l "$OUT.tar.gz"
# every library it needs is there (SDL2, EGL: the system's)
if ldd "$OUT/build/$GAME" | grep "not found"; then exit 1; fi
