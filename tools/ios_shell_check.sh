#!/bin/bash
# On any computer: check ios/app/OrreiOS.m's code against stand-ins for Apple's headers (after tools/ios_link.py check made the C ones)
cd "$(dirname "$0")/.." && . tools/ios_env.sh
"$MSYS/llvm-mingw/bin/clang-19.exe" --target=arm64-apple-ios16.0 -fsyntax-only -ferror-limit=0 -fobjc-arc -Wall -Wno-objc-missing-super-calls -Wno-incomplete-implementation -Wno-nullability-completeness -nostdinc \
    -I tools/ios_check/objc -isystem build/ios/check-include -isystem "$COLO_CLANG_INC" ios/app/OrreiOS.m && echo "the app's code is fine"
