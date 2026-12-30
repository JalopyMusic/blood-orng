#!/bin/sh
# Build a new bundle, check it in two processes and only then replace the last result.
set -eu
cd "$(dirname "$0")"
mode=native
if test "${1:-}" = --universal; then mode=universal; shift; fi
if test "$#" -gt 1 || { test "$#" -eq 1 && test "$1" != --test; }; then
    echo "Usage: sh build.sh [--universal] [--test]" >&2
    exit 2
fi
pkg=dualgain
bundle_id=music.jalopy.orng.dualgain
. ./tools.sh
stage=$(mktemp -d "$out/run.XXXXXX")
bundle="$stage/bundle/$pkg.vst3"
blood check --offline --frozen --db "$out/check-db"
ENGINE_DB="$out/engine-db" sh pkg/vst3/edge/bundle.sh "$pkg" "$bundle_id" "$stage/bundle" "$mode"
blood build recall.main --offline --frozen --db "$out/host-db" -o "$stage/recall"
verify() {
    "$stage/recall" "$1" "$bundle" "$stage/settings.bin" || {
        rc=$?
        case "$1/$rc" in
            save/3) echo "The class IDs differ between the starter and check/main.blood." >&2 ;;
            save/4) echo "No editable continuous control was found. Add a knob in starter/main.blood." >&2 ;;
            save/8) echo "The control edits did not reach the controller before saving." >&2 ;;
            open/9) echo "The saved control values were missing before the first audio block." >&2 ;;
            open/11) echo "The restored controls changed during the first audio block." >&2 ;;
            open/12) echo "Saving again produced different state bytes." >&2 ;;
            sound/5|sound/6|sound/7|sound/10|sound/13)
                echo "The bundle built and reopened. If you intended this sound, update check/sound.blood." >&2 ;;
            *) echo "Offline $1 failed (exit $rc)." >&2 ;;
        esac
        exit "$rc"
    }
}
verify save
verify open
echo 'Reopened at 96 kHz. Controls and saved bytes match.'
if test -e "$out/$pkg.vst3" || test -L "$out/$pkg.vst3"; then
    mv "$out/$pkg.vst3" "$stage/previous.vst3"
fi
mv "$bundle" "$out/$pkg.vst3"
echo "Built $out/$pkg.vst3"
if test "$#" -eq 1; then
    bundle="$out/$pkg.vst3"
    verify sound
    echo 'Stereo samples and bypass fade match check/sound.blood.'
fi
