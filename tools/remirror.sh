#!/bin/sh
# Make the port's copy of the decomp (build/mirror) from the decomp alone: prep, the
# mechanical fixes, hand fixes, asm functions in C. Builds don't run this: they apply
# patches/pkmn-colosseum-port.patch (tools/decomp_patch.py). It is a starting point for
# moving the decomp's pin, and knows nothing of what was saved to that patch since.
#   COLO_PORT (default: this checkout), DECOMP (default: ../pkmn-colosseum)
set -e
P=${COLO_PORT:-$(cd "$(dirname "$0")/.." && pwd)}
D=${DECOMP:-$(dirname "$P")/pkmn-colosseum}
PY=${PYTHON:-python3 -X utf8}
NEW=$P/build/mirror.new
$PY -I "$P/tools/cflags.py"
rm -rf "$NEW"
# a tool's line of summary: through a pipe, its failure would go unseen
summary() { # head or tail, then the tool and its arguments
    pick=$1; shift
    $PY -I "$@" > "$NEW.out"
    $pick -1 "$NEW.out"
    rm -f "$NEW.out"
}
$PY -I "$P/tools/prep.py" "$D" "$NEW"
export COLO_MIRROR="$NEW"
rm -f "$P/build/unit_flags.json"
$PY -I "$P/tools/manual_fixes.py" > /dev/null
summary head "$P/tools/fixconf.py" "$P/build/units.json"
summary head "$P/tools/fixconf.py" "$P/build/units.json"
summary tail "$P/tools/relax_protos.py"
summary head "$P/tools/fixconf.py" "$P/build/units.json"
COLO_MIRROR="$NEW" $PY -I "$P/tools/apply_asm_c.py"
$PY -I "$P/tools/manual_fixes.py" > /dev/null   # again: some fixes repair what fixconf did
# paths inside the mirror tree are absolute in unit flags? (no: -D macros only)
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) U="cygpath -u" ;; *) U=echo ;; esac
# half a mirror would pass for a whole one in the next build
rsync -a --checksum --delete "$($U "$NEW")/" "$($U "$P/build/mirror")/" || { rm -rf "$P/build/mirror"; exit 1; }
rm -rf "$NEW"
$PY -c "
import json; b=json.load(open('$P/build/fixconf.json')); json.dump(sorted(b), open('$P/build/skip_units.json','w')); print('skipped units:', len(b))"
