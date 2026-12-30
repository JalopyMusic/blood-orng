#!/bin/sh
# sh tests/doc/steps.sh NEW_FOLDER   A window that edits a plug-in's own data, and
# steps back and forward: the tape recorder of tests/doc/tape with the files in
# tests/doc/steps, and steps.m as its DAW and its hands. First the whole list of
# doc.c on this recorder, because its takes go another way through the edge once
# it can be edited. Then the window, plain and with address and thread checks.
# Then faults planted in the edge, each of which has to be caught. FAULTS=no
# leaves those out and says so. A Mac only: the window is a Mac's.
# Nothing appears on the screen, no sound.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
if test "$(uname -s)" != Darwin; then echo "NOT RUN steps: the test's window is a Mac's"; exit 0; fi
mkdir "$1"
work=$(cd "$1" && pwd)
mkdir "$work/kit"
{ tr '\n' ' ' <workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\([^"*/]*\).*/\1/p' | sort -u >"$work/folders"
while read -r folder; do cp -R "$folder" "$work/kit/"; done <"$work/folders"
cp LICENSE STEINBERG-LICENSE.txt "$work/kit/"
cp -R tests/doc/tape "$work/kit/"
cp tests/doc/steps/edits.blood tests/doc/steps/window.blood tests/doc/steps/package.blood "$work/kit/tape/"
sed 's/members: \[/members: ["tape", /' workspace.blood >"$work/kit/workspace.blood"
(cd "$work/kit" && blood pkg lock --offline >/dev/null)
make() { # name, sanitizer: the plug-in and the test program
    (cd "$work/kit" && EDGE_CHECK=$2 sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/$1") >"$work/$1.txt" 2>&1 ||
        { tail -8 "$work/$1.txt" >&2; exit 3; }
    # The thread check cannot look into the system's atomics: tests/life/see.c shows it.
    see=
    if test "$2" = thread; then
        see="$work/see.dylib"
        clang -Wall -Wextra -Werror -fsanitize=thread -dynamiclib tests/life/see.c -install_name "$see" -o "$see"
    fi
    # shellcheck disable=SC2086
    clang -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-unused-function ${2:+-fsanitize=$2} -rdynamic tests/doc/steps.m $see \
        -framework AppKit -o "$work/steps-$1"
}
make plain ""
loop="-framework CoreFoundation" # the list turns a Mac's main loop, as a host does
# shellcheck disable=SC2086
clang -std=gnu11 -O1 -Wall -Wextra -Werror -rdynamic tests/doc/doc.c -lm -ldl -pthread $loop -o "$work/doc-plain"
echo "The list of tests/doc/doc.c on the recorder that can be edited:"
"$work/doc-plain" "$work/plain/tape.vst3/Contents/MacOS/tape" 4000 8
echo "The window:"
"$work/steps-plain" "$work/plain/tape.vst3" 3000
"$work/steps-plain" "$work/plain/tape.vst3" inside
echo "With no window open:"
"$work/steps-plain" "$work/plain/tape.vst3" closed
"$work/steps-plain" "$work/plain/tape.vst3" late
make checked address
"$work/steps-checked" "$work/checked/tape.vst3" 3000 >"$work/checked.out" 2>&1 || { tail -30 "$work/checked.out" >&2; exit 1; }
"$work/steps-checked" "$work/checked/tape.vst3" inside >>"$work/checked.out" 2>&1 || { tail -30 "$work/checked.out" >&2; exit 1; }
"$work/steps-checked" "$work/checked/tape.vst3" closed >>"$work/checked.out" 2>&1 || { tail -30 "$work/checked.out" >&2; exit 1; }
"$work/steps-checked" "$work/checked/tape.vst3" late >>"$work/checked.out" 2>&1 || { tail -30 "$work/checked.out" >&2; exit 1; }
tail -1 "$work/checked.out"
echo "ok      the same with the address check"
make threads thread
"$work/steps-threads" "$work/threads/tape.vst3" 3000 >"$work/threads.out" 2>&1 || { tail -30 "$work/threads.out" >&2; exit 1; }
"$work/steps-threads" "$work/threads/tape.vst3" inside >>"$work/threads.out" 2>&1 || { tail -30 "$work/threads.out" >&2; exit 1; }
"$work/steps-threads" "$work/threads/tape.vst3" closed >>"$work/threads.out" 2>&1 || { tail -30 "$work/threads.out" >&2; exit 1; }
"$work/steps-threads" "$work/threads/tape.vst3" late >>"$work/threads.out" 2>&1 || { tail -30 "$work/threads.out" >&2; exit 1; }
tail -1 "$work/threads.out"
echo "ok      the same with the thread check"

# With two of the three names a plug-in is refused.
sed 's/, "orng_doc_steps"//' tests/doc/steps/package.blood >"$work/kit/tape/package.blood"
sed '/^@export("orng_doc_steps")$/d' tests/doc/steps/edits.blood >"$work/kit/tape/edits.blood"
if (cd "$work/kit" && sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/two") >"$work/two.txt" 2>&1; then
    echo "FAIL a plug-in with two of the three names was built" >&2; exit 1
fi
grep -q "also has to export orng_doc_steps" "$work/two.txt" || { tail -3 "$work/two.txt" >&2; exit 1; }
echo "ok      two of the three names: the build says which one is missing"
cp tests/doc/steps/package.blood tests/doc/steps/edits.blood "$work/kit/tape/"

# The eleven names and a window, without the three: the window still hears of new documents.
eleven() { # on, or off again
    if test "$1" = on; then
        rm "$work/kit/tape/edits.blood"
        sed '/"orng_doc_edit"/d' tests/doc/steps/package.blood >"$work/kit/tape/package.blood"
    else
        cp tests/doc/steps/package.blood tests/doc/steps/edits.blood "$work/kit/tape/"
    fi
}
eleven on
(cd "$work/kit" && sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/eleven") >"$work/eleven.txt" 2>&1 || { tail -8 "$work/eleven.txt" >&2; exit 3; }
eleven off
"$work/steps-plain" "$work/eleven/tape.vst3" eleven
"$work/steps-plain" "$work/eleven/tape.vst3" closed >"$work/eleven-closed.out" 2>&1 || { tail -30 "$work/eleven-closed.out" >&2; exit 1; }
"$work/steps-plain" "$work/eleven/tape.vst3" late >>"$work/eleven-closed.out" 2>&1 || { tail -30 "$work/eleven-closed.out" >&2; exit 1; }
echo "ok      the eleven names with no window open: the same nine steps, and the nine of looks that come to nothing and of plug-ins that go"

# The same recorder as an instrument that hears everything. Its sound lives on
# while it is switched off, so what the window does meanwhile has to reach it later.
player() { # on, or off again
    if test "$1" = off; then
        rm "$work/kit/tape/player.blood"
        cp tests/doc/tape/main.blood tests/doc/steps/package.blood "$work/kit/tape/"
        return
    fi
    cp tests/doc/steps/player.blood "$work/kit/tape/"
    for name in describe controls text packet open clear close process_held; do
        sed "s/^@export(\"orng_$name\")\$/@c_fn(\"tape_$name\")/" "$work/kit/tape/main.blood" >"$work/kit/tape/main.new"
        mv "$work/kit/tape/main.new" "$work/kit/tape/main.blood"
        sed "s/\"orng_$name\", *//; s/\"orng_$name\",\$//" "$work/kit/tape/package.blood" >"$work/kit/tape/package.new"
        mv "$work/kit/tape/package.new" "$work/kit/tape/package.blood"
    done
    sed 's/symbols: \[/symbols: ["orng_inst_*", "tape_*", /' "$work/kit/tape/package.blood" >"$work/kit/tape/package.new"
    mv "$work/kit/tape/package.new" "$work/kit/tape/package.blood"
}
player on
for check in "" address thread; do
    (cd "$work/kit" && EDGE_CHECK=$check sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/player$check") >"$work/player$check.txt" 2>&1 || { tail -8 "$work/player$check.txt" >&2; exit 3; }
    case "$check" in address) with=checked ;; thread) with=threads ;; *) with=plain ;; esac
    "$work/steps-$with" "$work/player$check/tape.vst3" 3000 >"$work/player$check.out" 2>&1 || { tail -30 "$work/player$check.out" >&2; exit 1; }
    "$work/steps-$with" "$work/player$check/tape.vst3" closed >>"$work/player$check.out" 2>&1 || { tail -30 "$work/player$check.out" >&2; exit 1; }
    "$work/steps-$with" "$work/player$check/tape.vst3" late >>"$work/player$check.out" 2>&1 || { tail -30 "$work/player$check.out" >&2; exit 1; }
done
echo "ok      the same window on an instrument, plain, with the address check and with the thread check"
player off

# The sound thread held still between taking the rows that wait and looking for a loaded song: a call
# that the edge never makes stands there in this copy, and the tape recorder passes it on to the test.
# Once as the effect and once as the instrument, each has that place of its own.
for file in process instrument; do
    python3 -B - "$work/kit/pkg/vst3/edge/$file.blood" <<'PAUSE'
import sys
text = open(sys.argv[1], encoding="utf-8").read()
old = "    let waiting = fetch_steps(u)\n    apply_pending(u)\n"
if text.count(old) != 1:
    sys.exit("the place for the pause is not in " + sys.argv[1] + " any more")
open(sys.argv[1], "w", encoding="utf-8").write(text.replace(old, old.replace("\n", "\n    orng.native.Plugin.doc_drop(0)\n", 1)))
PAUSE
done
# And a look held still after it has taken in what the sound made, before it writes down how much that was.
python3 -B - "$work/kit/pkg/vst3/edge/steps.blood" <<'PAUSE'
import sys
text = open(sys.argv[1], encoding="utf-8").read()
old = "    orng.native.Native.store_4(d + D_LOOKED, made, 5)\n"
if text.count(old) != 1:
    sys.exit("the place for the pause is not in " + sys.argv[1] + " any more")
open(sys.argv[1], "w", encoding="utf-8").write(text.replace(old, "    orng.native.Plugin.doc_drop(0)\n" + old))
PAUSE
(cd "$work/kit" && sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/seam") >"$work/seam.txt" 2>&1 || { tail -8 "$work/seam.txt" >&2; exit 3; }
player on
(cd "$work/kit" && sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/seam-player") >"$work/seam-player.txt" 2>&1 || { tail -8 "$work/seam-player.txt" >&2; exit 3; }
player off
for file in process instrument steps; do cp "pkg/vst3/edge/$file.blood" "$work/kit/pkg/vst3/edge/$file.blood"; done
"$work/steps-plain" "$work/seam/tape.vst3" seam
"$work/steps-plain" "$work/seam-player/tape.vst3" seam
"$work/steps-plain" "$work/seam/tape.vst3" order
"$work/steps-plain" "$work/seam-player/tape.vst3" order
# And a copy in which the clock says each time it comes into the controller, and
# in which the last release of a unit says so between its count and the stop of the clock.
python3 -B - "$work/kit/pkg/vst3/edge/clock.blood" "$work/kit/pkg/vst3/edge/unit.blood" <<'PAUSE'
import sys
places = [("        if !goes { return }\n", "        if !goes { return }\n        orng.native.Plugin.doc_drop(0)\n"),
          ("    if left != 0 { return left }\n    clock_stop(u)\n", "    if left != 0 { return left }\n    orng.native.Plugin.doc_drop(0)\n    clock_stop(u)\n")]
for path, (old, new) in zip(sys.argv[1:], places):
    text = open(path, encoding="utf-8").read()
    if text.count(old) != 1:
        sys.exit("the place for the call is not in " + path + " any more")
    open(path, "w", encoding="utf-8").write(text.replace(old, new))
PAUSE
(cd "$work/kit" && sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/ticks") >"$work/ticks.txt" 2>&1 || { tail -8 "$work/ticks.txt" >&2; exit 3; }
(cd "$work/kit" && EDGE_CHECK=address sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/ticks-checked") >"$work/ticks-checked.txt" 2>&1 || { tail -8 "$work/ticks-checked.txt" >&2; exit 3; }
for file in clock unit; do cp "pkg/vst3/edge/$file.blood" "$work/kit/pkg/vst3/edge/$file.blood"; done
"$work/steps-plain" "$work/ticks/tape.vst3" ticks
"$work/steps-plain" "$work/ticks/tape.vst3" dying
"$work/steps-checked" "$work/ticks-checked/tape.vst3" dying >"$work/dying-checked.out" 2>&1 || { tail -30 "$work/dying-checked.out" >&2; exit 1; }
echo "ok      the same with the address check"

if test "${FAULTS:-}" = no; then echo "NOT RUN faults planted in the edge: left out by FAULTS=no"; exit 0; fi
# Each fault: one place in the copy of the edge is broken, the test has to fail, the place is put back.
edge="$work/kit/pkg/vst3/edge"
mkdir "$work/good"
for file in steps door saved instrument process clock controller component unit link; do cp "$edge/$file.blood" "$work/good/$file.blood"; done
for file in window package; do cp "$edge/../../native/$file.blood" "$work/good/native-$file.blood"; done
missed=0
count=0
# name, files of the edge, as it is, broken, what is lost, and where it shows.
# Several places in one fault: a line of four dashes between them, in both
# texts; the first place is in the first file, the next in the next, and
# the last file has all that follow. Where it shows: nothing for the window
# with 3000 keys, "thread" if only the thread check can see it there, "list"
# for the list of doc.c, "eleven" for the plug-in without the three names,
# "player" for the instrument, "seam" and "seam-player" for the sound held
# still in a block, "closed", "late", "order", "ticks" and "dying" for those
# of steps.m with no window open, "closed-eleven" for the first of them
# without the three names, "inside" for a window in a function of its own.
plant() {
    count=$((count+1))
    python3 -B - "$edge" "$2" "$3" "$4" <<'PLANT' || { echo "FAIL $1: its place is not in $2 any more" >&2; exit 1; }
import re
import sys
edge, files, old, new = sys.argv[1:]
files = files.split()
olds, news = re.split(r"(?m)^----\n", old), re.split(r"(?m)^----\n", new)
if len(olds) != len(news):
    sys.exit(1)
texts = {}
for i, (was, becomes) in enumerate(zip(olds, news)):
    path = edge + "/" + files[min(i, len(files) - 1)]
    text = texts[path] if path in texts else open(path, encoding="utf-8").read()
    if text.count(was) != 1:
        sys.exit(1)
    texts[path] = text.replace(was, becomes)
for path, text in texts.items():
    open(path, "w", encoding="utf-8").write(text)
PLANT
    check=
    if test "${6:-}" = thread; then check=thread; fi
    case "${6:-}" in eleven|closed-eleven) eleven on ;; esac
    case "${6:-}" in player|seam-player) player on ;; esac
    (cd "$work/kit" && EDGE_CHECK=$check sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/fault-$1") >"$work/fault-$1.txt" 2>&1 ||
        { tail -8 "$work/fault-$1.txt" >&2; exit 3; }
    case "${6:-}" in eleven|closed-eleven) eleven off ;; esac
    case "${6:-}" in player|seam-player) player off ;; esac
    # Caught means that the test ran and said what is wrong: a FAIL line of its own or the thread check's SUMMARY.
    status=0
    case "${6:-}" in
        thread) "$work/steps-threads" "$work/fault-$1/tape.vst3" 3000 >"$work/fault-$1.out" 2>&1 || status=$? ;;
        list) "$work/doc-plain" "$work/fault-$1/tape.vst3/Contents/MacOS/tape" 4000 8 >"$work/fault-$1.out" 2>&1 || status=$? ;;
        eleven) "$work/steps-plain" "$work/fault-$1/tape.vst3" eleven >"$work/fault-$1.out" 2>&1 || status=$? ;;
        closed|closed-eleven) "$work/steps-plain" "$work/fault-$1/tape.vst3" closed >"$work/fault-$1.out" 2>&1 || status=$? ;;
        late|order|ticks|dying|inside) "$work/steps-plain" "$work/fault-$1/tape.vst3" "$6" >"$work/fault-$1.out" 2>&1 || status=$? ;;
        seam|seam-player) "$work/steps-plain" "$work/fault-$1/tape.vst3" seam >"$work/fault-$1.out" 2>&1 || status=$? ;;
        *) "$work/steps-plain" "$work/fault-$1/tape.vst3" 3000 >"$work/fault-$1.out" 2>&1 || status=$? ;;
    esac
    said=$(grep -m1 -e '^FAIL' -e '^SUMMARY' "$work/fault-$1.out" | cut -c1-150 || true)
    if test "$status" = 126 || test "$status" = 127; then echo "FAIL $1: the test did not start: $(tail -1 "$work/fault-$1.out")" >&2; exit 1; fi
    if test "$status" = 0 || test -z "$said"; then echo "FAIL $1: $5: NOT CAUGHT"; missed=$((missed+1))
    else echo "ok      planted, $5: caught ($said)"; fi
    for file in steps door saved instrument process clock controller component unit link; do cp "$work/good/$file.blood" "$edge/$file.blood"; done
    for file in window package; do cp "$work/good/native-$file.blood" "$edge/../../native/$file.blood"; done
}
plant rows steps.blood '        batch_add(b, number, rows, n)
' '' 'a gesture never reaches the sound'
plant whole steps.blood '    drop_doc(docs_send(d + D_DOCS_IN, number, twin))' '    drop_doc(twin)' 'a step back never reaches the sound'
plant order steps.blood '        if number > had {
            had = number
            orng.native.Native.store_8(u + TAKEN, had, 5)
            orng.native.Plugin.doc_rows(' '        if true {
            had = number
            orng.native.Native.store_8(u + TAKEN, had, 5)
            orng.native.Plugin.doc_rows(' 'a gesture from before a step back is done again after it'
plant overtaken steps.blood '        if w.number > had {
            had = w.number' '        if true {
            had = w.number' 'a step back that a load or a new sound has overtaken still reaches the sound'
plant forward steps.blood '    own_piles(d, load)
    empty_pile(d, D_REDO, D_REDO_N)
    push_pile(d, D_UNDO, D_UNDO_N, kept)' '    own_piles(d, load)
    push_pile(d, D_UNDO, D_UNDO_N, kept)' 'a new gesture leaves the steps forward in their place'
plant take steps.blood '    empty_pile(d, D_REDO, D_REDO_N)
    push_pile(d, D_UNDO, D_UNDO_N, old)' '    drop_doc(old)' 'what the sound records is no step'
plant anew steps.blood '    empty_pile(d, D_UNDO, D_UNDO_N)
    empty_pile(d, D_REDO, D_REDO_N)
    put<u64>(d + D_PILE_LOAD, load)' '    put<u64>(d + D_PILE_LOAD, load)' 'a loaded song keeps the steps of the song before'
plant limit steps.blood '    if get<u32>(d + D_UNDO_N) + get<u32>(d + D_REDO_N) >= most {' '    if false {' 'more steps are kept than the plug-in asked for'
plant own steps.blood '    if news == get<u32>(data + DATA_OWN) { 1 } else { 2 }' '    2' 'the window is told about its own gesture'
plant deaf door.blood '        if news == 2 {' '        if false {' 'the window is never told that its data is another document'
plant inside door.blood '    if get<u32>(door(v) + INSIDE) != 0 { return }
' '' 'news that comes while the window is in a function of its own is lost' inside
plant dirty door.blood '    if get<u64>(d + WINDOW_HANDLE) != 0 { tell_work(get<u64>(v + OWNER)) }
' '' 'the host never hears that the project changed'
plant again steps.blood '        if get<u64>(row + ROW_NUMBER) > stamp {' '        if false {' 'a take that the sound finished without a gesture stays without it'
plant under steps.blood '        push_under(d, made)
        return' '        drop_doc(made)
        return' 'a take from before a step back is thrown away'
plant opened steps.blood '    let step = get<u64>(d + D_STEP)
    if step > load { step } else { load }
}' '    load
}' 'a new sound still gets a step that was sent while there was none'
plant left steps.blood '    empty_pile(d, D_UNDO, D_UNDO_N)
    empty_pile(d, D_REDO, D_REDO_N)
    prune_rows(d, 0xFFFFFFFFFFFFFFFF)' '    prune_rows(d, 0xFFFFFFFFFFFFFFFF)' 'the steps are not given up at the end'
plant sealed steps.blood '    if last != 0 { accept_made(u, d, last, orng.native.Native.load_8(u + TAKEN, 5), load) }' '    drop_doc(last)' 'with a window that edits, a take cut off by switching off is lost' list
plant shared steps.blood '    w.batch = orng.native.Native.swap_8(d + D_BATCH, 0, 5)
    let box = d + D_DOCS_IN' '    w.batch = get<u64>(d + D_BATCH)
    let box = d + D_DOCS_IN' 'the sound reads the waiting gestures without taking them' thread
plant refuses door.blood '    if window == 0 { data_close(d + DATA); return false }' '    if window == 0 { return false }' 'a window that read its document and then refused to open keeps it for good'
plant answer door.blood ' && e.kind != orng.native.WINDOW_RESIZED && e.kind != orng.native.WINDOW_DATA)' ' && e.kind != orng.native.WINDOW_RESIZED)' 'a control moved in the answer to news counts as an edit by hand'
plant loaded saved.blood '    doc_news(u, false)' '    doc_news(u, true)' 'a song that was only loaded is told to the host as a change'
plant seam process.blood '    let waiting = fetch_steps(u)
    apply_pending(u)
' '    apply_pending(u)
    orng.native.Plugin.doc_drop(0)
    let waiting = fetch_steps(u)
' 'a gesture for a song just loaded is done to the song before, and lost' seam
plant seam-player instrument.blood '    let waiting = fetch_steps(u)
    apply_pending(u)
' '    apply_pending(u)
    orng.native.Plugin.doc_drop(0)
    let waiting = fetch_steps(u)
' 'in an instrument a gesture for a song just loaded is done to the song before, and lost' seam-player
plant plain steps.blood '        let old = collect_made(p)' '        let old = 0u64' 'without the three names a window does not hear of what the sound makes' eleven
plant wake instrument.blood '    if memory != 0 && steps_asleep(u) { hand_kept(u, memory, false) }
' '' 'an instrument never hears what its window edited while it was switched off' player
plant empty saved.blood '    if doc == 0 && (new || kept != 0) { return }' '    if doc == 0 { return }' 'an instrument goes on playing a tape that was undone to nothing while it was switched off' player
plant count saved.blood '    // fetched: who reads this count first and fetches then has it.
    made_one(u)
' '    // fetched: who reads this count first and fetches then has it.
' 'the sound never counts what it made, and with no window open a take leaves the project unmarked' closed
plant look steps.blood '        take_in(p)
        desk_leave(d)
    }
    true' '        desk_leave(d)
    }
    true' 'the clock sees that a take waits and does not let it be taken in' closed
