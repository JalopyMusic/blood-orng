#!/bin/sh
# knobs.sh NEW_FOLDER   Two knobs in one window, with a sanitized Duet.
set -eu
sdk=$(cd "$(dirname "$0")/../.." && pwd)
case "${1:-}" in /*) work=$1 ;; *) echo "Give an absolute path to a new folder" >&2; exit 2 ;; esac
[ "$(uname -s)-$(uname -m)" = Darwin-arm64 ] || exit 2
cd "$sdk"
. ./tools.sh
mkdir "$work"
check='-fsanitize=address,undefined -fno-sanitize-recover=undefined -g -O1'

# shellcheck disable=SC2086
clang -std=gnu11 -Wall -Wextra -Werror $check "$sdk/tests/window/knobs.m" -framework AppKit -rdynamic -o "$work/knobs"
EDGE_CHECK=address sh pkg/vst3/edge/bundle.sh duet org.example.duet "$work/duet" & checked=$!
# The way the README builds it.
sh pkg/vst3/edge/bundle.sh duet org.example.duet "$work/plain" & plain=$!
# One that names too small a part of the picture. It shows that only the part is painted.
mkdir "$work/small" "$work/moving"
cp -R LICENSE STEINBERG-LICENSE.txt workspace.blood package.lock tools.sh compiler.sh pkg starter check hear examples checks "$work/small/"
cp -R "$work/small/." "$work/moving/"
sed 's/out\[2\] = center + 92/out[2] = center + 20/' examples/duet/editor.blood > "$work/small/examples/duet/editor.blood"
if cmp -s examples/duet/editor.blood "$work/small/examples/duet/editor.blood"; then echo "Nothing to plant in" >&2; exit 1; fi
(cd "$work/small" && sh pkg/vst3/edge/bundle.sh duet org.example.duet "$work/part") & small=$!
# And one that moves: a dot takes its color from the time of the picture. It
# also tells the test when a hand lets go.
python3 -EsB - "$work/moving/examples/duet" <<'MOVE'
import sys
def edit(name, old, new):
    path = sys.argv[1] + "/" + name
    text = open(path).read()
    if text.count(old) != 1: sys.exit("Nothing to plant in: " + old)
    open(path, "w").write(text.replace(old, new))
edit("editor.blood", "_now_ns: u64", "now_ns: u64")
edit("editor.blood", "    if draw(mut rgb, width.to_u64(), height.to_u64(), clip, values, focus) { 1 } else { 0 }\n", """\
    if !draw(mut rgb, width.to_u64(), height.to_u64(), clip, values, focus) { return 0 }
    rgb[clip.t*width.to_u64() + clip.l] = (now_ns/1000 & 0xffffff).to_u32()
    1
""")
edit("package.blood", '"orng_bounds"', '"orng_tick", "orng_made", "orng_gone", "orng_let_go", "dlsym", "@indirect", "orng_bounds"')
with open(sys.argv[1] + "/editor.blood", "a") as f: f.write("""
@export("orng_tick")
pub fn tick(_now_ns: u64, mut out: [i32]) -> i32 { bounds(0, mut out) }
priv extern service Test {
    fn find(where: i64, name: std.ffi.CStr) -> u64 = "dlsym"
    @indirect fn left(f: u64, control: u32, value: f64)
}
@export("orng_made") pub fn made(_host: [u8]) -> u64 { 1 }
@export("orng_gone") pub fn gone(_made: u64) { }
@export("orng_let_go")
pub fn left(_made: u64, control: u32, value: f64) {
    provide { std.Unsafe } { provide { Test } {
        let f = Test.find(-2, c"probe_left")
        if f != 0 { Test.left(f, control, value) }
    } }
}
""")
MOVE
(cd "$work/moving" && EDGE_CHECK=address sh pkg/vst3/edge/bundle.sh duet org.example.duet "$work/clock") & moving=$!
wait $checked
wait $plain
wait $small
wait $moving

# view.blood reads the plug-in's Dial by numbers. The compiler knows the true ones.
number() { sed -n "s/^priv const DIAL_$1: u64 = \([0-9]*\).*/\1/p" pkg/vst3/edge/view.blood; }
{
    echo '#include <stddef.h>'
    echo '#include "duet/native.h"'
    echo "_Static_assert(sizeof(orng_vst3_Dial)==$(number BYTES),\"BYTES\");"
    for pair in TIME/time_ns MODIFIERS/modifiers POINTER/pointer_id CANCELLED/cancelled CAPTURED/captured \
        VALUE/value ASKED/asked KEY/key; do
        echo "_Static_assert(offsetof(orng_vst3_Dial,${pair#*/})==$(number "${pair%/*}"),\"${pair%/*}\");"
    done
} > "$work/layout.c"
clang -std=gnu11 -fsyntax-only "$work/layout.c" || { echo "The Dial has changed. Move its numbers in view.blood." >&2; exit 1; }

failed=0
if "$work/knobs" "$work/part/duet.vst3" parts >"$work/part.log" 2>&1; then
    failed=1
    echo "UNPROVED parts passes when a part is too small"
fi
for name in drags tab lost-release other-knob late-answers switch parts other-thread helpers refusal; do
    # The same host with Left and Right mixed up must fail, or the case proves nothing.
    if "$work/knobs" "$work/duet/duet.vst3" "$name" mixed >"$work/$name.mixed.log" 2>&1; then
        failed=1
        echo "UNPROVED $name passes with the two knobs mixed up"
    fi
    "$work/knobs" "$work/duet/duet.vst3" "$name" 2>"$work/$name.log" || {
        failed=1
        echo "FAILED $name"
        grep -m 3 -E 'line [0-9]|SUMMARY|crash' "$work/$name.log" || true
    }
done
"$work/knobs" "$work/plain/duet.vst3" drags || failed=1
for name in clock let-go; do "$work/knobs" "$work/clock/duet.vst3" $name || failed=1; done
exit $failed
