#!/bin/sh
# sh pkg/clap/edge/plugin.sh PACKAGE PLUGIN_ID NEW_FOLDER [native|universal]
# Build one plug-in package of this workspace as NEW_FOLDER/PACKAGE.clap, a CLAP
# plug-in: a bundle on a Mac, one file on Linux. Same package and same exports
# as the VST3. PLUGIN_ID is the name hosts know it by, like com.you.gain.
# universal is one bundle for Apple silicon and Intel Macs, from macOS 13.
# Run from the workspace root. clap.sh checks the tools first. Nothing is installed.
#   ORNG_CLAP_VENDOR="Your Name"   the VST3's vendor if unset
set -eu
if test "$#" -lt 3 || test "$#" -gt 4; then
    echo "Usage: sh pkg/clap/edge/plugin.sh PACKAGE PLUGIN_ID NEW_FOLDER [native|universal]" >&2
    exit 2
fi
pkg=$1
plugin_id=$2
mode=${4-native}
edge=$(dirname "$0")
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) mac=true ;;
    Linux-x86_64|Linux-aarch64) mac=false ;;
    *) echo "Use Apple silicon on macOS 15 or later, or Linux on x86_64 or arm64." >&2; exit 2 ;;
esac
# One name for every format: the line new.py wrote into the VST3 edge of this workspace.
vendor=${ORNG_CLAP_VENDOR:-$(sed -n 's/^priv const VENDOR: \[u8\] = b"\(.*\)"$/\1/p' pkg/vst3/edge/factory.blood)}
# The version stands once, in the plug-in's own package.blood, as for the VST3 and the Audio Unit.
own=$(grep -l "^ *name: \"$pkg\"" ./*/package.blood ./*/*/package.blood ./*/*/*/package.blood 2>/dev/null | grep -v '^\./build/' | head -n 1)
version=$(sed -n 's/^ *version: *"\([0-9]*\.[0-9]*\.[0-9]*\)".*/\1/p' "${own:-/dev/null}" | head -n 1)
if test -z "$version"; then echo "Write the version of $pkg as three numbers, such as 1.0.0, in its package.blood." >&2; exit 2; fi
case "$plugin_id" in *[!a-zA-Z0-9._-]*|'') echo "PLUGIN_ID is letters, digits, dots and dashes, like com.you.gain." >&2; exit 2 ;; esac
case "$vendor" in '') echo "The vendor name may not be empty. It is ORNG_CLAP_VENDOR, or the VENDOR line in pkg/vst3/edge/factory.blood." >&2; exit 2 ;; esac
# For tests/clap/run.sh: ORNG_FAULT=1..34 and 40..46, 52 and 54 plants a fault (20 only pauses where 19 breaks), ORNG_CLAP_SANITIZE=asan|tsan
# builds the Blood code with that sanitizer, as an archive for the test host.
sanitize=${ORNG_CLAP_SANITIZE:-}
case "$sanitize" in ''|asan|tsan) ;; *) echo "ORNG_CLAP_SANITIZE is asan or tsan." >&2; exit 2 ;; esac
fault=${ORNG_FAULT:-0}
case "$fault" in [0-9] | 1[0-9] | 2[0-9] | 3[0-9] | 4[0-6] | 52 | 54) ;; *) echo "ORNG_FAULT is a number from 1 to 34, or 40..46, 52 and 54." >&2; exit 2 ;; esac
case "$mac/$mode/$sanitize" in
    */native/*|true/universal/) ;;
    *) echo "Use native, or universal on an Apple silicon Mac and without ORNG_CLAP_SANITIZE." >&2; exit 2 ;;
esac
mkdir "$3"
stage=$(cd "$3" && pwd)
export BLOOD_CPU=generic
if $mac; then export MACOSX_DEPLOYMENT_TARGET=13.0; fi
# A quick build only for its header, which lists what the plug-in exports.
blood build "$pkg" --dev --emit staticlib --offline --frozen --db "${ENGINE_DB:-$stage/db}" \
    --emit-header "$stage/native.h" -o "$stage/look.a"
has() { grep -q " $1(" "$stage/native.h"; }
all() { # package needs every one of these, or none
    for name in "$@"; do has "$name" || { echo "$pkg also has to export $name." >&2; exit 2; }; done
}
memory=false
tail=false
if has orng_inst_open || has orng_inst_process; then
    echo "$pkg hears everything through orng_inst_, and the CLAP plug-in does not carry that yet. Build the VST3." >&2; exit 2
fi
block=false
if has orng_block || has orng_wants; then all orng_wants orng_block orng_open orng_clear orng_close; memory=true; block=true
elif has orng_open; then all orng_clear orng_close orng_process_held; memory=true; else all orng_process_many; fi
if has orng_tail; then tail=true; fi
if has orng_gesture || has orng_window_open; then
    echo "The window of $pkg is not in the CLAP plug-in yet. The host shows its own controls." >&2
fi
# It wants to know when a plug-in begins and ends: both names, as in the VST3 build.
life=false
if has orng_made || has orng_gone; then all orng_made orng_gone; life=true; fi
# Its number comes to each sound it opens: both joins, as in the VST3 build, and the two names above.
# The window of a CLAP plug-in is the host's for now, so orng_join_window is never called there.
join=false
if has orng_join_sound || has orng_join_window; then all orng_join_sound orng_join_window orng_made orng_gone; join=true; life=true; fi
# Data of its own beside the controls, a recording for one, saved in the same
# bytes as the VST3 saves it: all eleven names and memory to keep it in. The
# list is the VST3 build's.
doc=false
docs=$(sed -n 's/^docs="\(.*\)"$/\1/p' pkg/vst3/edge/bundle.sh)
test -n "$docs" || { echo "pkg/vst3/edge/bundle.sh has no docs line any more." >&2; exit 2; }
# shellcheck disable=SC2086
for name in $docs; do if has "$name"; then all $docs orng_open; doc=true; fi; done
# Plug-in and edge become one Blood image, so there is one Blood runtime in it.
# Blood builds what a workspace names and takes no links to packages, so the
# build works on a copy of this workspace with one small package added:
# `orng_wrap` holds the three functions entry.c calls and a stand-in for each
# function this plug-in leaves out. ORNG_CLAP_WORKSPACE names a folder for that
# copy that several builds share (the tests do).
ws=${ORNG_CLAP_WORKSPACE:-$stage/ws}
if test ! -d "$ws"; then
    mkdir "$ws"
    { tr '\n' ' ' < workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\(.*\)".*/\1/p' > "$stage/members"
    while read -r member; do
        for folder in $member; do # a member may be a pattern such as examples/*
            test -d "$folder" || continue
            mkdir -p "$ws/$(dirname "$folder")"
            cp -R "$folder" "$ws/$folder"
        done
    done < "$stage/members"
    sed 's/members: \[/members: ["orng_wrap", /' workspace.blood > "$ws/workspace.blood"
    if test -e package.lock; then cp package.lock "$ws/"; fi
    mkdir "$ws/orng_wrap"
