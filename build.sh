#!/bin/sh
# Build a new bundle, check it in two processes and only then replace the last result.
set -eu
cd "$(dirname "$0")"
if test "$#" -gt 1 || { test "$#" -eq 1 && test "$1" != --test; }; then
    echo "Usage: sh build.sh [--test]" >&2
    exit 2
fi
pkg=dualgain
bundle_id=music.jalopy.orng.dualgain
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) bin=MacOS ;;
    Linux-x86_64) bin=x86_64-linux ;;
    *) echo "Use Apple silicon on macOS 15 or later, or x86_64 Linux." >&2; exit 2 ;;
esac
export BLOOD_TOOLCHAIN=local BLOOD_TOOLCHAIN_AUTO=0 RAYON_NUM_THREADS=4
tool=$(command -v blood || true)
if ! test -x "$tool" || ! "$tool" --version | grep '^blood 0\.0\.28 '; then
    echo "Put the unpacked Blood 0.0.28 directory on PATH." >&2
    exit 2
fi
dist=$(dirname "$tool")
for part in std-store LICENSE THIRD-PARTY-NOTICES.md UNICODE-LICENSE.txt; do
    if ! test -r "$dist/$part"; then
        echo "Missing $part beside blood. Use the full release directory on PATH." >&2
        exit 2
    fi
done
if test "$bin" = MacOS; then
    export MACOSX_DEPLOYMENT_TARGET=15.0
    if test -z "${SDKROOT:-}"; then
        # Standalone tools can select an SDK newer than their linker.
        developer=${DEVELOPER_DIR:-$(xcode-select -p)}
        if test "$developer" = /Library/Developer/CommandLineTools && test -d "$developer/SDKs/MacOSX.sdk"; then
            SDKROOT="$developer/SDKs/MacOSX.sdk"
        else
            SDKROOT=$(xcrun --sdk macosx --show-sdk-path)
        fi
        export SDKROOT
    fi
fi
out="$PWD/build"
if test -L "$out"; then
    echo "Use a local build directory, not a symbolic link." >&2
    exit 2
fi
mkdir -p "$out"
stage=$(mktemp -d "$out/run.XXXXXX")
bundle="$stage/$pkg.vst3"
root="$bundle/Contents"
licenses="$root/Resources/Licenses"
mkdir -p "$root/$bin" "$licenses/Blood"
cp LICENSE STEINBERG-LICENSE.txt "$licenses/"
cp "$dist/LICENSE" "$dist/THIRD-PARTY-NOTICES.md" "$dist/UNICODE-LICENSE.txt" "$licenses/Blood/"

chmod 644 "$licenses/"*.txt "$licenses/LICENSE" "$licenses/Blood/"*
blood check --offline --frozen --db "$out/check-db"
blood build "$pkg" --release --emit staticlib --offline --frozen --db "$out/engine-db" \
    --emit-header "$stage/native.h" -o "$stage/engine.a"
if test "$bin" = x86_64-linux; then
    clang -std=c11 -O2 -Wall -Wextra -Werror -fPIC -shared -I"$stage" -Ipkg/vst3/host \
        pkg/vst3/edge/export.c "$stage/engine.a" -Wl,--exclude-libs,ALL -Wl,-z,defs \
        -pthread -ldl -lm -o "$root/$bin/$pkg.so"
else
    clang -std=c11 -O2 -Wall -Wextra -Werror -bundle -I"$stage" -Ipkg/vst3/host \
        pkg/vst3/edge/export.c "$stage/engine.a" -Wl,-exported_symbol,_bundleEntry \
        -Wl,-exported_symbol,_bundleExit -Wl,-exported_symbol,_GetPluginFactory \
        -o "$root/MacOS/$pkg"
    cat > "$root/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>$pkg</string>
<key>CFBundleIdentifier</key><string>$bundle_id</string>
<key>CFBundlePackageType</key><string>BNDL</string>
<key>CFBundleName</key><string>$pkg</string>
<key>CFBundleShortVersionString</key><string>0.1.0</string>
<key>CFBundleVersion</key><string>1</string>
</dict></plist>
PLIST
    codesign --force --sign - "$bundle"
    codesign --verify --strict --verbose=2 "$bundle"
fi
blood build recall.main --offline --frozen --db "$out/host-db" -o "$stage/recall"
verify() {
    "$stage/recall" "$1" "$bundle" "$stage/settings.bin" || {
        rc=$?
        case "$1/$rc" in
            save/3) echo "The class IDs differ between the starter and check/main.blood." >&2 ;;
            save/4) echo "No editable continuous control was found. Add a knob in starter/main.blood." >&2 ;;
            save/8) echo "The control edits did not reach the controller before saving." >&2 ;;
            open/9) echo "The saved control values were missing before the first audio block." >&2 ;;
            open/11) echo "The restored controls changed during the first audio block." >&2 ;;
            open/12) echo "Saving again produced different state bytes." >&2 ;;
            sound/5|sound/6|sound/7|sound/10|sound/13)
                echo "The bundle built and reopened. If you intended this sound, update check/sound.blood." >&2 ;;
            *) echo "Offline $1 failed (exit $rc)." >&2 ;;
        esac
        exit "$rc"
    }
}
verify save
verify open
echo 'Reopened at 96 kHz. Controls and saved bytes match.'
if test -e "$out/$pkg.vst3" || test -L "$out/$pkg.vst3"; then
    mv "$out/$pkg.vst3" "$stage/previous.vst3"
fi
mv "$bundle" "$out/$pkg.vst3"
echo "Built $out/$pkg.vst3"
if test "$#" -eq 1; then
    bundle="$out/$pkg.vst3"
    verify sound
    echo 'Stereo samples and bypass fade match check/sound.blood.'
fi