plant start controller.blood '            tell_work(u)
            clock_start(u)' '            tell_work(u)' 'the controller keeps no clock, and with no window open a take leaves the project unmarked' closed
plant mode "../../native/window.blood ../../native/package.blood" '    @c_symbol("kCFRunLoopCommonModes") pub fn common_modes() -> std.ffi.Ptr<u64>
----
"kCGColorSpaceSRGB", "kCFRunLoopCommonModes",' '    @c_symbol("kCFRunLoopDefaultMode") pub fn common_modes() -> std.ffi.Ptr<u64>
----
"kCGColorSpaceSRGB", "kCFRunLoopDefaultMode",' 'the clock stands still while the host is in a menu or a dialog' closed
plant twice clock.blood '    put<u32>(u + HOST_KNOWS, work)
    if tell_changed(u) == 0 && get<u32>(u + HOST_KNOWS) == work { put<u32>(u + HOST_KNOWS, knew) }' '    let _ = tell_changed(u)' 'the host is told of one change again with every picture' closed
plant stop saved.blood '        if ended != 0 { made_one(u) }
        // No block follows. The controller hears here of all that nobody has
        // taken in: on Linux it has no clock.
        if made_waits(u) { tell_made(u) }' '        if ended != 0 { made_one(u) }' 'the stop tells the controller nothing, and the host hears only when the clock comes by' closed
