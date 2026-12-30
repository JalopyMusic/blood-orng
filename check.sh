#!/bin/sh
# sh check.sh            Everything a pull request has to pass, side by side. A minute or two.
# sh check.sh --window   Also the Mac window with its planted faults.
# sh check.sh --vst3 PATH   Check one trusted bundle, including REAPER if installed.
set -eu
if test "${1:-}" = --vst3; then
    shift
    exec python3 -EsB "$(dirname "$0")/tools/check-vst3/check.py" "$@"
fi
cd "$(dirname "$0")"
if test "$#" -gt 1 || { test "$#" -eq 1 && test "$1" != --window; }; then
    echo "Usage: sh check.sh [--window | --vst3 PATH]" >&2
    exit 2
fi
. ./tools.sh
logs=$(mktemp -d "$out/check.XXXXXX")
part() {
    name=$1; shift
    { if "$@" >"$logs/$name.log" 2>&1; then echo ok; else echo "FAILED, see $logs/$name.log"; fi >"$logs/$name.result"; } &
}
part lint blood lint --frozen --db "$logs/lint-db"
part test blood test --engine native --offline --frozen --db "$logs/test-db"
starter() {
    sh build.sh --test && python3 -EsB tests/unload/run.py build/dualgain.vst3
}
part build starter
part listen sh examples/listen.sh
part checks sh checks/run.sh
part gameinput sh examples/gameinput/check.sh
part rude sh tests/rude/run.sh "$logs/rude"
part native python3 -EsB tests/native/run.py
if test "$#" -eq 1; then part window sh tests/window/run.sh "$logs/window"; fi
wait
bad=0
for result in "$logs"/*.result; do
    name=$(basename "$result" .result)
    echo "$name: $(cat "$result")"
    if test "$(cat "$result")" != ok; then bad=1; tail -n 5 "$logs/$name.log"; fi
done
grep 'percent Blood' "$logs/native.log" || true
exit "$bad"
