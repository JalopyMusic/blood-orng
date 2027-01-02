#!/bin/sh
# Build a new bundle, check it in two processes and only then replace the last result.
# Then send music through it into files (hear.sh), look at its window (look.sh) and say what comes next (next.sh).
# It opens no window on the screen and plays nothing aloud: sound and pictures go into build/hear and build/pictures.
# --build-only leaves out the check and the listening and writes to build/preview instead.
# What the tools say is shown when something fails. ORNG_TALK=all shows it always.
set -eu
cd "$(dirname "$0")"
mode=native
if test "${1:-}" = --universal; then mode=universal; shift; fi
if test "$#" -gt 1 || { test "$#" -eq 1 && test "$1" != --test && test "$1" != --build-only; }; then
    echo "Usage: sh build.sh [--universal] [--test | --build-only]" >&2
    exit 2
fi
pkg=dualgain
bundle_id=music.jalopy.orng.dualgain
if test "${ORNG_TALK:-}" = all; then . ./tools.sh; else . ./tools.sh >/dev/null; fi
stage=$(mktemp -d "$out/run.XXXXXX")
bundle="$stage/bundle/$pkg.vst3"
# Whole lines that say nothing but yes, for each tool its own. Every other line is shown.
checked='^ok: check$'
built='^ok: built [a-z0-9_.]+ -> /[^:]*$|^/[^:]*[.]vst3: (replacing existing signature|valid on disk|satisfies its Designated Requirement)$'
looked='^blood 0[.]0[.]30 [(]#[0-9a-f]+, store vintage #[0-9a-f]+[)]$|^ok: built pictures[.]main -> /[^:]*$|^Look at them yourself: /[^:]*$|^picture /[^:]*[.]png$'
looked="$looked|^window [0-9]+ x [0-9]+\$|^No parameter of the host: .*[.]\$|^tone 440 Hz: peak in [0-9.]+, out [0-9.]+ left, [0-9.]+ right, the meter moves\$"
looked="$looked|^.+ parameter [0-9]+: drag [0-9.]+ to [0-9.]+, wheel, VoiceOver: begin change end, seen[.] Automation seen[.] Says \".*\"[.]\$"
looked="$looked|^.+ a press plays it, peak [0-9.]+\$|^note [0-9]+: peak [0-9.]+, the window shows it\$"
quiet() { # LINES COMMAND...
    fine=$1; shift
    if test "${ORNG_TALK:-}" = all; then "$@"; return; fi
    "$@" >"$stage/said.txt" 2>&1 || { rc=$?; cat "$stage/said.txt" >&2; return "$rc"; }
    # A line with one of these words stays, whatever else it says. If the filter itself fails, everything is shown.
    FINE="$fine" awk 'tolower($0) ~ /warning|error|look:|fail|refused/ || $0 !~ ENVIRON["FINE"]' "$stage/said.txt" >"$stage/left.txt" 2>/dev/null ||
        cp "$stage/said.txt" "$stage/left.txt"
    cat "$stage/left.txt" >&2
}
if test "${1:-}" != --build-only; then quiet "$checked" blood check --offline --frozen --db "$out/check-db"; fi
quiet "$built" env ENGINE_DB="$out/engine-db" sh pkg/vst3/edge/bundle.sh "$pkg" "$bundle_id" "$stage/bundle" "$mode"
place() { # The one before stays in this run's folder.
    if test -e "$1/$pkg.vst3" || test -L "$1/$pkg.vst3"; then mv "$1/$pkg.vst3" "$stage/previous.vst3"; fi
    mv "$bundle" "$1/$pkg.vst3"
}
if test "${1:-}" = --build-only; then
    if test -L "$out/preview"; then echo "Use a local preview directory, not a symbolic link." >&2; exit 2; fi
    mkdir -p "$out/preview"
    # A copy of it keeps this mark. The Mac signature has to cover the file.
    echo "Built with --build-only. Nobody checked that its controls survive saving." > "$bundle/Contents/Resources/NOT-CHECKED.txt"
    if test "$(uname -s)" = Darwin; then quiet "$built" codesign --force --sign - "$bundle"; fi
    place "$out/preview"
    echo "Built without the recall check: build/preview/$pkg.vst3"
    if test -e "$out/$pkg.vst3"; then echo "build/$pkg.vst3 is still the last checked one."; fi
    echo 'Nobody has heard or seen this quick build. Before you answer your person, run sh build.sh without --build-only.'
    exit
