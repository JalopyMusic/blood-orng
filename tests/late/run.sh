#!/bin/sh
# sh tests/late/run.sh NEW_FOLDER   A plug-in whose sound comes out late tells the
# music program by how much, at every rate, and is just as late when it is switched
# off. Then the same with faults planted in the edge, each has to be caught.
# FAULTS=no leaves the faults out.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
mkdir "$1"
work=$(cd "$1" && pwd)
mkdir "$work/kit"
{ tr '\n' ' ' <workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\([^"*/]*\).*/\1/p' | sort -u >"$work/folders"
while read -r folder; do cp -R "$folder" "$work/kit/"; done <"$work/folders"
cp LICENSE STEINBERG-LICENSE.txt "$work/kit/"
cp -R tests/late/latecomer "$work/kit/"
cp -R tests/late/driver "$work/kit/late"
sed 's/members: \[/members: ["latecomer", "late", /' workspace.blood >"$work/kit/workspace.blood"
(cd "$work/kit" && blood pkg lock --offline >/dev/null && blood --db "$work/driver-db" build late.main --offline --release -o "$work/late") >"$work/driver.txt" 2>&1 ||
    { tail -20 "$work/driver.txt" >&2; exit 3; }
id=5c1f0a77923e4bd08f612a94e307b84d
(cd "$work/kit" && blood --db "$work/driver-db" build hear.main --offline --release -o "$work/hear") >"$work/hear.txt" 2>&1 ||
    { tail -20 "$work/hear.txt" >&2; exit 3; }
build() { # KIT NAME
    (cd "$1" && sh pkg/vst3/edge/bundle.sh latecomer org.example.latecomer "$work/$2") >"$work/$2.txt" 2>&1 || { tail -20 "$work/$2.txt" >&2; exit 3; }
}
cc -std=c11 -O1 -Wall -Wextra -Werror -o "$work/stop" tests/late/stop.c $(test "$(uname)" = Darwin || echo -ldl)
library() { find "$work/$1/latecomer.vst3/Contents/MacOS" "$work/$1/latecomer.vst3/Contents/$(uname -m)-linux" -type f 2>/dev/null | head -1; }
hear() { # the drive's 108 and one millisecond
    rc=0
    "$work/late" "$work/$1/latecomer.vst3" "$id" 152 156 204 || rc=$?
    test "$rc" -le 1 || return "$rc"
    "$work/stop" "$(library "$1")" || return $?
    return "$rc"
}
says() { # NAME EXIT WORDS   What every build of a project says about it.
    mkdir "$work/$1-hear"; rc=0
    "$work/hear" "$work/$1/latecomer.vst3" "$work/$1-hear" >"$work/$1-hear.txt" 2>&1 || rc=$?
    if test "$rc" != "$2" || ! grep -qF "$3" "$work/$1-hear.txt"; then echo "FAIL the build does not say about $1 (exit $rc): $3" >&2; tail -4 "$work/$1-hear.txt" >&2; return 1; fi
    echo "ok the build says about $1: $3"
}
build "$work/kit" plain
hear plain
says plain 0 "the music program knows: 152 samples at 44100 Hz, 156 at 48000, 204 at 96000, 300 at 192000"
if test "${FAULTS:-yes}" = no; then exit 0; fi
planted() { # NAME FILE SED WHAT SENTENCE
    cp -R "$work/kit" "$work/$1-kit"
    sed "$3" "$2" >"$work/$1-kit/$2"
    if cmp -s "$2" "$work/$1-kit/$2"; then echo "FAIL could not plant: $4" >&2; exit 1; fi
    build "$work/$1-kit" "$1"
    rc=0; hear "$1" >"$work/$1.heard" 2>&1 || rc=$?
    if test "$rc" != 1 || ! grep -q "FAIL.*$5" "$work/$1.heard"; then echo "FAIL not noticed (exit $rc): $4" >"$work/$1.verdict"; else echo "caught: $4: $(grep -m 1 FAIL "$work/$1.heard")" >"$work/$1.verdict"; fi
}
planted zero pkg/vst3/edge/component.blood 's/store_4(u + LATE, late, 5)/store_4(u + LATE, 0, 5)/' "it tells 0" "it tells 0 and has to tell 152" & a=$!
planted more pkg/vst3/edge/component.blood 's/store_4(u + LATE, late, 5)/store_4(u + LATE, late + 1, 5)/' "it tells one too many" "it tells 153 and has to tell 152" & b=$!
wait "$a"; wait "$b"
planted dry pkg/vst3/edge/component.blood 's/late_open(io + 8\*words, late)/late_open(io + 8*words, 0)/' "switched off it is not late" "switched off: not the input, 152 samples late" & a=$!
planted step pkg/native/late.blood 's/clamp(-FADE_STEP, FADE_STEP)/clamp(-1.0, 1.0)/' "Bypass jumps where the plug-in is loud" "switching Bypass does not fade" & b=$!
wait "$a"; wait "$b"
planted trace pkg/native/late.blood 's/if !done {/if done \&\& !done {/' "a refused block is kept" "a refused block is heard later" & a=$!
planted rule pkg/native/late.blood 's/if !sound_lane(points, lane, n) {/if late_bytes(0, 0) == 0 {/' "a switch out of its range is taken" "a change of control 102 at -1 of 300 to 1 is taken" & b=$!
wait "$a"; wait "$b"
planted old pkg/vst3/edge/unit.blood '/late_rest(/d' "a stop leaves old sound in it" "old sound after a stop"
says zero 0 "LOOK: the sound comes out late: 152 samples at 44100 Hz, 156 at 48000, 204 at 96000, 300 at 192000. The music program is told 0 samples"
says more 6 "FAIL: switched off"
says dry 6 "FAIL: switched off"
tells() { # NAME NUMBER   The plug-in itself tells a wrong number, and the kit believes it.
    cp -R "$work/kit" "$work/$1-kit"
    sed "s/(orng.sound.Drive.new().latency() + ahead(rate)).to_u32()/$2/" tests/late/latecomer/main.blood >"$work/$1-kit/latecomer/main.blood"
    if cmp -s tests/late/latecomer/main.blood "$work/$1-kit/latecomer/main.blood"; then echo "FAIL could not plant: $1" >&2; exit 1; fi
    build "$work/$1-kit" "$1"
}
# A tenth of a second: longer than any block.
cp -R "$work/kit" "$work/long-kit"
sed 's/rate\*0.001/rate*0.1/' tests/late/latecomer/main.blood >"$work/long-kit/latecomer/main.blood"
build "$work/long-kit" long
"$work/late" "$work/long/latecomer.vst3" "$id" 4518 4908 9708
"$work/stop" "$(library long)" long
# And its stop really is looked at: without the line that forgets, old sound comes out.
sed '/late_rest(/d' pkg/vst3/edge/unit.blood >"$work/long-kit/pkg/vst3/edge/unit.blood"
build "$work/long-kit" longold
rc=0; "$work/stop" "$(library longold)" long >"$work/longold.heard" 2>&1 || rc=$?
if test "$rc" != 1 || ! grep -q "^FAIL old sound after a stop:" "$work/longold.heard"; then echo "FAIL not noticed (exit $rc): a stop leaves old sound in a long delay" >&2; exit 1; fi
echo "caught: a stop leaves old sound in a long delay: $(grep -m 1 FAIL "$work/longold.heard")"
says long 0 "the music program knows: 4518 samples at 44100 Hz, 4908 at 48000, 9708 at 96000, 19308 at 192000"
right="LOOK: the sound comes out late: 152 samples at 44100 Hz, 156 at 48000, 204 at 96000, 300 at 192000"
tells over "109 + ahead(rate).to_u32()"; says over 0 "$right. The music program is told 153"
tells under "107 + ahead(rate).to_u32()"; says under 0 "$right. The music program is told 151"
# Too much at the lowest rate or at the highest: the build finds it before a music program does.
tells low "45000"; says low 6 "does not start at 44100 Hz"
tells high "if rate > 100000.0 { 200000 } else { 108 + ahead(rate).to_u32() }"; says high 6 "does not start at 192000 Hz"
# A sound that is in time and tells 1.
sed 's/p\[1\]\*s.left.step(left, p\[0\]), right: p\[1\]\*s.right.step(right, p\[0\])/f.left, right: f.right/' tests/late/latecomer/main.blood >"$work/early.blood"
sed 's/(orng.sound.Drive.new().latency() + ahead(rate)).to_u32()/1/' "$work/early.blood" >"$work/early1.blood"
cp -R "$work/kit" "$work/early-kit"; cp "$work/early1.blood" "$work/early-kit/latecomer/main.blood"
build "$work/early-kit" early
says early 0 "LOOK: the sound is not late, and the music program is told 1 sample at every rate"
# Filters smear a sound and are not late.
cp -R "$work/kit" "$work/smear-kit"; cp tests/late/smear.blood "$work/smear-kit/latecomer/main.blood"
sed 's/"orng_latency",//' tests/late/latecomer/package.blood >"$work/smear-kit/latecomer/package.blood"
build "$work/smear-kit" smear
says smear 0 "Knobs, as a person reads them"
if grep -i 'is late\|comes out late\|switched off' "$work/smear-hear.txt"; then echo "FAIL a filter is called late" >&2; exit 1; fi
# More than one second is refused by the plug-in itself, whatever host asks.
cp -R "$work/kit" "$work/hour-kit"
sed 's/(orng.sound.Drive.new().latency() + ahead(rate)).to_u32()/rate.to_u32() + 1/' tests/late/latecomer/main.blood >"$work/hour-kit/latecomer/main.blood"
if cmp -s tests/late/latecomer/main.blood "$work/hour-kit/latecomer/main.blood"; then echo "FAIL could not plant: more than a second" >&2; exit 1; fi
build "$work/hour-kit" hour
rc=0; "$work/late" "$work/hour/latecomer.vst3" "$id" 0 0 0 >"$work/hour.heard" 2>&1 || rc=$?
if test "$rc" = 3; then echo "ok more than one second is refused: $(cat "$work/hour.heard")"; else echo "FAIL a plug-in more than a second late starts (exit $rc)" >&2; exit 1; fi
cat "$work"/*.verdict
if grep -q '^FAIL' "$work"/*.verdict; then exit 1; fi
