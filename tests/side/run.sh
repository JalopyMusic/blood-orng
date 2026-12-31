#!/bin/sh
# sh tests/side/run.sh NEW_FOLDER   An effect hears a second input, as music programs
# really send it: turned on or not, left out, silent, on one channel, damaged. Then
# the same with faults planted in the edge, each has to be caught. FAULTS=no leaves them out.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
mkdir "$1"
work=$(cd "$1" && pwd)
mkdir "$work/kit"
{ tr '\n' ' ' <workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\([^"*/]*\).*/\1/p' | sort -u >"$work/folders"
while read -r folder; do cp -R "$folder" "$work/kit/"; done <"$work/folders"
cp LICENSE STEINBERG-LICENSE.txt "$work/kit/"
cp -R tests/side/listener "$work/kit/"
sed 's/members: \[/members: ["listener", /' workspace.blood >"$work/kit/workspace.blood"
(cd "$work/kit" && blood pkg lock --offline) >"$work/lock.txt" 2>&1 || { cat "$work/lock.txt" >&2; exit 3; }
cc -std=c11 -O1 -Wall -Wextra -Werror -o "$work/side" tests/side/side.c $(test "$(uname)" = Darwin || echo -ldl) -lm
build() { # KIT PACKAGE NAME
    (cd "$1" && sh pkg/vst3/edge/bundle.sh "$2" "org.example.$2" "$work/$3") >"$work/$3-$2.txt" 2>&1 || { tail -20 "$work/$3-$2.txt" >&2; exit 3; }
}
library() { find "$1/Contents/MacOS" "$1/Contents/$(uname -m)-linux" -type f 2>/dev/null | head -1; }
build "$work/kit" ducker plain
build "$work/kit" listener listener
"$work/side" "$(library "$work/listener/listener.vst3")" "$(library "$work/plain/ducker.vst3")"
if test "${FAULTS:-yes}" = no; then exit 0; fi
planted() { # NAME FILE SED WHAT
    cp -R "$work/kit" "$work/$1-kit"
    sed "$3" "$2" >"$work/$1-kit/$2"
    if cmp -s "$2" "$work/$1-kit/$2"; then echo "FAIL could not plant: $4" >&2; exit 1; fi
    build "$work/$1-kit" listener "$1"
    rc=0; "$work/side" "$(library "$work/$1/listener.vst3")" "$(library "$work/plain/ducker.vst3")" >"$work/$1.heard" 2>&1 || rc=$?
    if test "$rc" != 1 || ! grep -q "FAIL.*$5" "$work/$1.heard"; then echo "FAIL not noticed (exit $rc): $4" >"$work/$1.verdict"; else echo "caught: $4: $(grep -m 1 FAIL "$work/$1.heard")" >"$work/$1.verdict"; fi
}
E=pkg/vst3/edge
planted on $E/process.blood 's/ \&\& get<u32>(u + SIDE_ON) != 0//' "it hears an input nobody turned on" "not turned on" & a=$!
planted old $E/process.blood 's/{ orng.native.parts_no_side(parts); return }/{ return }/' "what was heard last stays when nothing is sent" "something old" & b=$!
wait "$a"; wait "$b"
planted silent $E/process.blood 's/let l = if silent(b, 0)/let l = if n == 0/' "the mark for silence is not looked at" "not silence" & a=$!
planted mono $E/process.blood 's/let right = if b.channels == 1 { 0u64 }/let right = if b.channels == 9 { 0u64 }/' "one channel stays on the left" "both sides" & b=$!
wait "$a"; wait "$b"
planted nan $E/process.blood 's/^    Loop.tame(to, 2\*n)$//' "what is no number gets in" "or no possible level, gets in" & a=$!
planted name $E/component.blood 's/ else if side { b"Sidechain" }//' "the second input has the name of the first" "Sidechain" & b=$!
wait "$a"; wait "$b"
cat "$work"/*.verdict
if grep -q "^FAIL" "$work"/*.verdict; then exit 1; fi
