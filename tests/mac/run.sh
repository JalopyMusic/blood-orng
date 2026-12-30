#!/bin/sh
# Run inside a trusted copy of the transfer folder on each Mac.
set -eu
cd "$(dirname "$0")"
case "$(/usr/bin/uname -s)-$(/usr/bin/uname -m)" in
    Darwin-arm64) here=arm64; other=x86_64 ;;
    Darwin-x86_64)
        if test "$(/usr/sbin/sysctl -n machdep.cpu.vendor)" != GenuineIntel ||
           test "$(/usr/sbin/sysctl -in sysctl.proc_translated)" = 1; then
            echo "Intel Mac: NOT TESTED (translation)"; exit 2
        fi
        here=x86_64; other=arm64 ;;
    *) echo "Intel Mac: NOT TESTED (use a Mac)"; exit 2 ;;
esac
for item in dualgain.vst3 glint.vst3 stairwell.vst3 listen recall wait wait-old collision; do
    codesign --verify --deep --strict "$item"
done
./collision
./wait
./wait-old
dir=$(mktemp -d "$PWD/run.XXXXXX")
./recall save "$PWD/dualgain.vst3" "$dir/gain.state"
./recall sound "$PWD/dualgain.vst3" "$dir/gain.state"
./listen save "$PWD/glint.vst3" "$PWD/stairwell.vst3" "$dir"
verify() {
    ./recall open "$PWD/dualgain.vst3" "$1/gain.state"
    ./listen open "$PWD/glint.vst3" "$PWD/stairwell.vst3" "$1"
    for f in gain.state gain.state.switches glint.state stairwell.state save.wav; do cmp "$dir/$f" "$1/$f"; done
    cmp "$dir/save.wav" "$1/open.wav"
}
verify "$dir"
if test -d "$other"; then
    verify "$PWD/$other"
    echo "$here opened $other state. Both renders and all three packets match."
fi
if test -d "$here"; then
    for f in gain.state gain.state.switches glint.state stairwell.state save.wav; do cmp "$dir/$f" "$here/$f"; done
else
    mv "$dir" "$here"
fi
if test "$here" = x86_64; then
    echo "Intel Mac: passed offline on $(sw_vers -productVersion)"
else
    echo "Apple silicon: passed offline on $(sw_vers -productVersion)"
fi