fi
grep -q 'members: \["orng_wrap", ' "$ws/workspace.blood" || { echo "workspace.blood has no members list on one line." >&2; exit 2; }
cp "$edge"/*.blood "$ws/pkg/clap/edge/" # a shared copy may be older than the edge
sed "s/^const FAULT: u32 = [0-9]*\$/const FAULT: u32 = $fault/" "$edge/layout.blood" > "$ws/pkg/clap/edge/layout.blood"
grep -q "^const FAULT: u32 = $fault\$" "$ws/pkg/clap/edge/layout.blood" || { echo "pkg/clap/edge/layout.blood has no FAULT line." >&2; exit 2; }
# Text inside a Blood text: the two signs it keeps for itself are written out.
quoted() { printf '%s' "$1" | sed 's/\\/\\\\/g; s/"/\\"/g'; }
link=', macos: Link { frameworks: ["AppKit"] }' # orng.native brings its window code along
if test -n "$sanitize"; then link=; fi # a static library cannot carry it
cat >"$ws/orng_wrap/package.blood" <<WRAP
Package {
    name: "orng_wrap", version: "0.1.0", caps: [], ffi: Ffi { symbols: ["orng_*"]$link }
    deps: [
        Dep { name: "orng.native", allow_ffi: true }, Dep { name: "orng.au", allow_ffi: true }
        Dep { name: "orng.clap.edge", allow_ffi: true }, Dep { name: "$pkg", allow_ffi: true }
    ]
}
WRAP
cat >"$ws/orng_wrap/wrap.blood" <<WRAP
// Made by plugin.sh. The entry of $pkg and a stand-in for each function it does not have.
namespace orng_wrap
@export("orng_clap_init") pub fn init(ground: u64) -> bool {
    provide { std.Unsafe, orng.native.Native, orng.native.Plugin, orng.clap.edge.Own } {
        orng.clap.edge.enter(ground, orng.native.Features {
            memory: $memory, tail: $tail, life: $life, touch: false, meters: false, editor: false, many: false
            part: false, meter_paint: false, tick: false, doc: $doc, edits: false, join: $join, own_window: false, items: false, inst: false, block: $block, window: c""
        }, orng.clap.edge.Words { id: c"$plugin_id", vendor: c"$(quoted "$vendor")", version: c"$version" })
    }
}
@export("orng_clap_deinit") pub fn deinit(ground: u64) {
    provide { std.Unsafe, orng.native.Native } { orng.clap.edge.leave(ground) }
}
@export("orng_clap_factory") pub fn factory(ground: u64, id: u64) -> u64 {
    provide { std.Unsafe, orng.native.Native } { orng.clap.edge.factory(ground, id) }
}
WRAP
# The stand-ins are the lines of the VST3 build itself, read from its script, so
# the builds cannot drift apart when a plug-in gains an optional function.
stub() { # NAME "PARAMETERS" "-> RESULT { VALUE }"
    has "$1" || printf '@c_fn("%s") pub fn %s(%s) %s\n' "$1" "$1" "$2" "$3" >> "$ws/orng_wrap/wrap.blood"
}
grep -E '^(sound=|stub )' pkg/vst3/edge/bundle.sh > "$stage/stand-ins"
grep -q '^stub orng_process_many ' "$stage/stand-ins" || { echo "pkg/vst3/edge/bundle.sh has no stand-in lines any more." >&2; exit 2; }
. "$stage/stand-ins"
(cd "$ws" && blood pkg lock --offline >/dev/null)
build() { # TARGET-OPTIONS KIND OUTPUT DB
    # shellcheck disable=SC2086
    (cd "$ws" && blood build orng_wrap --release $1 --emit "$2" --offline --frozen --db "$4" -o "$3")
}
if test -n "$sanitize"; then
    build "--$sanitize" staticlib "$stage/unit.a" "$ws.db-$sanitize"
    echo "Sanitizer build for the tests: $stage/unit.a. No plug-in."
    exit 0
fi
dist=$(dirname "$(command -v blood)")
licenses() { # folder
    mkdir -p "$1/Blood"
    cp LICENSE "$1/"
    cp "$dist/LICENSE" "$dist/THIRD-PARTY-NOTICES.md" "$dist/UNICODE-LICENSE.txt" "$1/Blood/"
    chmod 644 "$1/LICENSE" "$1/Blood/"*
}
if ! $mac; then
    # One file. The archive holds Blood's code, entry.c the record a host looks
    # for. Blood 0.0.28 leaves a function for the end of each thread in this
    # file, and a host may close a plug-in while such threads live: the code
    # stays mapped until the program ends. The atomics come from the archive, so
    # nobody has to install a library.
    build "" staticlib "$stage/engine.a" "$ws.db-native"
    echo '{ global: clap_entry; local: *; };' > "$stage/exports"
    clang -std=c11 -O2 -fPIC -shared "$edge/entry.c" "$stage/engine.a" \
        -Wl,--exclude-libs,libatomic.a -Wl,-z,defs -Wl,-z,nodelete -Wl,--version-script="$stage/exports" \
        -Wl,--push-state,-Bstatic -latomic -Wl,--pop-state -pthread -ldl -lm -o "$stage/$pkg.clap"
    licenses "$stage/$pkg.clap.licenses"
    echo "Its licenses are in $stage/$pkg.clap.licenses: they travel with the file."
    exit
fi
# Blood makes no static library for Intel Macs, and its dynamic library shows
# functions only. So a bundle holds two files: Blood's library, one for each
# processor joined in one, and beside it the few lines of entry.c as the file a
# host opens. target.sh is the VST3's: it sets the oldest macOS a file says it
# runs on.
archs=arm64
if test "$mode" = universal; then archs="arm64 x86_64"; fi
set --
flags=
for arch in $archs; do
    { build "--target $arch-apple-darwin" cdylib "$stage/$arch.dylib" "$ws.db-$arch" &&
        sh pkg/vst3/edge/target.sh "$stage/$arch.dylib" "$stage/$arch.13" && touch "$stage/$arch.ok"; } &
    set -- "$@" "$stage/$arch.13"
    flags="$flags -arch $arch"
done
wait
for arch in $archs; do test -e "$stage/$arch.ok" || { echo "The $arch build failed." >&2; exit 1; }; done
root="$stage/$pkg.clap/Contents"
mkdir -p "$root/MacOS" "$root/Frameworks"
licenses "$root/Resources/Licenses"
engine="$root/Frameworks/$pkg.engine.dylib"
lipo -create "$@" -output "$engine"
install_name_tool -id "@loader_path/../Frameworks/$pkg.engine.dylib" "$engine"
# shellcheck disable=SC2086
clang -std=c11 -O2 $flags -bundle -DORNG_ENGINE_APART "$edge/entry.c" "$engine" \
    -Wl,-exported_symbol,_clap_entry -o "$root/MacOS/$pkg"
for file in "$engine" "$root/MacOS/$pkg"; do
    for arch in $archs; do
        floor=$(otool -arch "$arch" -l "$file" | awk '/minos/ {print $2}')
        test "$floor" = "$MACOSX_DEPLOYMENT_TARGET" || {
            echo "$file ($arch) targets macOS $floor, expected $MACOSX_DEPLOYMENT_TARGET" >&2
            exit 1
        }
    done
done
plain() { printf '%s' "$1" | sed 's/&/\&amp;/g; s/</\&lt;/g; s/>/\&gt;/g'; }
cat >"$root/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>$pkg</string>
<key>CFBundleIdentifier</key><string>$plugin_id.clap</string>
<key>CFBundlePackageType</key><string>BNDL</string>
<key>CFBundleName</key><string>$pkg</string>
<key>CFBundleShortVersionString</key><string>$(plain "$version")</string>
<key>CFBundleVersion</key><string>1</string>
</dict></plist>
PLIST
plutil -lint "$root/Info.plist" >/dev/null
codesign --force --sign - "$engine"
codesign --force --sign - "$stage/$pkg.clap"
codesign --verify --all-architectures --strict --verbose=2 "$stage/$pkg.clap"
