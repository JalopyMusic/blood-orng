#!/bin/sh
# Apple silicon, offscreen. Supply a new absolute folder. No audio device.
set -eu
cd "$(dirname "$0")/../.."
case "${1:-}" in /*) work=$1 ;; *) exit 2 ;; esac
mkdir "$work"
. ./tools.sh
if command -v node >/dev/null; then node tests/web/bridge.js; fi
ORNG_WEB=examples/duet/web sh pkg/vst3/edge/bundle.sh duet org.example.duet "$work/build"
bundle="$work/build/duet.vst3"
clang -std=gnu11 -Wall -Wextra -Werror -O2 tests/web/host.m -framework WebKit -framework AppKit -rdynamic -o "$work/host"
"$work/host" "$bundle" exercise
"$work/host" "$bundle" policy
"$work/host" "$bundle" failure
"$work/host" "$bundle" deadline
python3 -IB tests/web/offline.py "$work/host" "$bundle" offline
"$work/host" "$bundle" cost
python3 -IB tests/web/memory.py "$work/host" "$bundle" memory 20
# Check the adapter itself as well as our host. The installed bundle stays intact.
cp -R "$bundle" "$work/checked.vst3"
checked="$work/checked.vst3"
set -- -fsanitize=address,undefined -fno-sanitize-recover=undefined -g -O1
clang "$@" -fobjc-arc -dynamiclib -fvisibility=hidden -mmacosx-version-min=13.0 -DPage=OwbTest_Duet \
    pkg/web/mac.m -framework AppKit -framework WebKit -o "$checked/Contents/Frameworks/owb.dylib"
codesign --force --sign - "$checked/Contents/Frameworks/owb.dylib"
codesign --force --sign - "$checked"
clang "$@" -std=gnu11 tests/web/host.m -framework WebKit -framework AppKit -rdynamic -o "$work/check"
"$work/check" "$checked" race
python3 -IB tests/web/faults.py "$work"
