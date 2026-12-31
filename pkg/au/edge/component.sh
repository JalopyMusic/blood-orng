#!/bin/sh
# sh pkg/au/edge/component.sh PACKAGE BUNDLE_ID NEW_FOLDER [native|universal]
# Build one plug-in package of this workspace as NEW_FOLDER/PACKAGE.component, an
# Audio Unit (version 2) for Mac hosts. Same package and same exports as the VST3.
# universal is one file for Apple silicon and Intel Macs. Both run from macOS 13.
# Run from the workspace root. au.sh checks the tools first. Nothing is installed.
#   ORNG_AU_VENDOR="Your Name"   shown before the plug-in's name; the VST3's vendor if unset
#   ORNG_AU_MAKER=Abcd           your four-character maker code, one capital at least
#   ORNG_AU_SUBTYPE=abcd         four characters for this plug-in; made from its class ID if unset
#   ORNG_AU_TRACE=1              a build that writes down what the host sends (see README)
set -eu
if test "$#" -lt 3 || test "$#" -gt 4; then
    echo "Usage: sh pkg/au/edge/component.sh PACKAGE BUNDLE_ID NEW_FOLDER [native|universal]" >&2
    exit 2
fi
pkg=$1
bundle_id=$2
mode=${4-native}
edge=$(dirname "$0")
if test "$(uname -s)-$(uname -m)" != Darwin-arm64; then
    echo "An Audio Unit is a Mac format. Build on Apple silicon with macOS 15 or later." >&2
    exit 2
fi
# One name for both formats: the line new.py wrote into the VST3 edge of this workspace.
vendor=${ORNG_AU_VENDOR:-$(sed -n 's/^priv const VENDOR: \[u8\] = b"\(.*\)"$/\1/p' pkg/vst3/edge/factory.blood)}
maker=${ORNG_AU_MAKER:-OrnG}
four() { case "$1" in ????) case "$1" in *[!a-zA-Z0-9]*) return 1 ;; esac ;; *) return 1 ;; esac; }
four "$maker" || { echo "ORNG_AU_MAKER has to be four letters or digits." >&2; exit 2; }
case "$maker" in *[A-Z]*) ;; *) echo "Apple keeps all-lowercase maker codes for itself. Use a capital in ORNG_AU_MAKER." >&2; exit 2 ;; esac
case "$vendor" in *:*|'') echo "The vendor name may not be empty or hold a colon. It is ORNG_AU_VENDOR, or the VENDOR line in pkg/vst3/edge/factory.blood." >&2; exit 2 ;; esac
# Text for the property list: the three signs XML keeps for itself are written out.
plain() { printf '%s' "$1" | sed 's/&/\&amp;/g; s/</\&lt;/g; s/>/\&gt;/g'; }
# For tests/au/run.sh: ORNG_FAULT=1..62 plants a fault (16 to 20 and 58 are free; 22 and 30 only pause where 21 and 29 break), ORNG_AU_SANITIZE=asan|tsan|ubsan
# builds the unit with Blood's own sanitizer of that name.
sanitize=
case "${ORNG_AU_SANITIZE:-}" in
    '') ;;
    asan) sanitize=address ;;
    tsan) sanitize=thread ;;
    ubsan) sanitize=undefined ;;
    *) echo "ORNG_AU_SANITIZE is asan, tsan or ubsan." >&2; exit 2 ;;
esac
fault=${ORNG_FAULT:-0}
trace=false
if test "${ORNG_AU_TRACE:-0}" = 1; then
    trace=true
    echo "Trace build: it writes down what the host sends. Not for release." >&2
