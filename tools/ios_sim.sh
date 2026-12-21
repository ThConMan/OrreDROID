#!/bin/bash
# On a Mac: run the app in the iPhone simulator, as far as it goes without a disc, with a picture of each step in build/sim-out:
#   1 it opens to the launcher   2 Play: the game's framework opens, with a window (host/ios.c, shell_test), goes to the launcher and
#     back, waits while another app is in front, and ends; the launcher goes on, closes, and opened again plays by itself
#     and it turns: upright, sideways and back, in the launcher and in the game (the simulator's phone itself stays upright)
#   3 Play with a disc that has no game on it (tools/blank_disc.py): the real game starts and says what it misses
#   4 the same for XD
# "ios_sim.sh xd" does step 4 alone.
set -uo pipefail
only=${1:-}
cd "$(dirname "$0")/.."
export COLO_TARGET=ios COLO_SIM=1
D=$PWD/build/sim-deps app=build/sim/OrreiOS.app out=$PWD/build/sim-out id=io.github.orre.colosseum
rm -rf build/sim "$out" && mkdir -p "$app/Frameworks/Colosseum.framework" "$out"
zip=build/nodejs-mobile.zip
[ -f $zip ] || curl -fsSL -o $zip https://github.com/nodejs-mobile/nodejs-mobile/releases/download/v18.20.4/nodejs-mobile-v18.20.4-ios.zip
echo "8c5ca3a0d1e38de7f182a5642593e82593b820efd375a14b3ecafc4bcfee620e  $zip" | shasum -a 256 -c - || exit 1
unzip -qo $zip -d build/nodemobile
NODE=$(ls -d build/nodemobile/NodeMobile.xcframework/*simulator*) && ls "$NODE" || exit 1
xcrun --sdk iphonesimulator clang -arch arm64 -mios-simulator-version-min=16.0 -O1 -fobjc-arc -fmodules -Wall -Wno-deprecated-declarations ios/app/OrreiOS.m -o "$app/OrreiOS" \
    -F"$NODE" -framework NodeMobile -framework UIKit -framework WebKit -framework UniformTypeIdentifiers -Wl,-rpath,@executable_path/Frameworks || exit 1
COLO_DEPS=$D bash tools/ios_deps.sh > "$out/deps.log" 2>&1 || { tail -60 "$out/deps.log"; exit 1; }
COLO_GAME=colosseum python3 tools/ios_link.py app build/link-from-launcher "$D" "$PWD/$app/Frameworks/Colosseum.framework/Colosseum" > "$out/link.log" 2>&1 || { tail -60 "$out/link.log"; exit 1; }
sed "s/NAME/Colosseum/g; s/iPhoneOS/iPhoneSimulator/" ios/framework.plist > "$app/Frameworks/Colosseum.framework/Info.plist"
mkdir -p "$app/Frameworks/GaleOfDarkness.framework"
COLO_GAME=xd python3 tools/ios_link.py app build/xd-game/from-pc "$D" "$PWD/$app/Frameworks/GaleOfDarkness.framework/GaleOfDarkness" > "$out/link-xd.log" 2>&1 || { tail -60 "$out/link-xd.log"; exit 1; }
sed "s/NAME/GaleOfDarkness/g; s/iPhoneOS/iPhoneSimulator/" ios/framework.plist > "$app/Frameworks/GaleOfDarkness.framework/Info.plist"
cp -R "$NODE/NodeMobile.framework" "$app/Frameworks/"
cp -R build/launcher-app "$app/orre"
sed "s/iPhoneOS/iPhoneSimulator/" ios/Info.plist > "$app/Info.plist"; cp ios/icons/*.png "$app/"
for f in "$app"/Frameworks/*.framework "$app"; do codesign --force --sign - "$f"; done

phone=$(xcrun simctl list devices available -j | python3 -c 'import json,sys
d = [(r, x["name"], x["udid"]) for r, l in json.load(sys.stdin)["devices"].items() if "iOS" in r for x in l if "iPhone" in x["name"] and "Pro" in x["name"] and "Max" not in x["name"]]
r, n, u = sorted(d)[-1]; print(n, r.split(".")[-1], file=sys.stderr); print(u)')
xcrun simctl boot "$phone"; xcrun simctl bootstatus "$phone" -b > /dev/null
xcrun simctl install "$phone" "$app" || exit 1
data() { xcrun simctl get_app_container "$phone" $id data; }
picture() { xcrun simctl io "$phone" screenshot "$out/$1.png" > /dev/null 2>&1; }
keep() { mkdir -p "$out/$1"; cp "$(data)"/Documents/*.txt "$out/$1/" 2>/dev/null; cp -R "$(data)/Documents/colo-port/crashes" "$out/$1/" 2>/dev/null; ls -R "$(data)/Documents" > "$out/$1/files.txt"; }
# call the launcher, as its page does: tell STEP CHANNEL [ARGUMENT]
tell() { node -e 'const { encode, decode } = require("./build/launcher-app/phone/codec.js");
fetch("http://127.0.0.1:47815/ipc/" + process.argv[1], { method: "POST", headers: { cookie: "orre=simulator" }, body: encode(process.argv.slice(2)) }).then(async r => console.log(process.argv[1], r.status, JSON.stringify(decode(new Uint8Array(await r.arrayBuffer()))).slice(0, 400))).catch(e => console.log(process.argv[1] + ": the app closed,", e.message))' "${@:2}" >> "$out/$1.txt" 2>&1; }
turn() { node -e 'const { encode } = require("./build/launcher-app/phone/codec.js");
fetch("http://127.0.0.1:47815/ipc/orre:screen", { method: "POST", headers: { cookie: "orre=simulator" }, body: encode([process.argv[1]]) }).then(r => console.log("turned", process.argv[1], r.status))' "$1"; sleep 3; }
play() { tell "$1" launch-game & }
start() { env SIMCTL_CHILD_ORRE_TOKEN=simulator "$@" xcrun simctl launch --terminate-running-process "$phone" $id; }
running() { xcrun simctl spawn "$phone" launchctl list | grep $id > /dev/null && echo "$1: still running" || echo "$1: closed"; }

if [ "$only" != xd ]; then
start; sleep 5; picture 1-opening; sleep 14; picture 1-launcher
turn sideways; picture 1-sideways; turn upright; picture 1-upright; turn sideways; keep 1; running 1
python3 tools/blank_disc.py "$(data)/Documents/Stand-in.iso"
# the stand-in for the game goes to the launcher after 2 seconds, and ends 23 after it is back
start SIMCTL_CHILD_COLO_SHELL_TEST=1; sleep 14; picture 2-launcher; play 2-play
sleep 9; picture 2-a-paused; tell 2-steps orre:game; turn upright; picture 2-a-upright; tell 2-steps orre:back; sleep 2; picture 2-b-back
turn sideways; picture 2-b-sideways; turn auto; picture 2-b-upright
xcrun simctl launch "$phone" com.apple.Preferences > /dev/null; sleep 7; picture 2-c-away
xcrun simctl launch "$phone" $id > /dev/null; sleep 3; picture 2-d-in-front; running 2-playing
sleep 28; running 2-ended; picture 2-e-ended; tell 2-steps orre:game; tell 2-steps launch-game
xcrun simctl launch "$phone" com.apple.Preferences > /dev/null; sleep 7; xcrun simctl launch "$phone" $id > /dev/null; sleep 3; tell 2-steps orre:models; picture 2-f-launcher-in-front
tell 2-steps orre:close; sleep 3; running 2-closed; picture 2-g-closed; keep 2
# opened again, it plays by itself
start SIMCTL_CHILD_COLO_SHELL_TEST=1; sleep 26; picture 2-h-by-itself; tell 2-steps orre:game; keep 2-again
start; sleep 12; play 3-play; sleep 4; picture 3-game; sleep 8; running 3; keep 3
rm -f "$(data)/Documents/Stand-in.iso"; rm -rf "$(data)/Documents/colo-port/crashes"
fi
mkdir -p "$(data)/Documents"; python3 tools/blank_disc.py "$(data)/Documents/Stand-in XD.iso" GXXE01
start; sleep 19; tell 4-steps select-game xd; sleep 2; picture 4-launcher; play 4-play; sleep 4; picture 4-game; sleep 8; running 4; keep 4
cp ~/Library/Logs/DiagnosticReports/*OrreiOS* "$out/" 2>/dev/null
for f in "$out"/*/*.txt "$out"/*-play.txt "$out"/[24]-steps.txt; do echo "=== $f"; head -c 5000 "$f"; done
ls -R "$out"
