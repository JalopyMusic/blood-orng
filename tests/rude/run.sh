#!/bin/sh
# sh tests/rude/run.sh NEW_FOLDER   The offline host against a plug-in that asks
# awkward questions and breaks one promise at a time. The answers must stay
# those in answers.txt, which an earlier host written in C gave. It mixed up
# the channels in "swap" and crashed in "clear", so those two were worked out
# by hand. Since then a short read is OK, and apart and apart-half are new.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
sdk=$PWD
mkdir "$1"
work=$(cd "$1" && pwd)
case $(uname -s) in
Darwin) at=MacOS name=rude; set -- -bundle ;;
*) at=$(uname -m)-linux name=rude.so; set -- -shared -fPIC -lm ;;
esac
bundle="$work/rude.vst3/Contents"
mkdir -p "$bundle/$at" "$work/say" "$work/kit/pkg/vst3"
clang -O1 -g -Wall -Wextra -Werror -std=gnu11 -fvisibility=hidden -I tests tests/rude/guest.c "$@" -o "$bundle/$at/$name"
cat > "$bundle/Info.plist" <<'P'
<?xml version="1.0"?><plist version="1.0"><dict><key>CFBundleExecutable</key><string>rude</string>
<key>CFBundleIdentifier</key><string>com.bloodorng.rude</string><key>CFBundlePackageType</key><string>BNDL</string></dict></plist>
P
cp -R pkg/vst3/host "$work/kit/pkg/vst3/"
cp -R tests/rude/driver "$work/kit/rude"
echo 'Workspace { members: ["pkg/vst3/host", "rude"], toolchain: "0.0.28" }' > "$work/kit/workspace.blood"
(cd "$work/kit" && blood pkg lock --offline >/dev/null && blood --db "$work/db" build rude.main --offline --release -o "$work/rude") >"$work/build.txt" 2>&1 ||
    { cat "$work/build.txt" >&2; exit 3; }
{
    for how in none ask no-processor init channels activate active layout mono-mask f32-only setup start start-unimplemented \
        process swap clear silent silent-all unwritten infinite tail no-controls info same-id text refuse many no-class two class full \
        create create-nothing factory enter save save-empty save-null save-big apart apart-half; do echo "$how effect"; done
    for how in notes notes-ask; do echo "$how notes"; done
} > "$work/cases"
cat > "$work/one" <<'O'
work=$(dirname "$0")
rc=0
# Freed memory reads as 0x55, so that a stale pointer shows.
RUDE=$1 MallocScribble=1 MallocPreScribble=1 MALLOC_PERTURB_=85 "$work/rude" "$work/rude.vst3" "$2" >"$work/say/$1" 2>"$work/say/$1.err" || rc=$?
echo "exit $rc" >>"$work/say/$1"
O
xargs -P 6 -n 2 sh "$work/one" <"$work/cases"
while read -r how _; do echo "== $how"; cat "$work/say/$how"; done <"$work/cases" >"$work/answers.txt"
if diff "$sdk/tests/rude/answers.txt" "$work/answers.txt" >"$work/diff.txt"; then
    echo "rude: $(wc -l <"$work/cases" | tr -d ' ') cases, every answer as expected"
else
    head -40 "$work/diff.txt"
    echo "rude: answers changed, see $work/diff.txt" >&2
    exit 1
fi