fi
case "$fault" in [0-9] | 1[0-9] | 2[0-9] | 3[0-9] | 4[0-9] | 5[0-9] | 6[0-2]) ;; *) echo "ORNG_FAULT is a number from 0 to 62." >&2; exit 2 ;; esac
case "$mode/$sanitize" in
    native/*|universal/) ;;
    *) echo "Use native, or universal without ORNG_AU_SANITIZE." >&2; exit 2 ;;
esac
# The version stands once, in the plug-in's own package.blood. Logic checks a unit again when the number grows.
own=$(grep -l "^ *name: \"$pkg\"" ./*/package.blood ./*/*/package.blood ./*/*/*/package.blood 2>/dev/null | grep -v '^\./build/' | head -n 1)
version=$(sed -n 's/^ *version: *"\([0-9]*\.[0-9]*\.[0-9]*\)".*/\1/p' "${own:-/dev/null}" | head -n 1)
if test -z "$version"; then echo "Write the version of $pkg as three numbers, such as 1.0.0, in its package.blood." >&2; exit 2; fi
number=$(echo "$version" | awk -F. '$1 < 32768 && $2 < 256 && $3 < 256 { print $1 * 65536 + $2 * 256 + $3 }')
if test -z "$number" || test "$number" = 0; then echo "An Audio Unit cannot carry version $version: the second and third number end at 255, and 0.0.0 is none." >&2; exit 2; fi
mkdir "$3"
stage=$(cd "$3" && pwd)
export MACOSX_DEPLOYMENT_TARGET=13.0 BLOOD_CPU=generic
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
    echo "$pkg hears everything through orng_inst_, and the Audio Unit does not carry that yet. Build the VST3." >&2; exit 2
fi
block=false
if has orng_block || has orng_wants; then all orng_wants orng_block orng_open orng_clear orng_close; memory=true; block=true
elif has orng_open; then all orng_clear orng_close orng_process_held; memory=true; else all orng_process_many; fi
if has orng_tail; then tail=true; fi
# It wants to know when a unit begins and ends: both names, as in the VST3 build.
life=false
if has orng_made || has orng_gone; then all orng_made orng_gone; life=true; fi
# Its number comes to each sound it opens: both joins, as in the VST3 build, and the two names above.
# The window of an Audio Unit is the host's, so orng_join_window is never called there.
join=false
if has orng_join_sound || has orng_join_window; then all orng_join_sound orng_join_window orng_made orng_gone; join=true; life=true; fi
# Data of its own beside the controls, saved in the same bytes as the VST3 saves it: all eleven
# names and memory to keep it in. The list is the VST3 build's.
doc=false
docs=$(sed -n 's/^docs="\(.*\)"$/\1/p' pkg/vst3/edge/bundle.sh)
test -n "$docs" || { echo "pkg/vst3/edge/bundle.sh has no docs line any more." >&2; exit 2; }
# shellcheck disable=SC2086
for name in $docs; do if has "$name"; then all $docs orng_open; doc=true; fi; done
if has orng_gesture || has orng_window_open; then
    echo "The window of $pkg is not in the Audio Unit yet. The host shows its own controls." >&2
