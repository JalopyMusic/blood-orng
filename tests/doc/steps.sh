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
clang -std=gnu11 -O1 -Wall -Wextra -Werror -rdynamic tests/doc/doc.c -lm -ldl -pthread -o "$work/doc-plain"
echo "The list of tests/doc/doc.c on the recorder that can be edited:"
"$work/doc-plain" "$work/plain/tape.vst3/Contents/MacOS/tape" 4000 8
echo "The window:"
"$work/steps-plain" "$work/plain/tape.vst3" 3000
make checked address
"$work/steps-checked" "$work/checked/tape.vst3" 3000 >"$work/checked.out" 2>&1 || { tail -30 "$work/checked.out" >&2; exit 1; }
tail -1 "$work/checked.out"
echo "ok      the same with the address check"
make threads thread
"$work/steps-threads" "$work/threads/tape.vst3" 3000 >"$work/threads.out" 2>&1 || { tail -30 "$work/threads.out" >&2; exit 1; }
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
done
player off
echo "ok      the same window on an instrument, plain, with the address check and with the thread check"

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
(cd "$work/kit" && sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/seam") >"$work/seam.txt" 2>&1 || { tail -8 "$work/seam.txt" >&2; exit 3; }
player on
(cd "$work/kit" && sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/seam-player") >"$work/seam-player.txt" 2>&1 || { tail -8 "$work/seam-player.txt" >&2; exit 3; }
player off
for file in process instrument; do cp "pkg/vst3/edge/$file.blood" "$work/kit/pkg/vst3/edge/$file.blood"; done
"$work/steps-plain" "$work/seam/tape.vst3" seam
"$work/steps-plain" "$work/seam-player/tape.vst3" seam

if test "${FAULTS:-}" = no; then echo "NOT RUN faults planted in the edge: left out by FAULTS=no"; exit 0; fi
# Each fault: one place in the copy of the edge is broken, the test has to fail, the place is put back.
edge="$work/kit/pkg/vst3/edge"
for file in steps door saved instrument process; do cp "$edge/$file.blood" "$work/$file.good"; done
missed=0
count=0
plant() { # name, file, as it is, broken, what is lost; then "thread" if only the thread check can see it, "list" if the list of doc.c does, "eleven" for the plug-in without the three names, "player" for the instrument, "seam" for the sound held still, "seam-player" for that in the instrument
    count=$((count+1))
    python3 -B - "$edge/$2" "$3" "$4" <<'PLANT' || { echo "FAIL $1: its place is not in $2 any more" >&2; exit 1; }
import sys
path, old, new = sys.argv[1:]
text = open(path, encoding="utf-8").read()
if text.count(old) != 1:
    sys.exit(1)
open(path, "w", encoding="utf-8").write(text.replace(old, new))
PLANT
    check=
    if test "${6:-}" = thread; then check=thread; fi
    if test "${6:-}" = eleven; then eleven on; fi
    case "${6:-}" in player|seam-player) player on ;; esac
    (cd "$work/kit" && EDGE_CHECK=$check sh pkg/vst3/edge/bundle.sh tape org.example.tape "$work/fault-$1") >"$work/fault-$1.txt" 2>&1 ||
        { tail -8 "$work/fault-$1.txt" >&2; exit 3; }
    if test "${6:-}" = eleven; then eleven off; fi
    case "${6:-}" in player|seam-player) player off ;; esac
    # Caught means that the test ran and said what is wrong: a FAIL line of its own or the thread check's SUMMARY.
    status=0
    case "${6:-}" in
        thread) "$work/steps-threads" "$work/fault-$1/tape.vst3" 3000 >"$work/fault-$1.out" 2>&1 || status=$? ;;
        list) "$work/doc-plain" "$work/fault-$1/tape.vst3/Contents/MacOS/tape" 4000 8 >"$work/fault-$1.out" 2>&1 || status=$? ;;
        eleven) "$work/steps-plain" "$work/fault-$1/tape.vst3" eleven >"$work/fault-$1.out" 2>&1 || status=$? ;;
        seam|seam-player) "$work/steps-plain" "$work/fault-$1/tape.vst3" seam >"$work/fault-$1.out" 2>&1 || status=$? ;;
        *) "$work/steps-plain" "$work/fault-$1/tape.vst3" 3000 >"$work/fault-$1.out" 2>&1 || status=$? ;;
    esac
    said=$(grep -m1 -e '^FAIL' -e '^SUMMARY' "$work/fault-$1.out" | cut -c1-150 || true)
    if test "$status" = 126 || test "$status" = 127; then echo "FAIL $1: the test did not start: $(tail -1 "$work/fault-$1.out")" >&2; exit 1; fi
    if test "$status" = 0 || test -z "$said"; then echo "FAIL $1: $5: NOT CAUGHT"; missed=$((missed+1))
    else echo "ok      planted, $5: caught ($said)"; fi
    for file in steps door saved instrument process; do cp "$work/$file.good" "$edge/$file.blood"; done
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
plant own steps.blood '    if news == get<u32>(data + DATA_OWN) { 1 } else if worked { 3 } else { 2 }' '    if worked { 3 } else { 2 }' 'the window is told about its own gesture'
plant deaf door.blood '        if news >= 2 {' '        if false {' 'the window is never told that its data is another document'
plant dirty door.blood '        if news != 2 { tell_changed(get<u64>(v + OWNER)) }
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
plant plain steps.blood '            let old = collect_made(p)' '            let old = 0u64' 'without the three names a window does not hear of what the sound makes' eleven
plant wake instrument.blood '    if memory != 0 && steps_asleep(u) { hand_kept(u, memory, false) }
' '' 'an instrument never hears what its window edited while it was switched off' player
plant empty saved.blood '    if doc == 0 && (new || kept != 0) { return }' '    if doc == 0 { return }' 'an instrument goes on playing a tape that was undone to nothing while it was switched off' player
echo "$count faults planted, $((count-missed)) caught, $missed not"
test "$missed" = 0
