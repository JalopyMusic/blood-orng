#!/bin/sh
# Build the plug-in as a CLAP plug-in, compare it with the VST3 made from the
# same source, and only then replace the last result.
set -eu
cd "$(dirname "$0")"
mode=native
if test "${1:-}" = --universal; then mode=universal; shift; fi
if test "$#" -ne 0; then
    echo "Usage: sh clap.sh [--universal]" >&2
    exit 2
fi
pkg=dualgain
bundle_id=music.jalopy.orng.dualgain
. ./tools.sh
stage=$(mktemp -d "$out/clap.XXXXXX")
# Databases of its own: check.sh runs this beside au.sh.
blood check --offline --frozen --db "$out/clap-check-db"
ENGINE_DB="$out/clap-engine-db" sh pkg/clap/edge/plugin.sh "$pkg" "$bundle_id" "$stage/plugin" "$mode"
ENGINE_DB="$out/clap-engine-db" sh pkg/vst3/edge/bundle.sh "$pkg" "$bundle_id" "$stage/bundle"
# A small host calls the plug-in the way a DAW does, with the VST3 beside it.
if test "$(uname -s)" = Darwin; then
    clap="$stage/plugin/$pkg.clap/Contents/MacOS/$pkg"
    vst3="$stage/bundle/$pkg.vst3/Contents/MacOS/$pkg"
    libs=
else
    clap="$stage/plugin/$pkg.clap"
    vst3="$stage/bundle/$pkg.vst3/Contents/$(uname -m)-linux/$pkg.so"
    libs="-D_GNU_SOURCE -ldl -lm -pthread"
fi
# shellcheck disable=SC2086
"${BLOOD_CC:-clang}" -std=c11 -O1 -Wall -Wextra -Werror -Itests -Itests/au tests/clap/host.c tests/au/vst3.c $libs -o "$stage/host"
answer=0
"$stage/host" "$clap" "$vst3" "$bundle_id" >"$stage/host.log" 2>&1 || answer=$?
if test "$answer" -ne 0; then
    grep -E 'FAIL|not run' "$stage/host.log" >&2 || tail -n 5 "$stage/host.log" >&2
    if test "$answer" -eq 1; then echo "The CLAP plug-in and the VST3 disagree. Full log: $stage/host.log" >&2
    else echo "The CLAP plug-in did not get through the check. Full log: $stage/host.log" >&2; fi
    exit 1
fi
grep 'not run' "$stage/host.log" || true
echo 'Same samples and the same saved bytes as the VST3.'
if test -e "$out/$pkg.clap" || test -L "$out/$pkg.clap"; then
    mv "$out/$pkg.clap" "$stage/previous.clap"
fi
mv "$stage/plugin/$pkg.clap" "$out/$pkg.clap"
echo "Built $out/$pkg.clap"
if test -d "$stage/plugin/$pkg.clap.licenses"; then
    # On Linux the plug-in is one file, so its licenses lie beside it.
    if test -e "$out/$pkg.clap.licenses"; then mv "$out/$pkg.clap.licenses" "$stage/previous.clap.licenses"; fi
    mv "$stage/plugin/$pkg.clap.licenses" "$out/$pkg.clap.licenses"
    echo "Its licenses are in $out/$pkg.clap.licenses. Give them along with the file."
fi
if test "$(uname -s)" = Darwin; then where="$HOME/Library/Audio/Plug-Ins/CLAP"; else where="$HOME/.clap"; fi
echo "To use it, copy it to $where and rescan in your DAW. The validator: clap-validator validate $out/$pkg.clap"
