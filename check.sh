#!/bin/sh
# sh check.sh            Everything a pull request has to pass, side by side. On GitHub's machines three to twelve minutes.
# sh check.sh --window   Also the Mac window with its planted faults.
# sh check.sh --vst3 PATH   Check one trusted bundle, including REAPER if installed.
# sh check.sh --au       Also the Mac Audio Unit with its planted faults. About five minutes more.
# sh check.sh --clap     Also the CLAP plug-in with its planted faults. About five minutes more.
set -eu
if test "${1:-}" = --vst3; then
    shift
    exec python3 -EsB "$(dirname "$0")/tools/check-vst3/check.py" "$@"
fi
cd "$(dirname "$0")"
if test "$#" -gt 1 || { test "$#" -eq 1 && test "$1" != --window && test "$1" != --au && test "$1" != --clap; }; then
    echo "Usage: sh check.sh [--window | --au | --clap | --vst3 PATH]" >&2
    exit 2
fi
. ./tools.sh
logs=$(mktemp -d "$out/check.XXXXXX")
part() {
    name=$1; shift
    { if "$@" >"$logs/$name.log" 2>&1; then echo ok; else echo "FAILED, see $logs/$name.log"; fi >"$logs/$name.result"; } &
}
part lint blood lint --frozen --db "$logs/lint-db"
# A busy or slow computer can need more than the 30 seconds a test gets by itself.
# With --release thousands of events take seconds and not minutes. It stops at a wrong index, an overflow and a division by zero too.
part test env BLOOD_TEST_TIMEOUT_MS=120000 blood test --release --engine native --offline --frozen --db "$logs/test-db"
mode=
if test "$(uname -s)" = Darwin; then mode=--universal; fi
starter() {
    sh build.sh ${mode:+"$mode"} --test && sh hear.sh build/hear/1-before.wav | grep "own recording" &&
        python3 -EsB tests/unload/run.py build/dualgain.vst3 && sh tests/save/run.sh "$logs/save"
}
packed() {
    if test "$1" = --au; then sh au.sh --universal; fi # else the part before has just built it
    python3 -EsB tests/pack/run.py .
}
part build starter
part listen sh examples/listen.sh ${mode:+"$mode"}
part facts sh next.sh --facts
part show python3 -EsB tests/show/run.py
part report python3 -EsB tests/report/run.py
wait
part gameinput sh examples/gameinput/check.sh
part hear python3 -EsB tests/hear/run.py
part rude sh tests/rude/run.sh "$logs/rude"
part new python3 -EsB tests/new/run.py
part git python3 -EsB tests/git/run.py
part place python3 -EsB tests/place/run.py
part life sh tests/life/run.sh "$logs/life"
part late sh tests/late/run.sh "$logs/late"
part side sh tests/side/run.sh "$logs/side"
part song sh tests/song/run.sh "$logs/song"
part notes sh tests/notes/run.sh "$logs/notes"
part doc env FAULTS=no sh tests/doc/run.sh "$logs/doc"
part steps env FAULTS=no sh tests/doc/steps.sh "$logs/steps"
part inst env FAULTS=no sh tests/inst/run.sh "$logs/inst"
part play env FAULTS=no sh tests/play/run.sh "$logs/play"
part native python3 -EsB tests/native/run.py
part callbacks python3 -EsB tests/native/callbacks.py
part give python3 -EsB tests/give/run.py
if test "$(uname -s)-$(uname -m)" = Linux-x86_64; then
    part cpu python3 -EsB tests/cpu/run.py build/dualgain.vst3 build/listen/glint.vst3 build/listen/stairwell.vst3
fi
if test "${1:-}" = --window; then part window sh tests/window/run.sh "$logs/window"; fi
if test -n "$mode" && test "$(cat "$logs/build.result")" = ok && test "$(cat "$logs/listen.result")" = ok; then
    part mac sh tests/mac/prepare.sh "$logs/transfer"
fi
if test "${1:-}" = --au; then part au sh tests/au/run.sh "$logs/au"
elif test -n "$mode"; then part au sh au.sh --universal; fi
if test "${1:-}" = --clap; then part clap sh tests/clap/run.sh "$logs/clap"; else part clap sh clap.sh; fi
wait
part checks sh checks/run.sh
if test -n "$mode"; then
    # pads.sh runs the bridge check when Node is present. new.py needs a folder outside the kit.
    command -v node >/dev/null || echo "NOT RUN tests/web/bridge.js: Node is missing."
    part web python3 -IB -c '
from pathlib import Path
import subprocess, sys, tempfile
with tempfile.TemporaryDirectory(prefix="orng-web-") as folder:
    work = Path(folder).resolve() / "pads"
    subprocess.run(["sh", "tests/web/pads.sh", work], check=True)
    subprocess.run([sys.executable, "-IB", "tests/web/offline.py", work / "host", work / "effect/duet.vst3", "offline"], check=True)
'
else
    echo "NOT RUN tests/web: the web editor check needs an Apple silicon Mac."
fi
if test -n "$mode"; then part pack packed "${1:-}"; fi
wait
# The programs in sounds need one download, Blood's audio package. GitHub's machines (CI) run them, at home you decide.
if test "${CI:-}" = true; then part sounds python3 -EsB sounds/run.py; wait; fi
bad=0
for result in "$logs"/*.result; do
    name=$(basename "$result" .result)
    echo "$name: $(cat "$result")"
    if test "$(cat "$result")" != ok; then
        bad=1
        # sounds runs every program, so later successes can bury the failure.
        if test "$name" = sounds; then cat "$logs/$name.log"; else tail -n 5 "$logs/$name.log"; fi
    fi
done
grep 'percent Blood' "$logs/native.log" || true
# A part can be ok and still have left something out. Say so here, its log is not shown.
grep -hiE '^Not run|moves to this kit' "$logs"/*.log || true
if test -n "$mode"; then echo "Intel Mac: NOT TESTED on this machine."; fi
if test -f "$logs/mac.result" && test "$(cat "$logs/mac.result")" = ok; then
    echo "Copy $logs/transfer to an Intel Mac and run sh run.sh inside it."
fi
echo "doc, steps, inst, play: their planted faults were not run, they take many builds. sh tests/doc/run.sh NEW_FOLDER, sh tests/doc/steps.sh NEW_FOLDER, sh tests/inst/run.sh NEW_FOLDER, sh tests/play/run.sh NEW_FOLDER"
if ! test -e "$logs/sounds.result"; then echo "sounds: not run, it needs one download. python3 sounds/run.py"; fi
if test "$bad" -eq 0 && test -e .git && test -z "${ORNG_GIVE:-}"; then echo 'Repaired something others would meet too? python3 give.py --help'; fi
exit "$bad"
