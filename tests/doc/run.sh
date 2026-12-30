#!/bin/sh
# sh tests/doc/run.sh NEW_FOLDER   A plug-in's own data beside its controls, with
# the tape recorder in tests/doc/tape: saved, loaded, handed to the sound and taken
# from it, a song from one process opened in another, three threads at once. On a
# Mac also with address and thread checks. Then faults planted in the edge, each of
# which has to be caught. FAULTS=no leaves those out and says so.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
mkdir "$1"
work=$(cd "$1" && pwd)
mkdir "$work/kit"
{ tr '\n' ' ' <workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\([^"*/]*\).*/\1/p' | sort -u >"$work/folders"
while read -r folder; do cp -R "$folder" "$work/kit/"; done <"$work/folders"
cp LICENSE STEINBERG-LICENSE.txt "$work/kit/"
cp -R tests/doc/tape "$work/kit/"
sed 's/members: \[/members: ["tape", /' workspace.blood >"$work/kit/workspace.blood"
(cd "$work/kit" && blood pkg lock --offline >/dev/null)
# The test turns a Mac's main loop, as a host does.
loop=
if test "$(uname -s)" = Darwin; then loop="-framework CoreFoundation"; fi
make() { # name, sanitizer: the plug-in and the test program
    (cd "$work/kit" && EDGE_CHECK=$2 sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/$1") >"$work/$1.txt" 2>&1 ||
        { tail -8 "$work/$1.txt" >&2; exit 3; }
    find "$work/$1/tape.vst3/Contents/MacOS" "$work/$1/tape.vst3/Contents/$(uname -m)-linux" -type f 2>/dev/null | head -1 >"$work/$1.library"
    # The thread check cannot look into the system's atomics: tests/life/see.c shows it.
    see=
    if test "$2" = thread; then
        see="$work/see.dylib"
        clang -Wall -Wextra -Werror -fsanitize=thread -dynamiclib tests/life/see.c -install_name "$see" -o "$see"
    fi
    # shellcheck disable=SC2086
    clang -std=gnu11 -O1 -Wall -Wextra -Werror ${2:+-fsanitize=$2} -rdynamic tests/doc/doc.c $see -lm -ldl -pthread $loop -o "$work/doc-$1"
}
make plain ""
library=$(cat "$work/plain.library")
"$work/doc-plain" "$library"
written=$("$work/doc-plain" "$library" write "$work/song")
opened=$("$work/doc-plain" "$library" open "$work/song")
test "${written#write: }" = "${opened#open: }" || { echo "FAIL $written, but $opened" >&2; exit 1; }
echo "ok      written by one process, opened by another: ${opened#open: }"
if test "$(uname -s)" = Darwin; then
    make checked address
    "$work/doc-checked" "$(cat "$work/checked.library")" 4000 8
    make threads thread
    "$work/doc-threads" "$(cat "$work/threads.library")" 4000 8
fi

# A copy of the edge in which the stop of the controller's clock stands still
# for a moment (tests/doc/stands.py): the controller ended on another thread
# while the loop turns. Linux keeps no clock.
if test "$(uname -s)" = Darwin; then
    python3 -B tests/doc/stands.py "$work/kit/pkg/vst3/edge"
    (cd "$work/kit" && sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/stands") >"$work/stands.txt" 2>&1 || { tail -8 "$work/stands.txt" >&2; exit 3; }
    cp pkg/vst3/edge/clock.blood "$work/kit/pkg/vst3/edge/clock.blood"
    DOC_PAUSED=1 "$work/doc-plain" "$(find "$work/stands/tape.vst3/Contents/MacOS" -type f | head -1)" 200 1 >"$work/stands.out" 2>&1 || { tail -30 "$work/stands.out" >&2; exit 1; }
    grep "terminate on another thread" "$work/stands.out"
    echo "ok      the same with that thread standing in the stop of the clock"
fi

# A plug-in without the eleven names is built as before; one with ten of them is refused.
sed 's/, "orng_doc_seal"//' tests/doc/tape/package.blood >"$work/kit/tape/package.blood"
sed '/^@export("orng_doc_seal")$/d' tests/doc/tape/main.blood >"$work/kit/tape/main.blood"
if (cd "$work/kit" && sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/ten") >"$work/ten.txt" 2>&1; then
    echo "FAIL a plug-in with ten of the eleven names was built" >&2; exit 1
fi
grep -q "also has to export orng_doc_seal" "$work/ten.txt" || { tail -3 "$work/ten.txt" >&2; exit 1; }
echo "ok      ten of the eleven names: the build says which one is missing"
cp tests/doc/tape/package.blood tests/doc/tape/main.blood "$work/kit/tape/"

if test "${FAULTS:-}" = no; then echo "NOT RUN faults planted in the edge: left out by FAULTS=no"; exit 0; fi
# Each fault: one place in the copy of the edge is broken, the test has to fail, the place is put back.
edge="$work/kit/pkg/vst3/edge"
cp "$edge/saved.blood" "$work/saved.good"
cp "$edge/unit.blood" "$work/unit.good"
cp "$edge/component.blood" "$work/component.good"
missed=0
count=0
plant() { # name, file, as it is, broken, what is lost, and "thread" if only the thread check can see it
    if test "${6:-}" = thread && test "$(uname -s)" != Darwin; then
        echo "NOT RUN planted, $5: only the thread check sees it, and that runs on a Mac"; return 0
    fi
    count=$((count+1))
    python3 -B - "$edge/$2" "$3" "$4" <<'PLANT' || { echo "FAIL $1: its place is not in $2 any more" >&2; exit 1; }
import sys
path, old, new = sys.argv[1:]
text = open(path, encoding="utf-8").read()
if text.count(old) != 1:
    sys.exit(1)
open(path, "w", encoding="utf-8").write(text.replace(old, new))
PLANT
    (cd "$work/kit" && EDGE_CHECK=${6:-} sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/fault-$1") >"$work/fault-$1.txt" 2>&1 ||
        { tail -8 "$work/fault-$1.txt" >&2; exit 3; }
    broken=$(find "$work/fault-$1/tape.vst3/Contents/MacOS" "$work/fault-$1/tape.vst3/Contents/$(uname -m)-linux" -type f 2>/dev/null | head -1)
    program=doc-plain
    if test "${6:-}" = thread; then program=doc-threads; fi
    # Caught means that the test ran and said what is wrong: a FAIL line of its own or the thread check's SUMMARY.
    status=0
    "$work/$program" "$broken" 4000 8 >"$work/fault-$1.out" 2>&1 || status=$?
    said=$(grep -m1 -e '^FAIL' -e '^SUMMARY' "$work/fault-$1.out" | cut -c1-150 || true)
    if test "$status" = 126 || test "$status" = 127; then echo "FAIL $1: the test did not start: $(tail -1 "$work/fault-$1.out")" >&2; exit 1; fi
    if test "$status" = 0 || test -z "$said"; then echo "FAIL $1: $5: NOT CAUGHT"; missed=$((missed+1))
    else echo "ok      planted, $5: caught ($said)"; fi
    cp "$work/saved.good" "$edge/saved.blood"
    cp "$work/unit.good" "$edge/unit.blood"
    cp "$work/component.good" "$edge/component.blood"
}
plant number saved.blood '    if serial < get<u64>(u + KEPT_NUMBER) { return doc }
' '' 'a take of the song before replaces a loaded song'
plant sum saved.blood ' || get<u64>(room) != sum.finish()) { whole = false }' ') { whole = false }' 'the check sum is not compared'
plant tag saved.blood 'head != 16 || get<u32>(room) != DOC_TAG' 'head != 16' 'any tag is taken'
plant version saved.blood ' || get<u32>(room + 4) != DOC_VERSION' '' 'any version of the frame is taken'
plant empty unit.blood '    let left = if own { keep_loaded(u, doc, serial) } else { [0u64; 2] }' '    let left = if own && doc != 0 { keep_loaded(u, doc, serial) } else { [0u64; 2] }' 'an old song does not empty the kept document'
plant silent unit.blood '    if own { offer_loaded(u, twin) }' '    if own && doc != 0 { offer_loaded(u, twin) }' 'an old song does not empty the sound'
plant early unit.blood '        let .Some(loaded) = load_doc(u, stream) else { return NO }' '        let .Some(loaded) = load_doc(u, stream) else { return OK }' 'a refused document is called loaded'
plant hand component.blood '        hand_kept(u, memory, true)
' '' 'a new sound does not get the kept document'
plant joined component.blood '        join_sound(u, memory)
        hand_kept(u, memory, true)
' '        hand_kept(u, memory, true)
        join_sound(u, memory)
' 'a new sound gets a document before orng_join_sound'
plant seal saved.blood '    let last = orng.native.Plugin.doc_seal(memory)' '    let last = 0u64' 'a take cut off by switching off is lost'
plant taken saved.blood '    orng.native.Native.store_8(u + TAKEN, serial << 32, 5)
    let spare' '    let spare' 'after a load nothing the sound makes is kept'
plant spare saved.blood '    if spare != 0 {
        // The main' '    if false {
        // The main' 'what the sound gives back is never given up'
plant twice saved.blood '        if waiting != 0 {' '        if false {' 'a second document given back pushes the first one out'
plant back saved.blood '    if unread != 0 { orng.native.Plugin.doc_back(memory, unread) }' '' 'an overtaken take is not handed back'
plant forget saved.blood '    for old in unhook_loaded(u, true) { if old != 0 { orng.native.Plugin.doc_drop(old) } }
    for i in 0..3u64 {' '    for i in 0..3u64 {' 'a load that no block saw is not given up at the end'
plant unread unit.blood '    let unread = if own { unread_loaded(u) } else { 0 }' '    let unread = 0u64' 'a load overtaken by the next is never given up'
plant pin saved.blood '    let doc = if kept != 0 { orng.native.Plugin.doc_hold(kept) } else { 0 }
    [doc,' '    let doc = kept
    [doc,' 'a save gives up a document that it never held'
plant cross unit.blood '        if own { pinned = pin_kept(u) }
        looked(u)' '        looked(u)
        for _ in 0..20u32 { let _ = orng.native.Native.give_way() }
        look(u)
        if own { pinned = pin_kept(u) }
        looked(u)' 'a save beside a load on another thread: the controls of one song with the document of the other'
plant apart unit.blood '    if own { offer_loaded(u, twin) }
    post(u, u + PENDING, values, serial)' '    post(u, u + PENDING, values, serial)
    if own { offer_loaded(u, twin) }' 'the document travels one message behind its controls'
plant stale saved.blood '    let unread = unhook_loaded(u, true) // a load that no block saw is in the kept document' '    let unread = [0u64; 3]' 'a song loaded while switched off is offered to the new sound twice'
plant late saved.blood '    put<u64>(to, serial)
    put<u64>(to + SLOT_DOC, doc)
    put<u64>(to + SLOT_DOC + 8, WAITS)
    let back = orng.native.Native.swap_4(box + DOC_MIDDLE, get<u32>(box + DOC_BACK) | DOC_FRESH, 5) & ~DOC_FRESH' '    put<u64>(to + SLOT_DOC, doc)
    put<u64>(to + SLOT_DOC + 8, WAITS)
    let back = orng.native.Native.swap_4(box + DOC_MIDDLE, get<u32>(box + DOC_BACK) | DOC_FRESH, 5) & ~DOC_FRESH
    put<u64>(to, serial)' 'a take is sent before its number is written' thread
plant count saved.blood '    // fetched: who reads this count first and fetches then has it.
    made_one(u)
' '    // fetched: who reads this count first and fetches then has it.
' 'the sound never counts what it made, and with no window a take is not told: not by the clock, not at the stop'
plant waits saved.blood '    if made_waits(u) { tell_made(u) }
}' '    if last != 0 { tell_made(u) }
}' 'a finished take that nobody has taken in is not told when the sound stops'
echo "NOT RUN planted, the stop of the clock has no hold of its own on the clock's memory: only Windows shows it, in the copy of tests/doc/stands.py; a Mac's timer holds that memory by itself"
echo "$count faults planted, $((count-missed)) caught, $missed not"
test "$missed" = 0
