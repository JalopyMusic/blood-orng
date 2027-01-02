#!/bin/sh
# Your window at three sizes, as build/pictures/*.png, and the words that do not fit.
# On a Mac it also tries the built plug-in: every knob with mouse, wheel and VoiceOver,
# automation, and a tone. For that it makes a window that is never shown, and nothing sounds.
set -eu
cd "$(dirname "$0")"
pkg=dualgain
. ./tools.sh
mkdir -p "$out/pictures"
blood build pictures.main --release --offline --frozen --db "$out/pictures-db" -o "$out/pictures/look"
fault=0
"$out/pictures/look" "$out/pictures" || fault=1
if test "$(uname -s)" = Darwin && test -d "$out/$pkg.vst3"; then
    "${BLOOD_CC:-clang}" -std=gnu11 -O1 -Ipkg/window/try pkg/window/try/try.m -framework AppKit -o "$out/pictures/try"
    "$out/pictures/try" "$out/$pkg.vst3" "$out/pictures/plug-in.png" no-meter || fault=1
fi
echo "Look at them yourself: $out/pictures"
exit $fault
