#!/bin/sh
# sh hear.sh   Play a short piece through the plug-in in build/ and write what a person can hear and you can see:
#   build/hear/1-before.wav and 2-after.wav, matched by their ear-weighted average over the whole file, pauses included, and picture.png. An instrument gets sound.wav, a plug-in only for notes gets notes.txt.
# sh hear.sh my-guitar.wav   The same with a recording of your own, its first twenty seconds. MP3 and others need ffmpeg or a Mac.
# Lines that begin with LOOK are worth a repair or a good reason. No window, no noise.
set -eu
recording=
if test "$#" -gt 0; then
    if ! test -f "$1"; then echo "There is no file $1" >&2; exit 2; fi
    recording="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
fi
cd "$(dirname "$0")"
. ./tools.sh > /dev/null
bundle="$out/$(sed -n 's/^pkg=//p' build.sh).vst3"
if ! test -d "$bundle"; then echo "Nothing is built yet. Run sh build.sh first." >&2; exit 2; fi
stage=$(mktemp -d "$out/hear.XXXXXX")
mkdir "$stage/hear"
blood build hear.main --release --offline --frozen --db "$out/hear-db" -o "$stage/play" > "$stage/log.txt" 2>&1 || { cat "$stage/log.txt" >&2; exit 1; }
case "$recording" in
    ''|*.wav|*.WAV) ;;
    *)
        if command -v afconvert >/dev/null; then afconvert -f WAVE -d LEI24 "$recording" "$stage/own.wav"
        elif command -v ffmpeg >/dev/null; then ffmpeg -v error -i "$recording" -c:a pcm_s24le "$stage/own.wav"
        else echo "Only WAV files can be read here. Export the recording as WAV first." >&2; exit 2; fi
        recording="$stage/own.wav" ;;
esac
# As in build.sh: no more stack than a music program gives.
(ulimit -S -s 512 2>/dev/null || echo "LOOK: the stack cannot be limited to 512 kB here, so this run can miss a sound that needs more." >&2; exec "$stage/play" "$bundle" "$stage/hear" ${recording:+"$recording"}) || {
    rc=$?
    echo "Listening to the plug-in failed (exit $rc)." >&2
    case "$rc/$(uname -s)" in
        139/*|138/Darwin|135/Linux)
            if (ulimit -S -s 512) 2>/dev/null; then echo 'It crashed with a 512 kB stack, which is all a music program may give it.' >&2; fi
            echo 'Check for large local arrays. Long data, such as a recording, belongs in a const outside the sound, const PCM: [u8; 3] = b"...", with the length matched to the bytes.' >&2 ;;
    esac
    exit "$rc"
}
if test -e "$out/hear"; then mv "$out/hear" "$stage/previous"; fi
mv "$stage/hear" "$out/hear"
