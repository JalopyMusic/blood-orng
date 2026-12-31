#!/bin/sh
# Mac, Apple silicon. Give an unused absolute folder outside the kit.
# Three independent checks in the signed VST3, off screen, no audio device.
set -eu
cd "$(dirname "$0")/../.."
case "${1:-}" in /*) work=$1 ;; *) exit 2 ;; esac
mkdir "$work"
. ./tools.sh
if command -v node >/dev/null; then node tests/web/bridge.js; fi
clang -std=gnu11 -Wall -Wextra -Werror -O2 tests/web/host.m -framework WebKit -framework AppKit -rdynamic -o "$work/host"
python3 -IB new.py "$work/webdrums" "Web Drums" "Example Audio" com.example.webdrums --from web-pads
(cd "$work/webdrums" && sh build.sh)
drums="$work/webdrums/build/webdrums.vst3"
codesign --verify --strict "$drums"
"$work/host" "$drums" pads
# The drums decay naturally. Substitute a sustained voice in another project
# so a lost release would leave a measurable signal indefinitely.
python3 -IB new.py "$work/held" "Held" "Example Audio" com.example.held --from web-pads
# A page can look right in a browser but stack its pads in the plug-in.
# The row comes from a style block, the column from a style attribute.
sed '
    /<\/head>/i\
<style>\
#pads { position:fixed; top:28px; grid-template-columns:repeat(2, 100px); gap:8px; z-index:1 }\
#pads button { height:88px }\
</style>\
<script>window.inlineRan=true</script>
    s|id="pads"|id="pads" style="left:279px"|
' examples/potlid/web/index.html > "$work/held/web/index.html"
(
    cd "$work/held"
    python3 -IB - <<'PY'
from pathlib import Path
p = Path('starter/main.blood')
s = p.read_text()
a = s.index('fn drums(')
b = s.index('/// Level,', a)
p.write_text(s[:a] + '''fn drums(mut s: [f64], _f: orng.vst3.Frame, _p: [f64], notes: [f64]) -> orng.vst3.Stereo {
    for n in 0..notes.len()/6 {
        if notes[n*6+2] == 36.0 { s[0] = if notes[n*6+1] > 0.0 { 0.25 } else { 0.0 } }
    }
    orng.vst3.Stereo { left: s[0], right: s[0] }
}

''' + s[b:])
PY
    sh build.sh --build-only
    "$work/host" "$PWD/build/preview/held.vst3" gate
    python3 -IB - <<'PY'
from pathlib import Path
p = Path('pkg/vst3/edge/web.blood')
s = p.read_text()
mark = '    page_release(v)\n    put<u64>(v + PAGE, 0)'
if s.count(mark) != 1:
    raise SystemExit('Missing fault site in page_close')
p.write_text(s.replace(mark, '    put<u64>(v + PAGE, 0)'))
PY
    sh build.sh --build-only
    rc=0
    "$work/host" "$PWD/build/preview/held.vst3" gate >"$work/close.log" 2>&1 || rc=$?
    test "$rc" = 1 && grep -q 'afterClose==0' "$work/close.log" || { cat "$work/close.log"; exit 1; }
    echo "Missing page release caught at close"
)
ORNG_WEB=examples/duet/web sh pkg/vst3/edge/bundle.sh duet org.example.duet "$work/effect"
"$work/host" "$work/effect/duet.vst3" exercise
