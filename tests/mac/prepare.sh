#!/bin/sh
# Prepare a portable, offline check. Run after building both universal examples.
set -eu
cd "$(dirname "$0")/../.."
. ./tools.sh
dest=$1
mkdir "$dest"
work=$(mktemp -d "$out/hosts.XXXXXX")
cp -R "$out/dualgain.vst3" "$out/listen/glint.vst3" "$out/listen/stairwell.vst3" "$dest/"
cp tests/mac/run.sh "$dest/"
export BLOOD_CPU=generic MACOSX_DEPLOYMENT_TARGET=13.0
for pkg in recall listen; do
    for arch in arm64 x86_64; do
        raw="$work/$pkg-$arch"
        blood build "$pkg.main" --release --offline --frozen --target "$arch-apple-darwin" \
            --db "$out/test-$pkg-$arch" -o "$raw"
        sh pkg/vst3/edge/target.sh "$raw" "$raw.13"
    done
    lipo -create "$work/$pkg-arm64.13" "$work/$pkg-x86_64.13" -output "$dest/$pkg"
    codesign --force -s - "$dest/$pkg"
done
for test in wait wait-old; do
    set --
    if test "$test" = wait-old; then set -- -DORNG_TEST_OLD_MAC; fi
    clang -O2 -Wall -Wextra -Werror -std=c11 -arch arm64 -arch x86_64 "$@" tests/mac/wait.c -o "$dest/$test"
    codesign --force -s - "$dest/$test"
done
sed 's/"os_sync_/"foreign_/g' pkg/vst3/exporter/wait.c > "$work/lookup.c"
clang -O2 -Wall -Wextra -Werror -std=c11 -arch arm64 -arch x86_64 -Wl,-export_dynamic \
    -I"$work" tests/mac/collision.c -o "$dest/collision"
codesign --force -s - "$dest/collision"
sh "$dest/run.sh"
