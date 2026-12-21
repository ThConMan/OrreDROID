#!/bin/bash
# On the PC: pack what tools/ios_objects.py made of each game, and Orre Launcher (tools/ios_launcher.py), for tools/ios_app.sh
# on a Mac. The result is compiled game code: keep it private.
set -euo pipefail
cd "$(dirname "$0")/.."
python3 tools/ios_launcher.py ../orre-launcher build/launcher-app 'colosseum=Colosseum.framework/Colosseum' 'xd=GaleOfDarkness.framework/GaleOfDarkness'
list=$(mktemp)
find build/ios/obj build/xd-game/ios/obj -name '*.o' ! -name '*.data.o' > "$list"
printf '%s\n' build/{ios,xd-game/ios}/{data.elf,report.json,fns.c} build/link-from-launcher/{fntab,stubs,rels}.c build/xd-game/from-pc/{fntab,stubs,rels}.c build/launcher-app >> "$list"
tar -czf build/ios-game.tar.gz -T "$list"
rm "$list"
ls -l build/ios-game.tar.gz