fi
# Plug-in and edge become one Blood image, so there is one Blood runtime in it.
# Blood builds what a workspace names and takes no links to packages, so the build
# works on a copy of this workspace with one small package added: `orng_wrap` holds the
# name Apple calls and a stand-in for each function this plug-in leaves out.
# ORNG_AU_WORKSPACE names a folder for that copy that several builds share (the tests do).
ws=${ORNG_AU_WORKSPACE:-$stage/ws}
if test ! -d "$ws"; then
    mkdir "$ws"
    { tr '\n' ' ' < workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\(.*\)".*/\1/p' > "$stage/members"
    while read -r member; do
        for folder in $member; do # a member may be a pattern such as examples/*
            test -d "$folder" || continue
            # One member may lie inside another. The source may be read-only, this copy is written to.
            mkdir -p "$ws/$folder"
            cp -R "$folder/." "$ws/$folder/"
            chmod -R u+w "$ws/$folder"
        done
    done < "$stage/members"
    sed 's/members: \[/members: ["orng_wrap", /' workspace.blood > "$ws/workspace.blood"
    if test -e package.lock; then cp package.lock "$ws/"; chmod u+w "$ws/package.lock"; fi
    mkdir "$ws/orng_wrap"
fi
grep -q 'members: \["orng_wrap", ' "$ws/workspace.blood" || { echo "workspace.blood has no members list on one line." >&2; exit 2; }
sed -i '' "s/^const FAULT: u32 = [0-9]*\$/const FAULT: u32 = $fault/" "$ws/pkg/au/edge/layout.blood"
sed -i '' "s/^const TRACE: bool = [a-z]*\$/const TRACE: bool = $trace/" "$ws/pkg/au/edge/trace.blood"
grep -q "^const TRACE: bool = $trace\$" "$ws/pkg/au/edge/trace.blood" || { echo "pkg/au/edge/trace.blood has no TRACE line." >&2; exit 2; }
grep -q "^const FAULT: u32 = $fault\$" "$ws/pkg/au/edge/layout.blood" || { echo "pkg/au/edge/layout.blood has no FAULT line." >&2; exit 2; }
deps="Dep { name: \"orng.native\", allow_ffi: true }, Dep { name: \"orng.au\", allow_ffi: true }, Dep { name: \"orng.au.edge\", allow_ffi: true }, Dep { name: \"$pkg\", allow_ffi: true }"
link=', macos: Link { frameworks: ["AudioToolbox", "CoreFoundation"] }'
if test -n "$sanitize"; then link=; fi # a static library cannot carry it
cat >"$ws/orng_wrap/package.blood" <<WRAP
Package { name: "orng_wrap", version: "0.1.0", caps: [], ffi: Ffi { symbols: ["OrngAUFactory", "orng_*"]$link }, deps: [$deps] }
WRAP
asks=0u32
if test "$block" = true; then asks='orng.native.Plugin.wants()'; fi
cat >"$ws/orng_wrap/wrap.blood" <<WRAP
// Made by component.sh. The entry of $pkg and a stand-in for each function it does not have.
namespace orng_wrap
@export("OrngAUFactory") pub fn factory(wanted: u64) -> u64 {
    provide { std.Unsafe, orng.native.Native, orng.native.Plugin, orng.au.edge.Own } {
        orng.au.edge.make(wanted, orng.native.Features {
            memory: $memory, tail: $tail, life: $life, touch: false, meters: false, editor: false, many: false
            part: false, meter_paint: false, tick: false, doc: $doc, edits: false, join: $join, own_window: false, items: false, inst: false, block: $block, window: c""
        })
    }
}
@export("orng_au_who") pub fn who(mut out: [u8]) -> u32 {
    provide { std.Unsafe, orng.native.Native, orng.native.Plugin } { orng.au.edge.who(mut out) }
}
// What it asks of the host beside its sound, for the builder: orng_wants, or nothing.
@export("orng_au_wants") pub fn wants() -> u32 {
    provide { std.Unsafe, orng.native.Native, orng.native.Plugin } { $asks }
}
WRAP
# The stand-ins are the lines of the VST3 build itself, read from its script, so
# the two builds cannot drift apart when a plug-in gains an optional function.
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
    build "--$ORNG_AU_SANITIZE" staticlib "$stage/unit.a" "$ws.db-$ORNG_AU_SANITIZE"
    echo "Sanitizer build for the tests: $stage/unit.a. No bundle."
    exit 0
fi
# Blood makes no static library for Intel Macs. So its dynamic library is the
# unit, one for each processor, joined in one file. target.sh is the VST3's:
# it sets the oldest macOS the file says it runs on.
archs=arm64
if test "$mode" = universal; then archs="arm64 x86_64"; fi
set --
for arch in $archs; do
    { build "--target $arch-apple-darwin" cdylib "$stage/$arch.dylib" "$ws.db-$arch" &&
        sh pkg/vst3/edge/target.sh "$stage/$arch.dylib" "$stage/$arch.13" && touch "$stage/$arch.ok"; } &
    set -- "$@" "$stage/$arch.13"
done
wait
for arch in $archs; do test -e "$stage/$arch.ok" || { echo "The $arch build failed." >&2; exit 1; }; done
# Ask the plug-in who it is: kind, name and four characters made from its class ID.
python3 -EsB "$edge/who.py" "$stage/arm64.13" >"$stage/identity"
kind=$(sed -n 1p "$stage/identity")
subtype=${ORNG_AU_SUBTYPE:-$(sed -n 2p "$stage/identity")}
name=$(sed -n 3p "$stage/identity")
four "$subtype" || { echo "ORNG_AU_SUBTYPE has to be four letters or digits." >&2; exit 2; }
case "$name" in '') echo "The plug-in has no name." >&2; exit 2 ;; esac
wants=$(sed -n 4p "$stage/identity")
# The system gives keys to instruments and to units for notes alone. An effect that sends notes gets none there.
if test "$kind" = effect && test $(( ${wants:-0} & 4 )) -ne 0; then
    echo "As an Audio Unit $pkg sends notes and gets none: a music program plays keys only into instruments and into plug-ins for notes alone (.Notes)."
