#!/bin/sh
# Build the plug-in as an Audio Unit for Mac hosts, compare it with the VST3 made
# from the same source, and only then replace the last result.
set -eu
cd "$(dirname "$0")"
mode=native
if test "${1:-}" = --universal; then mode=universal; shift; fi
if test "$#" -ne 0; then
    echo "Usage: sh au.sh [--universal]" >&2
    exit 2
fi
pkg=dualgain
bundle_id=music.jalopy.orng.dualgain
maker=OrnG
. ./tools.sh
if test "$(uname -s)" != Darwin; then
    echo "An Audio Unit is a Mac format. On Linux, sh build.sh makes the VST3." >&2
    exit 2
fi
stage=$(mktemp -d "$out/unit.XXXXXX")
blood check --offline --frozen --db "$out/check-db"
ORNG_AU_MAKER="$maker" ENGINE_DB="$out/engine-db" \
    sh pkg/au/edge/component.sh "$pkg" "$bundle_id" "$stage/unit" "$mode"
ENGINE_DB="$out/engine-db" sh pkg/vst3/edge/bundle.sh "$pkg" "$bundle_id" "$stage/bundle"
# A small host calls the unit the way a DAW does, with the VST3 beside it.
"${BLOOD_CC:-clang}" -std=c11 -O1 -Wall -Wextra -Werror -Itests/au -Itests tests/au/host.c tests/au/vst3.c \
    -framework AudioToolbox -framework CoreFoundation -o "$stage/host"
answer=0
"$stage/host" "$stage/unit/$pkg.component/Contents/MacOS/$pkg" "$stage/bundle/$pkg.vst3/Contents/MacOS/$pkg" >"$stage/host.log" 2>&1 || answer=$?
if test "$answer" -eq 3; then
    again="sh au.sh"
    if test "$mode" = universal; then again="sh au.sh --universal"; fi
    echo "NOT TESTED: this sandbox does not let macOS load Audio Units. That says nothing about yours." >&2
    echo "$out/$pkg.component was not made or replaced. Run this outside the sandbox:" >&2
    echo "    cd \"$PWD\" && $again" >&2
    exit 3
fi
if test "$answer" -ne 0; then
    grep -E 'FAIL|not run' "$stage/host.log" >&2 || tail -n 5 "$stage/host.log" >&2
    if test "$answer" -eq 1; then echo "The Audio Unit and the VST3 disagree. Full log: $stage/host.log" >&2
    else echo "The Audio Unit did not get through the check. Full log: $stage/host.log" >&2; fi
    exit 1
fi
grep 'not run' "$stage/host.log" || true
echo 'Same samples and the same saved bytes as the VST3.'
if test -e "$out/$pkg.component" || test -L "$out/$pkg.component"; then
    mv "$out/$pkg.component" "$stage/previous.component"
fi
mv "$stage/unit/$pkg.component" "$out/$pkg.component"
echo "Built $out/$pkg.component"
echo "Apple's check, after copying it to ~/Library/Audio/Plug-Ins/Components: auval -strict -v $(cat "$stage/unit/codes")"
