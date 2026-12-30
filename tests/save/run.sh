#!/bin/sh
# sh tests/save/run.sh NEW_FOLDER [PLUGIN.vst3]   A save must hold what the host or a
# hand set last, before any block has run. Without a second name it takes the starter
# that build.sh made. Another build of the starter has to pass as well.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
plugin=${2:-$PWD/build/dualgain.vst3}
mkdir "$1"
work=$(cd "$1" && pwd)
mkdir -p "$work/kit/pkg/vst3"
cp -R pkg/vst3/host "$work/kit/pkg/vst3/"
cp -R tests/save/driver "$work/kit/saves"
echo 'Workspace { members: ["pkg/vst3/host", "saves"], toolchain: "0.0.28" }' > "$work/kit/workspace.blood"
(cd "$work/kit" && blood pkg lock --offline >/dev/null && blood --db "$work/db" build saves.main --offline --release -o "$work/saves") >"$work/build.txt" 2>&1 ||
    { cat "$work/build.txt" >&2; exit 3; }
bad=0
"$work/saves" "$plugin" || bad=1

# Who holds whom, and saves while blocks run on another thread.
library=$(find "$plugin/Contents/MacOS" "$plugin/Contents/$(uname -m)-linux" -type f 2>/dev/null | head -1)
clang -O1 -std=gnu11 -Wall -Wextra -Werror tests/save/keep.c -pthread -ldl -o "$work/keep"
"$work/keep" "$library" || bad=1
exit "$bad"