fi
case "$kind" in
    effect) type=aufx; tag=Effects ;;
    instrument) type=aumu; tag=Synth ;;
    notes) type=aumi; tag=MIDI ;;
    *) echo "$pkg is neither an effect nor an instrument, nor one for notes alone." >&2; exit 2 ;;
esac
# The command may be a link, as in ~/.local/bin. Blood's own files lie beside the real one.
dist=$(dirname "$(readlink -f "$(command -v blood)")")
root="$stage/$pkg.component/Contents"
licenses="$root/Resources/Licenses"
mkdir -p "$root/MacOS" "$licenses/Blood"
cp LICENSE "$licenses/"
cp "$dist/LICENSE" "$dist/THIRD-PARTY-NOTICES.md" "$dist/UNICODE-LICENSE.txt" "$licenses/Blood/"
chmod 644 "$licenses/LICENSE" "$licenses/Blood/"*
lipo -create "$@" -output "$root/MacOS/$pkg"
install_name_tool -id "$pkg" "$root/MacOS/$pkg" # not the path it was built in
for arch in $archs; do
    floor=$(otool -arch "$arch" -l "$root/MacOS/$pkg" | awk '/minos/ {print $2}')
    test "$floor" = "$MACOSX_DEPLOYMENT_TARGET" || {
        echo "$root/MacOS/$pkg ($arch) targets macOS $floor, expected $MACOSX_DEPLOYMENT_TARGET" >&2
        exit 1
    }
done
cat >"$root/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>$pkg</string>
<key>CFBundleIdentifier</key><string>$bundle_id.audiounit</string>
<key>CFBundlePackageType</key><string>BNDL</string>
<key>CFBundleName</key><string>$pkg</string>
<key>CFBundleShortVersionString</key><string>$version</string>
<key>CFBundleVersion</key><string>$version</string>
<key>AudioComponents</key><array><dict>
<key>type</key><string>$type</string>
<key>subtype</key><string>$subtype</string>
<key>manufacturer</key><string>$maker</string>
<key>name</key><string>$(plain "$vendor: $name")</string>
<key>description</key><string>$(plain "$name")</string>
<key>version</key><integer>$number</integer>
<key>factoryFunction</key><string>OrngAUFactory</string>
<key>sandboxSafe</key><true/>
<key>tags</key><array><string>$tag</string></array>
</dict></array>
</dict></plist>
PLIST
plutil -lint "$root/Info.plist" >/dev/null
codesign --force --sign - "$stage/$pkg.component"
codesign --verify --all-architectures --strict --verbose=2 "$stage/$pkg.component"
echo "$type $subtype $maker" >"$stage/codes"
