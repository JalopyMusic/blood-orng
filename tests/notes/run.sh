#!/bin/sh
# sh tests/notes/run.sh NEW_FOLDER   A plug-in sends notes: each begins and ends once, at
# its sample, and none hangs after a stop or Bypass. Then the same with faults planted
# in the kit, each has to be caught. FAULTS=no leaves them out.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
mkdir "$1"
work=$(cd "$1" && pwd)
mkdir "$work/kit"
{ tr '\n' ' ' <workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\([^"*/]*\).*/\1/p' | sort -u >"$work/folders"
while read -r folder; do cp -R "$folder" "$work/kit/"; done <"$work/folders"
cp LICENSE STEINBERG-LICENSE.txt "$work/kit/"
cp -R tests/notes/sender "$work/kit/"
sed 's/members: \[/members: ["sender", /' workspace.blood >"$work/kit/workspace.blood"
(cd "$work/kit" && blood pkg lock --offline) >"$work/lock.txt" 2>&1 || { cat "$work/lock.txt" >&2; exit 3; }
cc -std=c11 -O1 -Wall -Wextra -Werror -o "$work/notes" tests/notes/notes.c $(test "$(uname)" = Darwin || echo -ldl) -lm
build() { # KIT PACKAGE NAME
    (cd "$1" && sh pkg/vst3/edge/bundle.sh "$2" "org.example.$2" "$work/$3") >"$work/$3-$2.txt" 2>&1 || { tail -20 "$work/$3-$2.txt" >&2; exit 3; }
}
library() { find "$1/Contents/MacOS" "$1/Contents/$(uname -m)-linux" -type f 2>/dev/null | head -1; }
build "$work/kit" sender plain
build "$work/kit" arpeggiator arpeggiator
"$work/notes" "$(library "$work/plain/sender.vst3")" "$(library "$work/arpeggiator/arpeggiator.vst3")"
if test "${FAULTS:-yes}" = no; then exit 0; fi
planted() { # NAME FILE SED WHAT
    cp -R "$work/kit" "$work/$1-kit"
    sed "$3" "$2" >"$work/$1-kit/$2"
    if cmp -s "$2" "$work/$1-kit/$2"; then echo "FAIL could not plant: $4" >&2; exit 1; fi
    build "$work/$1-kit" sender "$1"
    rc=0; "$work/notes" "$(library "$work/$1/sender.vst3")" >"$work/$1.heard" 2>&1 || rc=$?
    if test "$rc" != 1 || ! grep -q "FAIL.*$5" "$work/$1.heard"; then echo "FAIL not noticed (exit $rc): $4" >"$work/$1.verdict"; else echo "caught: $4: $(grep -m 1 FAIL "$work/$1.heard")" >"$work/$1.verdict"; fi
}
N=pkg/native/sent.blood
planted stop pkg/vst3/edge/unit.blood 's/^    orng.native.sent_anew(u + SENT)$//' "what was on at a stop never ends" "first block after a stop" & a=$!
planted twice $N 's/let begins = on \&\& !is_on/let begins = on/' "a key that is on begins again" "without an end" & b=$!
wait "$a"; wait "$b"
planted bypass $N 's/^            w.ending = 0$//' "Bypass leaves notes on" "Bypass at 100" & a=$!
planted owed $N 's/sent_anew(w.at) }/}/' "an end the host did not take is forgotten" "not told again" & b=$!
wait "$a"; wait "$b"
planted early pkg/vst3/edge/process.blood 's/put<i32>(e + EVENT_OFFSET, s.frame.to_i32())/put<i32>(e + EVENT_OFFSET, 0)/' "every note at the start of its block" "is not where it was played" & a=$!
planted list pkg/vst3/edge/process.blood 's/{ orng.native.sent_anew(u + SENT); return }/{ return }/' "a block without a list loses the ends" "a block without a list" & b=$!
wait "$a"; wait "$b"
planted again $N 's/w.over = true; //' "a host that refuses an end is asked for ever" "is asked for ever" & a=$!
planted broken pkg/vst3/edge/process.blood 's/^    if sends .. done != 0 .*sent_good.*$//' "a list that breaks a rule is taken" "a list that cannot be is taken" & b=$!
wait "$a"; wait "$b"
planted held pkg/vst3/edge/process.blood 's/^    if get<u32>(u + WAS_REFUSED) != 0 { forget(u) }$//' "a refused block leaves what the plug-in holds" "it goes on with a key that nobody holds"
cat "$work"/*.verdict
if grep -q "^FAIL" "$work"/*.verdict; then exit 1; fi
