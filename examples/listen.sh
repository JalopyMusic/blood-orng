#!/bin/sh
# Build Glint and Stairwell, play a tune through both and write build/listen/open.wav.
# A second process reopens the saved knobs at another block size. Both WAVs must match.
set -eu
cd "$(dirname "$0")/.."
. ./tools.sh
stage=$(mktemp -d "$out/listen.XXXXXX")
for pkg in glint stairwell; do
    ENGINE_DB="$out/$pkg-db" sh pkg/vst3/edge/bundle.sh "$pkg" "music.jalopy.orng.$pkg" "$stage/$pkg"
done
blood build listen.main --release --offline --frozen --db "$out/listen-db" -o "$stage/play"
for step in save open; do
    "$stage/play" "$step" "$stage/glint/glint.vst3" "$stage/stairwell/stairwell.vst3" "$stage"
done
cmp "$stage/save.wav" "$stage/open.wav"
if test -e "$out/listen"; then mv "$out/listen" "$stage/previous"; fi
mkdir "$out/listen"
mv "$stage/open.wav" "$stage/glint/glint.vst3" "$stage/stairwell/stairwell.vst3" "$out/listen/"
echo "Two processes, two block sizes, the same 12 seconds of sound."
echo "Hear it: $out/listen/open.wav"
echo "Both plug-ins are beside it."
