#!/bin/sh
# sh tests/window/look.sh NEW_FOLDER   The window of orng.native by itself, plain and with
# address checks, and with faults planted in copies. Shows nothing on the screen.
set -eu
cd "$(dirname "$0")/../.."
[ "$(uname -s)-$(uname -m)" = Darwin-arm64 ] || { echo "Needs Apple silicon." >&2; exit 2; }
. ./tools.sh
mkdir "$1"
work=$(cd "$1" && pwd)
try() { # NAME BLOOD-CHECK CLANG-CHECK   in the kit $work/NAME
    kit="$work/$1"
    (cd "$kit" && blood pkg lock --offline >/dev/null &&
        blood build look --release $2 --emit staticlib --offline --frozen --db "$kit/db" -o "$kit/look.a" &&
        clang $3 -g -Wall -Wextra -Werror -Wno-deprecated-declarations look/look.m look.a -framework AppKit -o look.bin) >"$work/$1.build" 2>&1 ||
        { echo "$1 does not build"; tail -5 "$work/$1.build"; return 3; }
    rc=0
    "$kit/look.bin" >"$work/$1.txt" 2>&1 || rc=$?
    echo "$rc" >"$work/$1.rc"
}
for name in good checked whole row stale kept time stretch slow fast; do
    mkdir -p "$work/$name/pkg"
    cp -R pkg/native "$work/$name/pkg/"
    cp -R tests/window/look "$work/$name/look"
    echo 'Workspace { members: ["pkg/native", "look"], toolchain: "0.0.28" }' >"$work/$name/workspace.blood"
done
python3 -EsB - "$work" <<'P'
import sys
def plant(name, file, old, new):
    path = f"{sys.argv[1]}/{name}/pkg/native/{file}.blood"
    text = open(path).read()
    assert text.count(old) == 1, (name, text.count(old))
    open(path, "w").write(text.replace(old, new))
plant("whole", "window", "    if n == MOST_PARTS { return false }", "    if n < 99 { return false }")
plant("row", "window", "from + row*y, 4*w)", "from + 4*w*y, 4*w)")
plant("stale", "window", "    if done == 2 { Mac.later(v, Mac.sel(c\"drawAgain:\"), .None, 0.0) }\n", "")
plant("kept", "sliders", "        put<u64>(kept(Mac.at(list, i)) + VIEW, 0)\n", "")
plant("time", "window", ".Some(t) => t,", ".Some(_) => window_uptime(),")
plant("stretch", "window", "whole((at.x - all.x)*design.w/all.w)", "whole(at.x)")
plant("slow", "window", "1.0/60.0, v, call", "1.0, v, call")
plant("fast", "window", "1.0/60.0, v, call", "1.0/240.0, v, call")
P
try good "" "" & try checked --asan -fsanitize=address & try whole "" "" & try row "" "" &
wait
try stale "" "" & try kept --asan -fsanitize=address & try time "" "" & try stretch "" "" &
wait
try slow "" "" & try fast "" "" &
wait
bad=0
for name in good checked; do
    test "$(cat "$work/$name.rc" 2>/dev/null)" = 0 || { bad=1; echo "$name FAILED"; }
    tail -3 "$work/$name.txt"
done
for name in whole row stale kept time stretch slow fast; do
    test -s "$work/$name.rc" || { bad=1; continue; }
    if test "$(cat "$work/$name.rc")" = 0; then bad=1; echo "The planted fault $name was not noticed"
    elif ! grep -qE '^FAIL|ERROR: AddressSanitizer' "$work/$name.txt"; then bad=1; echo "$name stopped for another reason"
    else echo "caught $name: $(grep -m1 -E '^FAIL|ERROR' "$work/$name.txt" | cut -c1-140)"; fi
done
exit $bad
