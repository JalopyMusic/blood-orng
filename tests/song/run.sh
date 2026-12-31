#!/bin/sh
# sh tests/song/run.sh NEW_FOLDER   An effect hears the song's tempo and place, and what
# the music program does not say is not made up. Then the same with faults planted in
# the kit, each has to be caught. FAULTS=no leaves them out.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
mkdir "$1"
work=$(cd "$1" && pwd)
mkdir "$work/kit"
{ tr '\n' ' ' <workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\([^"*/]*\).*/\1/p' | sort -u >"$work/folders"
while read -r folder; do cp -R "$folder" "$work/kit/"; done <"$work/folders"
cp LICENSE STEINBERG-LICENSE.txt "$work/kit/"
cp -R tests/song/songteller "$work/kit/"
sed 's/members: \[/members: ["songteller", /' workspace.blood >"$work/kit/workspace.blood"
(cd "$work/kit" && blood pkg lock --offline) >"$work/lock.txt" 2>&1 || { cat "$work/lock.txt" >&2; exit 3; }
cc -std=c11 -O1 -Wall -Wextra -Werror -o "$work/song" tests/song/song.c $(test "$(uname)" = Darwin || echo -ldl) -lm
build() { # KIT PACKAGE NAME
    (cd "$1" && sh pkg/vst3/edge/bundle.sh "$2" "org.example.$2" "$work/$3") >"$work/$3-$2.txt" 2>&1 || { tail -20 "$work/$3-$2.txt" >&2; exit 3; }
}
library() { find "$1/Contents/MacOS" "$1/Contents/$(uname -m)-linux" -type f 2>/dev/null | head -1; }
build "$work/kit" songteller plain
"$work/song" "$(library "$work/plain/songteller.vst3")"
if test "${FAULTS:-yes}" = no; then exit 0; fi
planted() { # NAME FILE SED WHAT
    cp -R "$work/kit" "$work/$1-kit"
    sed "$3" "$2" >"$work/$1-kit/$2"
    if cmp -s "$2" "$work/$1-kit/$2"; then echo "FAIL could not plant: $4" >&2; exit 1; fi
    build "$work/$1-kit" songteller "$1"
    rc=0; "$work/song" "$(library "$work/$1/songteller.vst3")" >"$work/$1.heard" 2>&1 || rc=$?
    if test "$rc" != 1 || ! grep -q "FAIL.*$5" "$work/$1.heard"; then echo "FAIL not noticed (exit $rc): $4" >"$work/$1.verdict"; else echo "caught: $4: $(grep -m 1 FAIL "$work/$1.heard")" >"$work/$1.verdict"; fi
}
N=pkg/native/parts.blood
planted tempo $N 's/if has_tempo { tempo } else { 0.0 }/if has_tempo { tempo } else { 120.0 }/' "120 when no tempo is told" "nobody told" & a=$!
planted believed $N 's/ \&\& tempo >= 1.0 \&\& tempo <= 10000.0//' "any tempo is believed" "a tempo of 0 is believed" & b=$!
wait "$a"; wait "$b"
planted still pkg/vst3/exporter/block.blood 's/if b.song.plays \&\& b.song.has_tempo/if b.song.has_tempo/' "a song that stands moves on" "stands moves on" & a=$!
planted late pkg/vst3/exporter/block.blood 's/first + f.offset.to_f64()\*step/first/' "the beat stays for a whole block" "beat" & b=$!
wait "$a"; wait "$b"
planted old pkg/vst3/edge/process.blood 's/{ orng.native.parts_no_song(parts); return }/{ return }/' "the last song stays when none is told" "no song" & a=$!
planted ask pkg/vst3/edge/component.blood 's/(get<u32>(card(unit(this)) + WANTS) & 2) != 0/plays(card(unit(this)))/' "the host is not asked for the song" "asks the host" & b=$!
wait "$a"; wait "$b"
cat "$work"/*.verdict
if grep -q "^FAIL" "$work"/*.verdict; then exit 1; fi
