#!/bin/bash
# On a Mac: build the unsigned iPhone app, build/ios/OrreiOS-unsigned.ipa: the app (ios/app), Node, Orre Launcher
# (build/launcher-app) and each game as a framework. The games' code and the launcher come from tools/ios_pack.sh on the PC.
set -euo pipefail
cd "$(dirname "$0")/.."
export COLO_TARGET=ios
for f in build/ios build/xd-game/ios; do [ -f $f/report.json ] && [ -f $f/data.elf ] || { echo "unpack the games' objects first (tools/ios_pack.sh)" >&2; exit 1; }; done
[ -f build/launcher-app/games/games.json ] || { echo "no launcher (tools/ios_launcher.py)" >&2; exit 1; }
plutil -lint ios/Info.plist ios/framework.plist
D=$PWD/build/ios-deps
app=build/ios/Payload/OrreiOS.app
rm -rf build/ios/Payload build/ios/OrreiOS-unsigned.ipa && mkdir -p "$app/Frameworks"

# the app first: its errors are the quickest to see
node() {
    zip=build/nodejs-mobile.zip
    [ -f $zip ] || curl -fsSL -o $zip https://github.com/nodejs-mobile/nodejs-mobile/releases/download/v18.20.4/nodejs-mobile-v18.20.4-ios.zip
    echo "8c5ca3a0d1e38de7f182a5642593e82593b820efd375a14b3ecafc4bcfee620e  $zip" | shasum -a 256 -c - || return 1
    unzip -qo $zip 'NodeMobile.xcframework/ios-arm64/*' -d build/nodemobile
}
node
NODE=build/nodemobile/NodeMobile.xcframework/ios-arm64
failed=
xcrun --sdk iphoneos clang -arch arm64 -miphoneos-version-min=16.0 -O2 -g -fobjc-arc -fmodules -Wall -Wno-deprecated-declarations ios/app/OrreiOS.m -o "$app/OrreiOS" \
    -F"$NODE" -framework NodeMobile -framework UIKit -framework WebKit -framework UniformTypeIdentifiers -Wl,-rpath,@executable_path/Frameworks || failed="$failed the-app"

if ! bash tools/ios_deps.sh; then
    for game in colosseum xd; do COLO_GAME=$game python3 tools/ios_link.py host "$D" || true; done   # their errors too, while a Mac is at hand
    exit 1
fi
framework() {   # game, its framework's name, the generated files of the launcher's build
    to="$app/Frameworks/$2.framework"
    mkdir -p "$to"
    sed "s/NAME/$2/g" ios/framework.plist > "$to/Info.plist"
    COLO_GAME=$1 python3 tools/ios_link.py app "$3" "$D" "$PWD/$to/$2" || return 1
    cp "$to/$2" "build/ios/$2.symbols"   # (what a crash report's addresses are read with)
    strip -x "$to/$2"
}
framework colosseum Colosseum build/link-from-launcher || failed="$failed Colosseum"
framework xd GaleOfDarkness build/xd-game/from-pc || failed="$failed XD"
[ -z "$failed" ] || { echo "did not build:$failed" >&2; exit 1; }

rm -rf build/ios/OrreiOS.dSYM && mv "$app/OrreiOS.dSYM" build/ios/
cp -R "$NODE/NodeMobile.framework" "$app/Frameworks/"
rm -rf "$app/Frameworks/NodeMobile.framework/"{Headers,Modules}
cp -R build/launcher-app "$app/orre"
cp ios/Info.plist ios/icons/*.png "$app/"
strip -x "$app/OrreiOS"
strip -x "$app/Frameworks/NodeMobile.framework/NodeMobile"   # (a chat takes 30 MB)
for f in "$app"/Frameworks/*.framework; do codesign --force --sign - "$f"; done
codesign --force --sign - "$app"
(cd build/ios && zip -9qr OrreiOS-unsigned.ipa Payload)
du -sh "$app"/* "$app"/Frameworks/*
ls -l build/ios/OrreiOS-unsigned.ipa