plant waits saved.blood '        if made_waits(u) { tell_made(u) }' '        if ended != 0 { tell_made(u) }' 'a finished take that nobody has taken in is not told when the sound stops' closed
plant stop-eleven saved.blood '    if last != 0 { made_one(u) }
    if made_waits(u) { tell_made(u) }' '    if last != 0 { made_one(u) }' 'without the three names the stop tells the controller nothing' closed-eleven
plant waits-eleven saved.blood '    if made_waits(u) { tell_made(u) }
}' '    if last != 0 { tell_made(u) }
}' 'without the three names a finished take that nobody has taken in is not told when the sound stops' closed-eleven
plant gaveway steps.blood '    if orng.native.Native.swap_4(p + STREAMING, 1, 5) != 0 { return }
    let d = get<u64>(p + DESK)
    let made = orng.native.Native.load_4(d + D_MADE, 5)' '    let d = get<u64>(p + DESK)
    let made = orng.native.Native.load_4(d + D_MADE, 5)
    if orng.native.Native.swap_4(p + STREAMING, 1, 5) != 0 { orng.native.Native.store_4(d + D_LOOKED, made, 5); return }' 'a look that gave way to a save counts as a look, and the take is never told' late
plant round clock.blood '    put<u32>(u + HOST_KNOWS, work)
    if tell_changed(u) == 0 && get<u32>(u + HOST_KNOWS) == work { put<u32>(u + HOST_KNOWS, knew) }' '    if tell_changed(u) != 0 { put<u32>(u + HOST_KNOWS, work) }' 'a host that gives the handler again inside its setDirty goes round without end' late
