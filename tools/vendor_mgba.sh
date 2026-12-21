#!/bin/sh
# Refresh ext/mgba from mGBA's repository at a fixed commit, keeping only what the port's GBA
# (host/gba.c, ext/gba_link) builds: the core library's sources, headers and CMake files. The
# frontends, documentation, resources and the bundled third-party libraries it doesn't use are
# left out. Dolphin's Integrated GBA is built from the same commit.
#   tools/vendor_mgba.sh [commit]
set -eu
P=$(cd "$(dirname "$0")/.." && pwd)
COMMIT=${1:-0b40863f64d0940f333fa1c638e75f86f8a26a33}
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
curl -fsSL -o "$T/mgba.tar.gz" "https://codeload.github.com/mgba-emu/mgba/tar.gz/$COMMIT"
tar -xzf "$T/mgba.tar.gz" -C "$T"
S=$T/mgba-$COMMIT
D=$P/ext/mgba
rm -rf "$D"
mkdir -p "$D/src/platform" "$D/src/third-party"
cp -a "$S/CMakeLists.txt" "$S/version.cmake" "$S/LICENSE" "$S/README.md" "$S/CHANGES" "$S/include" "$D/"   # README.md: CPack reads it
# CHANGES: on Windows with unix2dos on PATH, mGBA's CMakeLists names it as a source, and configure stops without it.
for d in arm core feature gb gba sm83 util debugger script tools; do cp -a "$S/src/$d" "$D/src/"; done
for d in cmake posix windows test; do cp -a "$S/src/platform/$d" "$D/src/platform/"; done
cp -a "$S/src/third-party/inih" "$D/src/third-party/"
# Not README.port.md: with markdown, kramdown or pandoc installed, mGBA makes a target for each README*.md
# named without its extensions, and README.port.md would be a second "README".
cat > "$D/PORT.md" <<EOF
# mGBA, for the port's GBA

[mGBA](https://mgba.io) at commit \`$COMMIT\`, by Vicki Pfau and its contributors, under the
Mozilla Public License 2.0 (\`LICENSE\`). The port builds its GBA core library from it
(\`ext/gba_link\`); \`tools/vendor_mgba.sh\` writes this folder again from that commit.

Only the core library's sources are kept: \`src/platform\` keeps \`cmake\`, \`posix\`, \`windows\` and \`test\`,
\`src/third-party\` keeps \`inih\`, and \`res\`, \`doc\`, \`cinema\` and the frontends are left out. No file
is changed.
EOF
echo "ext/mgba: mGBA $COMMIT, $(find "$D" -type f | wc -l) files"
