#!/bin/sh
# sh tests/save/run.sh NEW_FOLDER [PLUGIN.vst3]   A save must hold what the host or a
# hand set last, before any block has run. Without a second name it takes the starter
# that build.sh made. Another build of the starter has to pass as well.
# tests/save/old holds songs from the first public version with three plug-ins,
# 914978c, whose VST3 edge was in C, as hex text. Every later version has to open them.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
plugin=${2:-$PWD/build/dualgain.vst3}
mkdir "$1"
work=$(cd "$1" && pwd)
mkdir -p "$work/kit/pkg/vst3"
cp -R pkg/vst3/host "$work/kit/pkg/vst3/"
cp -R tests/save/driver "$work/kit/saves"
echo 'Workspace { members: ["pkg/vst3/host", "saves"], toolchain: "0.0.30" }' > "$work/kit/workspace.blood"
(cd "$work/kit" && blood pkg lock --offline >/dev/null && blood --db "$work/db" build saves.main --offline --release -o "$work/saves") >"$work/build.txt" 2>&1 ||
    { cat "$work/build.txt" >&2; exit 3; }
"$work/saves" "$plugin"

# Old songs, and the sound of this version from a song of its own.
(cd "$work/kit" && blood --db "$work/db" build songs.main --offline --release -o "$work/songs") >"$work/songs.txt" 2>&1 ||
    { cat "$work/songs.txt" >&2; exit 3; }
songs() { # NAME PLUGIN
    for how in "" bypassed; do
        old=$("$work/songs" open "$2" "tests/save/old/$1${how:+-$how}.song.hex" $how) || { echo "$1 $how: $old"; exit 1; }
        new=$("$work/songs" save "$2" "$work/$1${how:+-$how}.song.hex" $how) || { echo "$1 $how: $new"; exit 1; }
        cmp "tests/save/old/$1${how:+-$how}.song.hex" "$work/$1${how:+-$how}.song.hex"
        test "$old" = "$new" || { echo "$1 $how: an old song has $old, a new one $new" >&2; exit 1; }
        echo "ok      old song of $1${how:+, $how}: $old"
    done
}
songs dualgain "$plugin"
if test "$#" -eq 1; then
    for name in glint stairwell; do
        sh pkg/vst3/edge/bundle.sh "$name" "org.example.$name" "$work/$name" >"$work/$name.txt" 2>&1 ||
            { tail -5 "$work/$name.txt" >&2; exit 3; }
        songs "$name" "$work/$name/$name.vst3"
    done
fi

# Who holds whom, and saves while blocks run on another thread. On a Mac with
# address checks in the plug-in, too.
library=$(find "$plugin/Contents/MacOS" "$plugin/Contents/$(uname -m)-linux" -type f 2>/dev/null | head -1)
clang -O1 -std=gnu11 -Wall -Wextra -Werror tests/save/keep.c -pthread -ldl -o "$work/keep"
"$work/keep" "$library"
if test "$(uname -s)" = Darwin && test "$#" -eq 1; then
    EDGE_CHECK=address sh pkg/vst3/edge/bundle.sh dualgain org.example.dualgain "$work/checked" >"$work/checked.txt" 2>&1 ||
        { tail -5 "$work/checked.txt" >&2; exit 3; }
    clang -std=gnu11 -fsanitize=address tests/save/keep.c -o "$work/keep-checked"
    "$work/keep-checked" "$work/checked/dualgain.vst3/Contents/MacOS/dualgain"
fi