plant noface clock.blood '!= OK || two == 0 { return 2 }' '!= OK || two == 0 { return 0 }' 'a host that cannot hear it is asked with every picture' late
plant handler controller.blood '            tell_work(u)
            clock_start(u)' '            clock_start(u)' 'work that found no handler is not told when the host gives one' late
plant unheld clock.blood '            goes = unit_take(u)
----
        let _ = unit_drop(u)
' '            goes = true
----
' 'the call of the clock does not hold the controller, and a host that lets go of it inside setDirty frees it under that call' late
plant dying "clock.blood unit.blood clock.blood" '            goes = unit_take(u)
----
    if left != 0 { return left }
    clock_stop(u)
----
        if !goes { return }
' '            let _ = unit_hold(u)
            goes = true
----
    if left != 0 { return left }
    orng.native.Plugin.doc_drop(0)
    clock_stop(u)
----
        if !goes { return }
        orng.native.Plugin.doc_drop(0)
' 'the clock takes a controller whose last holder has just let go on another thread, and it is ended twice' dying
plant told clock.blood '        if desk_waits(u) { let _ = host_look(u) } else { tell_work(u) }' '        if desk_waits(u) { let _ = host_look(u) }' 'a gesture in a window that closed before its next picture is told to nobody'
plant asks steps.blood '        let left = get<u32>(u + DESK_ASKS)
        if left == 0 || get<u64>(u + OTHER) == 0 { return 0 }
        put<u32>(u + DESK_ASKS, left - 1)
