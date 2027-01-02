#!/bin/sh
# own.sh NEW_FOLDER   A plug-in that owns its whole window, with both its neighbours in
# own.m, plain and with address checks, and with faults planted in copies of the edge.
set -eu
sdk=$(cd "$(dirname "$0")/../.." && pwd)
case "${1:-}" in /*) work=$1 ;; *) echo "Give an absolute path to a new folder" >&2; exit 2 ;; esac
[ "$(uname -s)-$(uname -m)" = Darwin-arm64 ] || exit 2
cd "$sdk"
. ./tools.sh
mkdir "$work"
cases="events wheel keys two refused during ended values news frames damage sizes voice dialog"
faults="direction notch swallow leave again twice nested open end refused finite switch own hand repeat clip resized close rest lost unused edits stale mixed gone dumb unended cut last deaf eaten owed since grown"
for name in good $faults; do
    mkdir -p "$work/$name/examples"
    cp -R LICENSE STEINBERG-LICENSE.txt tools.sh compiler.sh pkg "$work/$name/"
    cp -R examples/plane "$work/$name/examples/"
    cp tests/window/own/window.blood "$work/$name/examples/plane/window.blood"
    echo 'Workspace { members: ["pkg/native", "pkg/web", "pkg/vst3/exporter", "pkg/vst3/edge", "examples/plane"], toolchain: "0.0.30" }' >"$work/$name/workspace.blood"
done
python3 -EsB - "$work" <<'P'
import re, sys
def edit(name, path, old, new):
    path = f"{sys.argv[1]}/{name}/{path}"
    text = open(path).read()
    assert text.count(old) == 1, (name, text.count(old), old)
    open(path, "w").write(text.replace(old, new))
items = "pkg/native/items.blood"
window, door, view = "pkg/native/window.blood", "pkg/vst3/edge/door.blood", "pkg/vst3/edge/view.blood"
plants = [
    ("deaf", door, "    if get<u32>(door(v) + INSIDE) != 0 { return }\n", ""),
    ("eaten", door, "    if get<u32>(d + INSIDE) != 0 { return } // it would be taken and not told\n", ""),
    ("owed", door, " | OWED_END) }", ") }"),
    ("since", door, "        put<u64>(d + HANDS, down)\n", ""),
    ("grown", door, " | OWED_SIZE) }", ") }"),
    ("direction", window, "dy: 0.0 - Mac.wheel_y(event)*unit", "dy: Mac.wheel_y(event)*unit"),
    ("notch", window, "if exact { 1.0 } else { WINDOW_NOTCH }", "1.0"),
    ("swallow", window, "if !used { Mac.super_wheel(v, own(v), event) }", "let _ = used"),
    ("leave", window, "if get<u64>(kept(v) + HELD) == 0 { let _ = tell(v, event_at(v, event, WINDOW_LEAVE, 1)) }", "let _ = tell(v, event_at(v, event, WINDOW_LEAVE, 1))"),
    ("again", door, "        put<u32>(d + AGAIN, 0)\n        let _ = door_send", "        let _ = door_send"),
    ("twice", door, "last.kind == e.kind && last.native != by", "last.kind == e.kind && last.native > 9"),
    ("nested", door, "    if flag(u + CALLING) { return }\n", ""),
    ("open", door, "        if !ok { set_bit(d + GONE, i, true); return }\n", "        if !ok { set_bit(d + GONE, i, true) }\n"),
    ("end", door, "    put<u32>(door(v) + FORCE, 1)\n    door_run(v)\n", "    door_run(v)\n"),
    ("refused", door, "        if in_set(gone, i) {", "        if in_set(gone, i) && i > 999 {"),
    ("finite", door, "let ok = e.value.is_finite()", "let ok = true"),
    ("switch", door, "if on_off(card(u), i.to_u64()) { wanted = step(wanted) }", ""),
    ("own", door, "put<u32>(d + QUIET, i.to_u32() + 1) // it knows", ""),
    ("lost", door, "if i >= 0 && get<u32>(d + QUIET) == i.to_u32() + 1 { return }", "if get<u32>(d + QUIET) != 0 { return }"),
    ("unused", window, "if kind == WINDOW_PRESS && !used {", "if false {"),
    ("edits", door, "get<u32>(r) != 0 || n != 0", "get<u32>(r) != 0"),
    ("stale", window, "            items_old(k)\n", ""),
    ("mixed", items, "put<u64>(kept(Obj { raw: found }) + PLACE, i)", "if get<u64>(kept(Obj { raw: found }) + PLACE) == 0 { put<u64>(kept(Obj { raw: found }) + PLACE, i) }"),
    ("gone", items, "put<u64>(kept(Obj { raw: o }) + VIEW, 0); ", ""),
    ("dumb", door, "        let _ = door_reply(v, true)\n        // A helper", "        // A helper"),
    ("unended", door, "            door_queue(d, Edit { what: 3, control: e.control, value: 0.0 })\n", ""),
    ("last", door, "    put<u32>(door(v) + LEAVING, 1)\n    door_run(v)\n", ""),
    ("cut", items, "std.num.min(n.to_u64(), 112)", "std.num.min(n.to_u64(), 111)"),
    ("hand", door, "        if door_open(v, i) { all[", "        if i > 99 { all["),
    ("repeat", door, "let some = take_set(d + NEW_VALUES)", "let some = get<[u64; 4]>(d + NEW_VALUES)"),
    ("clip", door, "std.num.min(a[2], w)", "a[2]"),
    ("resized", door, "        let _ = door_send(v, door_event(orng.native.WINDOW_RESIZED, orng.native.uptime()))\n", ""),
    ("close", view, "    cancel(v)\n    if door(v) != 0 { door_close(v) }\n", "    cancel(v)\n"),
    ("rest", door, "        orng.native.WINDOW_MOVE => e.button == 0 || (down & hand) != 0\n", ""),
]
for name, path, old, new in plants: edit(name, path, old, new)
for name in ["good"] + [p[0] for p in plants]:
    edit(name, "examples/plane/package.blood", '"orng_window_open"', '"orng_meters", "orng_made", "orng_gone", "orng_let_go", "dlsym", "@indirect", "orng_window_open"')
P
for name in good $faults; do (cd "$work/$name" && blood pkg lock --offline >/dev/null); done
build() { # NAME OUTPUT SANITIZER
    (cd "$work/$1" && . ./tools.sh >/dev/null && EDGE_CHECK=$3 sh pkg/vst3/edge/bundle.sh plane org.example.plane "$work/$2") >"$work/$2.log" 2>&1 ||
        { echo "$2 does not build"; tail -5 "$work/$2.log"; return 3; }
}
build good good.plain "" & plain=$!
build good good.checked address & checked=$!
wait $plain && wait $checked || exit 1
# The records as the example itself has them, not the addresses of the test plug-in.
blood build plane --dev --emit staticlib --offline --frozen --db "$work/db" --emit-header "$work/native.h" -o "$work/plane.a" >/dev/null
clang -std=gnu11 -Wall -Wextra -Werror -g -O1 -I"$work" tests/window/own.m -framework AppKit -rdynamic -o "$work/host"
clang -std=gnu11 -Wall -Wextra -Werror -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -I"$work" \
    tests/window/own.m -framework AppKit -rdynamic -o "$work/host-checked"
cat > "$work/one" <<'ONE'
#!/bin/sh
# one HOST BUNDLE CASE LOG   A case that hangs has failed too.
rc=0
perl -e 'alarm 120; exec @ARGV' "$1" "$2" "$3" >"$4.txt" 2>&1 || rc=$?
echo "$rc" >"$4.rc"
ONE
failed=0
for name in $cases; do
    echo "$work/host $work/good.plain/plane.vst3 $name $work/$name.plain"
    echo "$work/host-checked $work/good.checked/plane.vst3 $name $work/$name.checked"
done | xargs -P 4 -n 4 sh "$work/one"
for name in $cases; do
    for how in plain checked; do
        test "$(cat "$work/$name.$how.rc" 2>/dev/null)" = 0 && continue
        failed=1
        echo "FAILED $name $how"
        grep -m 3 -E 'FAIL|SUMMARY|runtime error' "$work/$name.$how.txt" || true
    done
done
test $failed = 0 || exit 1
echo "own: all cases, plain and with address checks: $cases"
n=0
for name in $faults; do
    { build "$name" "$name.out" "" || true; } &
    n=$((n + 1)); if test $((n % 4)) = 0; then wait; fi
done
wait
for name in $faults; do
    for case in $cases; do echo "$work/host $work/$name.out/plane.vst3 $case $work/$name.$case"; done
done | xargs -P 4 -n 4 sh "$work/one"
for name in $faults; do
    test -d "$work/$name.out/plane.vst3" || { failed=1; echo "$name was not built"; continue; }
    # A case that stops for another reason has not noticed anything.
    if grep -m1 -h '^FAIL' "$work/$name".*.txt >"$work/$name.caught"; then echo "caught $name: $(head -1 "$work/$name.caught" | cut -c1-110)"
    else failed=1; echo "The planted fault $name was not noticed"; fi
done
exit $failed
