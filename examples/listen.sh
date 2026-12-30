#!/bin/sh
# sh examples/listen.sh [--universal] [FILE.mid]
# Build Glint and Stairwell, play a tune or your MIDI file through both, write build/listen/open.wav.
# A second process reopens the saved knobs at another block size. Both WAVs must match.
set -eu
mode=native
if test "${1:-}" = --universal; then mode=universal; shift; fi
if test "$#" -gt 1; then echo "Usage: sh examples/listen.sh [--universal] [FILE.mid]" >&2; exit 2; fi
if test "$#" -eq 1; then
    test -f "$1" || { echo "No such file: $1" >&2; exit 2; }
    set -- "$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
fi
cd "$(dirname "$0")/.."
. ./tools.sh
stage=$(mktemp -d "$out/listen.XXXXXX")
for pkg in glint stairwell; do
    ENGINE_DB="$out/$pkg-db" sh pkg/vst3/edge/bundle.sh "$pkg" "music.jalopy.orng.$pkg" "$stage/$pkg" "$mode"
done
blood build listen.main --release --offline --frozen --db "$out/listen-db" -o "$stage/play"
for step in save open; do
    "$stage/play" "$step" "$stage/glint/glint.vst3" "$stage/stairwell/stairwell.vst3" "$stage" "$@"
done
cmp "$stage/save.wav" "$stage/open.wav"
if test -e "$out/listen"; then mv "$out/listen" "$stage/previous"; fi
mkdir "$out/listen"
mv "$stage/open.wav" "$stage/glint/glint.vst3" "$stage/stairwell/stairwell.vst3" "$out/listen/"
echo "Two processes, two block sizes, the same sound."
echo "Hear it: $out/listen/open.wav"
echo "Both plug-ins are beside it."