' '        if get<u64>(u + OTHER) == 0 { return 0 }
' 'the clock asks for the desk through the host four times a second for ever' late
plant joined link.blood '        put<u32>(u + DESK_ASKS, DESK_ASK_TIMES) // the controller'"'"'s clock may ask for the desk again
' '' 'after a new connection the clock does not ask for the desk again' late
plant given clock.blood '    put<u32>(u + DESK_ASKS, DESK_ASK_TIMES)
' '' 'after a handler given anew the clock does not ask for the desk again' late
plant wait clock.blood '    if !home { while orng.native.Native.load_4(k + K_INSIDE, 5) != 0 { let _ = orng.native.Native.give_way() } }
' '' 'terminate from another thread comes back while the clock is still in the controller' late
plant counted steps.blood '    orng.native.Native.store_4(d + D_LOOKED, made, 5)
' '    orng.native.Plugin.doc_drop(0)
    orng.native.Native.store_4(d + D_LOOKED, orng.native.Native.load_4(d + D_MADE, 5), 5)
' 'a take made while a look was on its way counts as looked at, and is never told' order
plant term "component.blood clock.blood" '        clock_stop(u) // first of all: nothing calls into a controller that is ending
----
        if !goes { return }
' '----
        if !goes { return }
        orng.native.Plugin.doc_drop(0)
' 'the clock goes on coming into a controller after its terminate' ticks
plant back "controller.blood clock.blood" '            if h == 0 { clock_stop(u) }
----
        if !goes { return }
' '----
        if !goes { return }
        orng.native.Plugin.doc_drop(0)
' 'the clock goes on after the host has taken its handler back' ticks
echo "$count faults planted, $((count-missed)) caught, $missed not"
test "$missed" = 0
