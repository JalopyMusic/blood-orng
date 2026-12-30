#!/bin/sh
# sh tests/life/run.sh NEW_FOLDER   What a plug-in hears of its host and its
# processors. On a Mac also its meters and hands, and all of it with address and thread checks.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
mkdir "$1"
work=$(cd "$1" && pwd)
mkdir "$work/kit"
{ tr '\n' ' ' <workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\([^"*/]*\).*/\1/p' | sort -u >"$work/folders"
while read -r folder; do cp -R "$folder" "$work/kit/"; done <"$work/folders"
cp LICENSE STEINBERG-LICENSE.txt "$work/kit/"
cp -R tests/life/teller "$work/kit/"
sed 's/members: \[/members: ["teller", /' workspace.blood >"$work/kit/workspace.blood"
(cd "$work/kit" && blood pkg lock --offline >/dev/null)
try() { # name, sanitizer
    (cd "$work/kit" && EDGE_CHECK=$2 sh pkg/vst3/edge/bundle.sh teller org.example.teller "$work/$1") >"$work/$1.txt" 2>&1 ||
        { tail -8 "$work/$1.txt" >&2; exit 3; }
    library=$(find "$work/$1/teller.vst3/Contents/MacOS" "$work/$1/teller.vst3/Contents/$(uname -m)-linux" -type f 2>/dev/null | head -1)
    # shellcheck disable=SC2086
    clang -std=gnu11 -Wall -Wextra -Werror ${2:+-fsanitize=$2} -rdynamic tests/life/life.c -ldl -o "$work/life-$1"
    "$work/life-$1" "$library"
    test "$(uname -s)" = Darwin || return 0
    see=
    if test "$2" = thread; then
        see="$work/see.dylib"
        clang -Wall -Wextra -Werror -fsanitize=thread -dynamiclib tests/life/see.c -install_name "$see" -o "$see"
    fi
    # shellcheck disable=SC2086
    clang -std=gnu11 -Wall -Wextra -Werror ${2:+-fsanitize=$2} tests/life/meters.m $see -framework AppKit -o "$work/meters-$1"
    "$work/meters-$1" "$library"
}
try plain "" & plain=$!
if test "$(uname -s)" = Darwin; then
    try threads thread & threads=$!
    try checked address
    wait "$threads"
fi
wait "$plain"
