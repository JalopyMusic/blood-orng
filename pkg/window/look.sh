#!/bin/sh
# Your window in seven states, as build/pictures/*.png, and what a hand finds wrong with it.
# On a Mac it also tries the built plug-in: every knob with mouse, wheel and VoiceOver,
# automation, and a tone. Nothing opens on the screen and nothing sounds.
# sh look.sh no-meter   for a window that shows nothing of the sound
set -eu
cd "$(dirname "$0")"
pkg=dualgain
. ./tools.sh
mkdir -p "$out/pictures"
blood build pictures.main --release --offline --frozen --db "$out/pictures-db" -o "$out/pictures/look"
fault=0
"$out/pictures/look" "$out/pictures" || fault=1
echo "Look at them yourself: $out/pictures"
if test "$(uname -s)" = Darwin && test -d "$out/$pkg.vst3"; then
    "${BLOOD_CC:-clang}" -std=gnu11 -O1 -Ipkg/window/try pkg/window/try/try.m -framework AppKit -o "$out/pictures/try"
    "$out/pictures/try" "$out/$pkg.vst3" "$out/pictures/plug-in.png" ${1:+"$1"} || fault=1
fi
exit $fault
