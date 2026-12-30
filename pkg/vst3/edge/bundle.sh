#!/bin/sh
# sh pkg/vst3/edge/bundle.sh PACKAGE BUNDLE_ID NEW_FOLDER [native|universal]
# Build one plug-in package of this workspace as NEW_FOLDER/PACKAGE.vst3.
# Run from the workspace root. build.sh and examples/listen.sh check the tools first.
set -eu
if test "$#" -lt 3 || test "$#" -gt 4; then
    echo "Usage: sh pkg/vst3/edge/bundle.sh PACKAGE BUNDLE_ID NEW_FOLDER [native|universal]" >&2
    exit 2
fi
pkg=$1
bundle_id=$2
edge=$(dirname "$0")
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) bin=MacOS ;;
    Linux-x86_64) bin=x86_64-linux ;;
    Linux-aarch64) bin=aarch64-linux ;;
    *) echo "Use Apple silicon on macOS 15 or later, or Linux on x86_64 or arm64." >&2; exit 2 ;;
esac
mode=${4-native}
case "$bin/$mode" in
    MacOS/universal|*/native) ;;
    *) echo "Use native, or universal on an Apple silicon Mac." >&2; exit 2 ;;
esac
stage=$3
mkdir "$stage"
dist=$(dirname "$(command -v blood)")
root="$stage/$pkg.vst3/Contents"
licenses="$root/Resources/Licenses"
mkdir -p "$root/$bin" "$licenses/Blood"
cp LICENSE STEINBERG-LICENSE.txt "$licenses/"
cp "$dist/LICENSE" "$dist/THIRD-PARTY-NOTICES.md" "$dist/UNICODE-LICENSE.txt" "$licenses/Blood/"
chmod 644 "$licenses/"*.txt "$licenses/LICENSE" "$licenses/Blood/"*
set --
# Blood would use what newer processors add. A plug-in also goes to older ones.
export BLOOD_CPU=generic
if test "$bin" = MacOS; then
    # Blood has no Intel Mac static archive. Keep both engines together and
    # link relative to this bundle, even after a move or a project rename.
    export MACOSX_DEPLOYMENT_TARGET=13.0
    archs=arm64
    if test "$mode" = universal; then archs="arm64 x86_64"; fi
    mkdir "$root/Frameworks"
    for arch in $archs; do
        slice="$stage/$arch"
        mkdir "$slice"
        blood build "$pkg" --release --target "$arch-apple-darwin" --emit cdylib --offline --frozen \
            --db "${ENGINE_DB:-$stage/db}-$arch" --emit-header "$slice/native.h" -o "$slice/$pkg-engine.dylib"
        sh "$edge/target.sh" "$slice/$pkg-engine.dylib" "$slice/engine"
        set -- "$@" "$slice/engine"
    done
    cp "$stage/arm64/native.h" "$stage/native.h"
    engine="$root/Frameworks/$pkg-engine.dylib"
    if test "$mode" = universal; then
        cmp "$stage/arm64/native.h" "$stage/x86_64/native.h"
        lipo -create "$@" -output "$engine"
        set -- -arch arm64 -arch x86_64
    else
        cp "$stage/arm64/engine" "$engine"
        set -- -arch arm64
    fi
    install_name_tool -id "@loader_path/../Frameworks/$pkg-engine.dylib" "$engine"
    codesign --force --sign - "$engine"
else
    engine="$stage/engine.a"
    blood build "$pkg" --release --emit staticlib --offline --frozen --db "${ENGINE_DB:-$stage/db}" \
        --emit-header "$stage/native.h" -o "$engine"
fi

# The header lists what the plug-in exports. Turn on only what it asks for.
has() { grep -q " $1(" "$stage/native.h"; }
all() { # package needs every one of these, or none
    for name in "$@"; do has "$name" || { echo "$pkg also has to export $name." >&2; exit 2; }; done
}
if has orng_open; then all orng_clear orng_close orng_process_held; set -- "$@" -DORNG_MEMORY=1; fi
if has orng_tail; then set -- "$@" -DORNG_TAIL=1; fi
if has orng_gesture; then
    all orng_editor_size orng_paint
    if test "$bin" = MacOS; then
        # Two plug-ins in one host must not register the same Objective-C class.
        build=$(cat "$engine" "$edge/export.c" "$edge/view.h" "$edge/child.h" "$edge/child.m" | shasum -a 256 | cut -c1-16)
        set -- "$@" -DORNG_GESTURE=1 "-DORNG_CHILD=OrngEditor_${pkg}_$build" "$edge/child.m" -framework AppKit
    else
        echo "The window of $pkg needs a Mac so far. Here the host shows its own controls." >&2
    fi
fi
if test "$bin" != MacOS; then
    # Blood 0.0.28 registers a pthread key whose exit callback lives in this
    # image. blood_thread_leave() flushes the caller but does not revoke the
    # key. A host may close the module before any of its scan or audio threads
    # exit. Keep the code mapped until process exit, even after dlclose.
    clang -std=c11 -O2 -Wall -Wextra -Werror -fPIC -shared -I"$stage" "$@" \
        "$edge/export.c" "$engine" -Wl,--exclude-libs,ALL -Wl,-z,defs -Wl,-z,nodelete \
        -pthread -ldl -lm -o "$root/$bin/$pkg.so"
    exit
fi
clang -std=c11 -O2 -Wall -Wextra -Werror -bundle -I"$stage" "$@" \
    "$edge/export.c" "$engine" -Wl,-exported_symbol,_bundleEntry \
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
codesign --force --sign - "$stage/$pkg.vst3"
if test "$bin" = MacOS; then
    for image in "$root/MacOS/$pkg" "$engine"; do
        case "$mode/$(lipo -archs "$image")" in
            "universal/x86_64 arm64"|"universal/arm64 x86_64"|native/arm64) ;;
            *) echo "Unexpected architecture in $image" >&2; exit 1 ;;
        esac
        for arch in $archs; do
            floor=$(otool -arch "$arch" -l "$image" | awk '/minos/ {print $2}')
            test "$floor" = "$MACOSX_DEPLOYMENT_TARGET" || {
                echo "$image ($arch) targets macOS $floor, expected $MACOSX_DEPLOYMENT_TARGET" >&2
                exit 1
            }
        done
    done
    codesign --verify --all-architectures --strict "$engine"
fi
codesign --verify --all-architectures --strict --verbose=2 "$stage/$pkg.vst3"