fi
quiet "$built" blood build recall.main --offline --frozen --db "$out/host-db" -o "$stage/recall"
# The thread that makes the sound in a music program has a small stack, 512 kB on a Mac. The check has no more.
usual=$(ulimit -S -s)
verify() {
    (ulimit -S -s 512 2>/dev/null || echo "LOOK: the stack cannot be limited to 512 kB here, so this check can miss a sound that needs more." >&2; exec "$stage/recall" "$1" "$bundle" "$stage/settings.bin") || {
        rc=$?
        case "$1/$rc" in
            */139|*/138|*/135)
                # A crash: 139 on both, 138 on a Mac and 135 on Linux for a bus error. Once more without the limit.
                again=1
                case "$rc/$(uname -s)" in
                    139/*|138/Darwin|135/Linux) again=0; "$stage/recall" "$1" "$bundle" "$stage/settings.bin" >/dev/null 2>&1 || again=$? ;;
                esac
                if test "$again" = 0; then
                    if (ulimit -S -s 512) 2>/dev/null && { test "$usual" = unlimited || test "$usual" -gt 512; }; then
                        echo 'The plug-in crashed with a 512 kB stack, which is all a music program may give it, and ran with a larger one. Building again will not cure that.' >&2
                    else echo 'The check failed on its first run and passed on retry.' >&2; fi
                    echo 'Check for large local arrays. Long data, such as a recording, belongs in a const outside the sound, const PCM: [u8; 3] = b"...", with the length matched to the bytes.' >&2
                else echo "Offline $1 failed (exit $rc)." >&2; fi ;;
            save/3) echo "The class IDs differ between the starter and check/main.blood." >&2 ;;
            save/4) echo "No editable continuous control was found. Add a knob in starter/main.blood." >&2 ;;
            save/8) echo "The control edits did not reach the controller before saving." >&2 ;;
            save/14) echo "A knob shows one number and tells the host another." >&2 ;;
            save/15) echo "A switch or stepped control did not take its other position." >&2 ;;
            open/16) echo "A switch or stepped control was lost by saving and reopening." >&2 ;;
            open/17) echo "A switch or stepped control changed during the first audio block." >&2 ;;
            open/9) echo "The saved control values were missing before the first audio block." >&2 ;;
            open/11) echo "The restored controls changed during the first audio block." >&2 ;;
            open/12) echo "Saving again produced different state bytes." >&2 ;;
            sound/5|sound/6|sound/7|sound/10|sound/13)
                echo "The bundle built and reopened. If you intended this sound, update check/sound.blood." >&2 ;;
            */18) echo "The host could not open the finished plug-in. If no other line above says why, look at CONTROLS in starter/main.blood: 2 to 32 controls, each with an ID of its own and a start inside its range, and one switch with true at the end, as the starter has it. That true means the bypass of the host, not switched on." >&2 ;;
            */19) echo "The host could not start the processor or controller. Check the instrument or effect kind, its audio and note ports, and orng_open if you use it. orng_latency may tell one second at most." >&2 ;;
            */20) echo "The plug-in refused a value of one of its own controls. Look at CONTROLS and orng_text in starter/main.blood." >&2 ;;
            */21) echo "The plug-in refused a block of sound. Look first at the function with orng_process in its name in starter/main.blood: a 0 from it refuses the block." >&2 ;;
            */22) echo "The sound holds something that is no number. Look for a division by zero or a filter that runs away." >&2 ;;
            */23) echo "The plug-in refused to save its settings or to take them back. Look at orng_packet in starter/main.blood." >&2 ;;
            */24) echo "The check itself could not use the plug-in as it asked to. That is more likely a fault of the kit than yours: please run sh report.sh." >&2 ;;
            *) echo "Offline $1 failed (exit $rc)." >&2 ;;
        esac
        exit "$rc"
    }
}
verify save
verify open
echo 'Reopened at 96 kHz. Controls and saved bytes match.'
# Sounds and picture belong to one build. They leave before the next one takes its place.
if test -e "$out/hear"; then mv "$out/hear" "$stage/previous-hear"; fi
place "$out"
echo "Built build/$pkg.vst3"
if test "${1:-}" = --test; then
    bundle="$out/$pkg.vst3"
    verify sound
    echo 'Stereo samples and bypass fade match check/sound.blood.'
fi
echo
# A project with a window of its own: a hand goes through it. What it finds is said, the plug-in stays.
if test -f look.sh; then quiet "$looked" sh look.sh || echo "LOOK: the window does not work under a hand yet. The lines above say where." ; fi
sh hear.sh
sh next.sh --short
if test -f look.sh; then
    picture="$out/pictures/opened.png"
    test -f "$picture" || picture="$out/pictures/1-first.png" # a patch page has its own three
    echo "Nobody has seen the window yet. Open build/pictures/$(basename "$picture") and look: is it what your person asked for?"
fi
