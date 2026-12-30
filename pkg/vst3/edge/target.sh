#!/bin/sh
# Blood 0.0.28 silently substitutes 15.0 below 14.4. The exporter supplies
# private waits. Refuse to lower the stamp if the linker still needs Apple's.
set -eu
nm -u "$1" > "$1.imports"
if grep '_os_sync_' "$1.imports"; then
    echo "Missing Mac wait functions. Check allow_ffi on orng.vst3." >&2
    exit 1
fi
sdk=$(otool -l "$1" | awk '$1=="sdk" {print $2}')
test -n "$sdk"
vtool -set-build-version macos 13.0 "$sdk" -replace -output "$2" "$1"
