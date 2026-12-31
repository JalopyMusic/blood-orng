#!/bin/sh
# sh tests/files/run.sh NEW-FOLDER   The file dialog on this Mac, answered by a program. It puts panels on the desktop
# for half a minute and presses keys: run it in a guest. Exit 0 when every case is right.
set -eu
test "$(uname -s)" = Darwin || { echo "This test is for the Mac. For Windows see tests/files/windows.c." >&2; exit 2; }
test $# = 1 && test ! -e "$1" || { echo "Give a folder that does not exist yet." >&2; exit 2; }
mkdir -p "$1"
out=$(cd "$1" && pwd)
cd "$(dirname "$0")/../.."
flags="-O1 -Wall -Wextra -Werror -mmacosx-version-min=15.0 -framework AppKit"
# shellcheck disable=SC2086
clang -dynamiclib -x objective-c pkg/files/mac.m $flags -o "$out/files.dylib"
# shellcheck disable=SC2086
clang -fobjc-arc tests/files/mac.m $flags -o "$out/host"
exec "$out/host" "$out/files.dylib"
