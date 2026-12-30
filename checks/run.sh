#!/bin/sh
# sh checks/run.sh   Build and run every small program in this folder, four at a time.
# Each one exits 0 when the sound or the bytes are what it expects. No audio device is used.
set -eu
cd "$(dirname "$0")/.."
. ./tools.sh
logs=$(mktemp -d "$out/checks.XXXXXX")
mkdir -p "$out/checks-db"
export logs out
cat > "$logs/one.sh" <<'ONE'
name=$1
set --
case $name in
    host) set -- plan 48000 128 1000 64 ;;
    midiplay) set -- "$logs/midiplay.mid" ;;
esac
if blood build "$name.main" --release --offline --frozen --db "$out/checks-db/$name" -o "$logs/$name" >"$logs/$name.log" 2>&1 &&
    "$logs/$name" "$@" >>"$logs/$name.log" 2>&1; then
    # A planted fault: one note ends a frame late. The program must notice.
    if test "$name" = fmcarry && "$logs/$name" late >>"$logs/$name.log" 2>&1; then
        echo "$name FAILED, it missed the planted fault"
        exit 1
    fi
    echo "$name ok"
else
    echo "$name FAILED, see $logs/$name.log"
    exit 1
fi
ONE
bad=0
for folder in checks/*/; do basename "$folder"; done | xargs -P 4 -n 1 sh "$logs/one.sh" >"$logs/all" || bad=1
grep FAILED "$logs/all" || true
echo "$(grep -c ' ok$' "$logs/all") of $(ls -d checks/*/ | wc -l | tr -d ' ') programs passed."
exit "$bad"
