#!/bin/sh
# lifetime.sh NEW_FOLDER   Open and close a sanitized Glint from inside its own host calls.
set -eu
sdk=$(cd "$(dirname "$0")/../.." && pwd)
case "${1:-}" in /*) work=$1 ;; *) echo "Give an absolute path to a new folder" >&2; exit 2 ;; esac
[ "$(uname -s)-$(uname -m)" = Darwin-arm64 ] || exit 2
cd "$sdk"
. ./tools.sh
mkdir "$work" "$work/bin"
check='-fsanitize=address,undefined -fno-sanitize-recover=undefined -g -O1'

# Blood also invokes this compiler. Put flags before its end-of-options marker.
printf '#!/bin/sh\nexec "%s" %s "$@"\n' "$(command -v clang)" "$check" > "$work/bin/clang"
chmod +x "$work/bin/clang"
# shellcheck disable=SC2086
clang -std=gnu11 -Wall -Wextra -Werror $check "$sdk/tests/window/lifetime.m" \
    -framework AppKit -o "$work/lifetime"
PATH="$work/bin:$PATH" sh pkg/vst3/edge/bundle.sh glint org.example.glint "$work/glint"

failed=0
for name in release-in-terminate view-in-end terminate-in-end view-in-removal attach-in-attach next-turn; do
    "$work/lifetime" "$work/glint/glint.vst3" "$name" 2>"$work/$name.log" || {
        failed=1
        echo "FAILED $name"
        grep -m 3 -E 'line [0-9]|SUMMARY' "$work/$name.log" || true
    }
done
exit $failed
