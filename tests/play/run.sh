#!/bin/sh
# sh tests/play/run.sh NEW_FOLDER   A hand on a pad of an instrument's window plays a note: once, in its
# order, never too late and never left on. With address checks, then with faults planted in copies of the
# edge, each of which has to be caught. Needs a Mac, because a window does. Nothing on the screen, no sound.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
if test "$(uname -s)" != Darwin; then echo "NOT RUN a hand on a pad: that needs a Mac"; exit 0; fi
mkdir "$1"
work=$(cd "$1" && pwd)
{ tr '\n' ' ' <workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\([^"*/]*\).*/\1/p' | sort -u >"$work/folders"
kit() {
    mkdir "$work/$1"
    while read -r folder; do cp -R "$folder" "$work/$1/"; done <"$work/folders"
    cp LICENSE STEINBERG-LICENSE.txt "$work/$1/"
    cp -R tests/play/pads "$work/$1/"
    sed 's/members: \[/members: ["pads", /' workspace.blood >"$work/$1/workspace.blood"
    (cd "$work/$1" && blood pkg lock --offline >/dev/null)
}
try() { # kit, sanitizer
    (cd "$work/$1" && EDGE_CHECK=${2:-} sh pkg/vst3/edge/bundle.sh pads org.example.pads "$work/$1/out") >"$work/$1.txt" 2>&1 || { tail -8 "$work/$1.txt" >&2; echo 99 >"$work/$1.rc"; return 0; }
    status=0
    "$work/play${2:+-$2}" "$work/$1/out/pads.vst3/Contents/MacOS/pads" >"$work/$1.out" 2>&1 || status=$?
    echo "$status" >"$work/$1.rc"
}
host() { clang -O1 -g -Wall -Wextra -Werror -Wno-deprecated-declarations ${1:+-fsanitize=$1} tests/play/play.m -framework AppKit -o "$work/play${1:+-$1}"; }
host; host address
faults="front late nobody stop close clear once tap all again"
for name in good checked $faults; do kit "$name"; done
python3 -B - "$work" $faults <<'PLANT'
import sys
work, *names = sys.argv[1:]
plants = {
    "front": ("meters", "put<f64>(to + 8*(k + 6*n), get<f64>(to + 8*k)) }\n    let _ = orng.native.Native.copy(to, draft, 48*n)", "}\n    let _ = orng.native.Native.copy(to + 8*words, draft, 48*n)"),
    "late": ("meters", "                if now >= row[7] + LATE_NS { continue }\n", ""),
    "nobody": ("meters", "} else if (get<u64>(held) & key) != 0 {", "} else {"),
    "stop": ("meters", "    if lost { release_all(m, draft, mut n) } else {", "    if !lost {"),
    "close": ("door", "    let_all_go(get<u64>(v + OWNER))\n", ""),
    "clear": ("meters", "    put<[u64; 2]>(m + KEYS_DOWN, [0, 0])\n", ""),
    "tap": ("meters", "            if (pressed[row[1]/64] & key) != 0 { next = at; break }\n", ""),
    "all": ("meters", "            if row[0] == LET_GO && (pressed[0] | pressed[1]) != 0 { next = at; break }\n", ""),
    "again": ("meters", "                if (get<u64>(held) & key) != 0 { note_down(draft, mut n, row[1], -1.0) }\n", ""),
    "once": ("meters", "    orng.native.Native.store_4(m + ROW_FIRST, next, 5)\n    let k = words", "    let k = words"),
}
for name in names:
    file, old, new = plants[name]
    path = f"{work}/{name}/pkg/vst3/edge/{file}.blood"
    text = open(path, encoding="utf-8").read()
    if text.count(old) != 1:
        sys.exit(f"FAIL {name}: its place is not in {file}.blood any more")
    open(path, "w", encoding="utf-8").write(text.replace(old, new))
PLANT
try good & try checked address & wait
for name in good checked; do
    if test "$(cat "$work/$name.rc")" != 0; then echo "FAIL $name"; cat "$work/$name.out" 2>/dev/null; exit 1; fi
done
cat "$work/good.out"; echo "ok      the same with address checks"
if test "${FAULTS:-}" = no; then echo "NOT RUN faults planted in the edge: left out by FAULTS=no"; exit 0; fi
running=0
for name in $faults; do
    try "$name" & running=$((running+1))
    if test "$running" -ge "${JOBS:-4}"; then wait; running=0; fi
done
wait
missed=0
for name in $faults; do
    status=$(cat "$work/$name.rc")
    if test "$status" = 99; then echo "FAIL $name does not build" >&2; exit 3; fi
    said=$(grep -m1 '^FAIL' "$work/$name.out" | cut -c1-120 || true)
    if test "$status" = 0 || test -z "$said"; then echo "FAIL planted $name: NOT CAUGHT"; missed=$((missed+1)); else echo "ok      planted $name: caught ($said)"; fi
done
test "$missed" = 0
