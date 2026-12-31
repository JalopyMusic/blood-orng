#!/bin/sh
# sh tests/inst/run.sh NEW_FOLDER   An instrument that hears everything, with
# tests/inst/witness as the plug-in: every message in its order and at its sample,
# sound coming in, the song's place, 200 controls, songs, and on a Mac its window,
# address checks and the thread check. Then faults planted in copies of the edge, each
# of which has to be caught. One fault is not among them, because no run would meet it:
# the mark for lost rows cleared too late, see give_actions. All orders of its steps
# were tried in a model. FAULTS=no leaves the faults out and says so. JOBS says how
# many are built at once.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
mkdir "$1"
work=$(cd "$1" && pwd)
mac=false
if test "$(uname -s)" = Darwin; then mac=true; fi
{ tr '\n' ' ' <workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\([^"*/]*\).*/\1/p' | sort -u >"$work/folders"
kit() { # a copy of the kit with the witness in it
    mkdir "$work/$1"
    while read -r folder; do cp -R "$folder" "$work/$1/"; done <"$work/folders"
    cp LICENSE STEINBERG-LICENSE.txt "$work/$1/"
    cp -R tests/inst/witness "$work/$1/"
    sed 's/members: \[/members: ["witness", /' workspace.blood >"$work/$1/workspace.blood"
    (cd "$work/$1" && blood pkg lock --offline >/dev/null)
}
build() { # kit, sanitizer
    (cd "$work/$1" && EDGE_CHECK=$2 sh pkg/vst3/edge/bundle.sh witness org.example.witness "$work/$1/out") >"$work/$1.txt" 2>&1 || { tail -8 "$work/$1.txt" >&2; return 3; }
}
library() { find "$work/$1/out/witness.vst3/Contents/MacOS" "$work/$1/out/witness.vst3/Contents/$(uname -m)-linux" -type f 2>/dev/null | head -1; }
host() { # name, sanitizer, library
    if $mac; then
        clang -x objective-c -O1 -g -Wall -Wextra -Werror -Wno-deprecated-declarations ${2:+-fsanitize=$2} \
            tests/inst/inst.c ${3:+-x none "$3"} -framework AppKit -o "$work/$1"
    else clang -std=gnu11 -O1 -g -Wall -Wextra -Werror tests/inst/inst.c -rdynamic -lm -ldl -o "$work/$1"; fi
}
kit good
build good "" & first=$!
host inst "" & second=$!
if $mac; then
    # The thread check cannot look into the system's atomics: see.c shows it.
    clang -fsanitize=thread -dynamiclib tests/life/see.c -install_name "$work/see.dylib" -o "$work/see.dylib"
    kit checked; build checked address & third=$!; host inst-checked address & fourth=$!
    kit threads; build threads thread & fifth=$!; host inst-threads thread "$work/see.dylib" & sixth=$!
fi
wait "$first"; wait "$second"
"$work/inst" "$(library good)"
if $mac; then
    wait "$third"; wait "$fourth"; wait "$fifth"; wait "$sixth"
    for one in checked threads; do
        "$work/inst-$one" "$(library "$one")" >"$work/$one.out" 2>&1 || { grep -m3 -e '^FAIL' -e '^SUMMARY' "$work/$one.out" >&2; exit 1; }
    done
    echo "ok      the same with address checks, and with the thread check"
fi
# The witness has no data of its own. Here each stand-in for a document's functions
# crashes: the edge calls none of them, though the two halves share a desk for the joins.
kit nodata
python3 -B - "$work/nodata/pkg/vst3/edge/bundle.sh" <<'CRASH'
import re, sys
path = sys.argv[1]
text = open(path, encoding="utf-8").read()
bad = "provide { std.Unsafe } { std.ffi.MutPtr.from_raw<u64>(16).write(1) };"
text, n = re.subn(r"^(stub orng_doc_\w+ '[^']*' ')((?:-> \w+ )?)\{ (0 )?\}'$", lambda m: f"{m[1]}{m[2]}{{ {bad} {m[3] or ''}}}'", text, flags=re.M)
if n != 14:
    sys.exit(f"FAIL {n} stand-ins for a document's functions, not 14")
open(path, "w", encoding="utf-8").write(text)
CRASH
build nodata ""
"$work/inst" "$(library nodata)" >"$work/nodata.out" 2>&1 || { echo "FAIL a plug-in without data of its own was asked for a document: $(tail -1 "$work/nodata.out")" >&2; exit 1; }
echo "ok      without data of its own a plug-in is never asked for a document"
# One of the two names that bring orng_made's number is refused without the other.
kit half
sed '/^@export("orng_join_window")$/d' tests/inst/witness/joins.blood >"$work/half/witness/joins.blood"
if build half "" 2>/dev/null; then echo "FAIL a plug-in with orng_join_sound and without orng_join_window was built" >&2; exit 1; fi
grep -q "also has to export orng_join_window" "$work/half.txt" || { tail -3 "$work/half.txt" >&2; exit 1; }
echo "ok      one of the two joins: the build says that the other is missing"
if test "${FAULTS:-}" = no; then echo "NOT RUN faults planted in the edge: left out by FAULTS=no"; exit 0; fi

faults="order stable late early jump once told rest wheel player reload tail off tame fed plays bus range words both spoilt silent rings flush tiny kept sound rejoined held paused"
if $mac; then faults="$faults full close stop readings controls twice ring outlived turn lives unasked picture"
else echo "NOT RUN 12 faults in what a window asks of the sound and is handed: that needs a Mac"; fi
# Python keeps the last of two entries with one name and says nothing: then a fault is never planted.
for name in $faults; do test "$(grep -c "^    \"$name\": (" tests/inst/run.sh)" = 1 || { echo "FAIL $name: not exactly one planted fault has this name" >&2; exit 1; }; done
for name in $faults; do kit "$name"; done
python3 -B - "$work" $faults <<'PLANT'
import sys
work, *names = sys.argv[1:]
inst, unit, meters, door, steps = "instrument", "unit", "meters", "door", "steps"
plants = {
    "order": (inst, "    if ordered_to(from, 0, n) == n { return from }", "    if n != 0 { return from }"),
    "stable": (inst, "< get<f64>(a + MESSAGE_BYTES*i))\n                put", "<= get<f64>(a + MESSAGE_BYTES*i))\n                put"),
    "late": (inst, "at.to_f64().max(0.0).min(last)", "at.to_f64().max(0.0)"),
    "early": (inst, "at.to_f64().max(0.0).min(last)", "at.to_f64().min(last)"),
    "jump": (inst, "get<f64>(u + STATE + 8*j), 1.0, 0.0, 0.0, 0.0]", "get<f64>(u + STATE + 8*j), 0.0, 0.0, 0.0, 0.0]"),
    "once": (inst, "        put<u32>(u + ANEW, 0)\n", ""),
    "told": (inst, "    put<u32>(u + ANEW, 1)\n    look(u)\n", "    look(u)\n"),
    "rest": (inst, "    let _ = orng.native.Plugin.inst_reset(memory)\n", ""),
    "wheel": (inst, "        if hidden(c, j) { put<f64>", "        if false { put<f64>"),
    "player": (inst, "        if hidden(c, j) { continue } // these", "        // these"),
    "reload": (unit, "        if inst_loaded(u, next + 8) { put<u32>(u + ANEW, 1) }", "        let _ = inst_loaded(u, next + 8)"),
    "tail": (unit, "pull_bytes(stream, data, 1) != 0 { return NO }", "pull_bytes(stream, data, 1) != 0 { }"),
    "off": (inst, "    if get<u32>(u + ENABLED) == 0 || d.inputs", "    if d.inputs"),
    "tame": (inst, "    Loop.tame(io, 2*n)\n", ""),
    "fed": (inst, "[if fed { 1.0 } else { 0.0 }, 0.0", "[1.0, 0.0"),
    "plays": (inst, "[SONG_PLAYS, 1], [SONG_RECORDS, 2]", "[SONG_PLAYS, 2], [SONG_RECORDS, 1]"),
    "bus": (inst, "d.events != 0 && get<u32>(u + ENABLED + 8) != 0", "d.events != 0"),
    "range": (inst, "            if !(v >= 0.0 && v <= 1.0) { continue }\n", ""),
    "both": (inst, "put<i32>(to + 812, e.both_ways)", "put<i32>(to + 808, e.both_ways)"),
    "spoilt": (inst, "    put<u32>(u + ANEW, 1)\n}\n", "}\n"),
    "silent": (inst, "let r = if silent(b, right) { 0u64 } else {", "let r = if false { 0u64 } else {"),
    "rings": (unit, "    if inst && get<u32>(u + IS_CONTROLLER) == 0 { tail_of(u, values, get<f64>(u + RATE)) }\n", ""),
    "flush": (inst, "        apply_pending(u)\n        let nobody", "        return OK\n        let nobody"),
    "held": (inst, "    if get<u32>(u + WAS_REFUSED) != 0 { forget(u); inst_quiet(u, memory) } // the end", "    // the end"),
    "paused": (unit, "    rest(u)\n    rest_meters(u)\n    if plays(card(u)) { return }", "    put<u32>(u + WAS_REFUSED, 0)\n    rest(u)\n    rest_meters(u)\n    if plays(card(u)) { return }"),
    "tiny": ("process", "        let counting = orng.native.tiny_is_zero()\n", "        if plays(card(unit(this))) { return inst_run(unit(this), get<Block>(block)) }\n        let counting = orng.native.tiny_is_zero()\n"),
    "kept": ("process", "        counting.back()\n", ""),
    "words": (unit, "fn stepped(c: u64, j: u64) -> bool needs { std.Unsafe } { !plays(c) && ", "fn stepped(c: u64, j: u64) -> bool needs { std.Unsafe } { "),
    "full": (meters, "(m + ROW_FIRST, 5) >= MOST_ROWS", "(m + ROW_FIRST, 5) >= 99999"),
    "close": (door, "    let_all_go(get<u64>(v + OWNER))\n", ""),
    "stop": (meters, "    show_meters(m, 0, 0)\n    orng.native.Native.store_4(m + ROWS_LOST, 1, 5)\n", "    show_meters(m, 0, 0)\n"),
    "readings": (meters, "let most = if plays(card(u)) { MOST_READINGS } else { MOST }", "let most = MOST"),
    "controls": (inst, "read_meters(u, u + STATE, controls)", "read_meters(u, u + STATE, 1)"),
    "twice": (meters, "        at = at + n\n    }\n    orng.native.Native.store_4(m + ROW_FIRST, next, 5)\n", "        at = at + n\n    }\n"),
    "sound": (inst, "    join_sound(u, memory)\n", ""),
    "rejoined": (unit, "    join_sound(u, get<u64>(u + MEMORY)) // a host may end and begin a processor whose sound lives on\n", ""),
    "outlived": (unit, "    if !desk_gone(u) { return }\n    orng.native.Plugin.gone(get<u64>(u + MADE))\n",
        "    if get<u32>(u + IS_MADE) == 0 { return }\n    orng.native.Plugin.gone(get<u64>(u + MADE))\n    let _ = desk_gone(u)\n"),
    "turn": (steps, "            put<u32>(u + DESK_TURN, get<u32>(u + DESK_TURN) + 1)\n", ""),
    "lives": (steps, "        orng.native.Native.store_4(d + D_LIVES, get<u32>(d + D_LIVES) + 1, 5)\n", ""),
    "unasked": (steps, "HAS_JOIN) == 0 { return false }\n    let d = near_desk(u)\n", "HAS_JOIN) == 0 { return false }\n    let d = get<u64>(u + DESK)\n"),
    "picture": (door, "d + DATA, window) { put<u32>(d + AGAIN, 1) }", "d + DATA, window) { }"),
    "ring": (meters, "let n = std.num.min(next - at, MOST_ROWS - place)", "let n = next - at"),
}
for name in names:
    file, old, new = plants[name]
    path = f"{work}/{name}/pkg/vst3/edge/{file}.blood"
    text = open(path, encoding="utf-8").read()
    if text.count(old) != 1:
        sys.exit(f"FAIL {name}: its place is not in {file}.blood any more")
    open(path, "w", encoding="utf-8").write(text.replace(old, new))
PLANT
try() {
    build "$1" "" || { echo 99 >"$work/$1.rc"; return 0; }
    status=0
    "$work/inst" "$(library "$1")" >"$work/$1.out" 2>&1 || status=$?
    echo "$status" >"$work/$1.rc"
}
running=0
for name in $faults; do
    try "$name" &
    running=$((running+1))
    if test "$running" -ge "${JOBS:-4}"; then wait; running=0; fi
done
wait
missed=0 count=0
for name in $faults; do
    count=$((count+1))
    status=$(cat "$work/$name.rc")
    if test "$status" = 99; then echo "FAIL $name does not build" >&2; exit 3; fi
    # Caught means that the test ran and said what is wrong, or that the plug-in fell over.
    said=$(grep -m1 '^FAIL' "$work/$name.out" | cut -c1-120 || true)
    if test "$status" -gt 128; then said="ended by signal $((status-128))"; fi
    if test "$status" = 0 || test -z "$said"; then echo "FAIL planted $name: NOT CAUGHT"; missed=$((missed+1)); else echo "ok      planted $name: caught ($said)"; fi
done
echo "$count faults planted, $((count-missed)) caught, $missed not"
test "$missed" = 0
