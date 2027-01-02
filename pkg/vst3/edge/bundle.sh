#!/bin/sh
# sh pkg/vst3/edge/bundle.sh PACKAGE BUNDLE_ID NEW_FOLDER [native|universal]
# Build one plug-in package of this workspace as NEW_FOLDER/PACKAGE.vst3.
# universal is one file for Apple silicon and Intel Macs, from macOS 13.
# Run from the workspace root. build.sh and examples/listen.sh check the tools first.
# EDGE_CHECK=address or thread adds that sanitizer. Only a host that has the
# same one can load the result.
set -eu
if test "$#" -lt 3 || test "$#" -gt 4; then
    echo "Usage: sh pkg/vst3/edge/bundle.sh PACKAGE BUNDLE_ID NEW_FOLDER [native|universal]" >&2
    exit 2
fi
pkg=$1
bundle_id=$2
edge=$(dirname "$0")
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) bin=MacOS entry=bundleEntry leave=bundleExit ;;
    Linux-x86_64) bin=x86_64-linux entry=ModuleEntry leave=ModuleExit ;;
    Linux-aarch64) bin=aarch64-linux entry=ModuleEntry leave=ModuleExit ;;
    *) echo "Use Apple silicon on macOS 15 or later, or Linux on x86_64 or arm64." >&2; exit 2 ;;
esac
case "${EDGE_CHECK:-}" in
    "") blood_check= clang_check= ;;
    address) blood_check=--asan clang_check=-fsanitize=address ;;
    thread) blood_check=--tsan clang_check=-fsanitize=thread ;;
    *) echo "EDGE_CHECK is address or thread." >&2; exit 2 ;;
esac
mode=${4-native}
case "$bin/$mode/${EDGE_CHECK:-}" in
    */native/*|MacOS/universal/) ;;
    *) echo "Use native, or universal on an Apple silicon Mac and without EDGE_CHECK." >&2; exit 2 ;;
esac
mkdir "$3"
stage=$(cd "$3" && pwd)
# The command may be a link, as in ~/.local/bin. Blood's own files lie beside the real one.
dist=$(dirname "$(readlink -f "$(command -v blood)")")
root="$stage/$pkg.vst3/Contents"
licenses="$root/Resources/Licenses"
mkdir -p "$root/$bin" "$licenses/Blood"
cp LICENSE STEINBERG-LICENSE.txt "$licenses/"
# The licenses of the letters in orng.draw go with every copy.
for letters in pkg/draw/OFL-*.txt; do if test -f "$letters"; then cp "$letters" "$licenses/"; fi; done
cp "$dist/LICENSE" "$dist/THIRD-PARTY-NOTICES.md" "$dist/UNICODE-LICENSE.txt" "$licenses/Blood/"
chmod 644 "$licenses/"*.txt "$licenses/LICENSE" "$licenses/Blood/"*
# Blood would use what newer processors add. A plug-in also goes to older ones.
export BLOOD_CPU=generic
if test "$bin" = MacOS; then export MACOSX_DEPLOYMENT_TARGET=13.0; fi
# A quick build only for its header, which lists what the plug-in exports.
look() { blood build "$pkg" --dev --emit "$1" --offline --frozen --db "${ENGINE_DB:-$stage/db}" --emit-header "$stage/native.h" -o "$stage/look.a"; }
# A static library cannot carry what the package itself links, such as a framework of the Mac.
look staticlib 2>"$stage/look.txt" || { grep -q "cannot embed" "$stage/look.txt" && look cdylib; } || { cat "$stage/look.txt" >&2; exit 1; }
has() { grep -q " $1(" "$stage/native.h"; }
all() { # package needs every one of these, or none
    for name in "$@"; do has "$name" || { echo "$pkg also has to export $name." >&2; exit 2; }; done
}
block=false memory=false tail=false life=false touch=false meters=false doc=false edits=false join=false
editor=false many=false part=false meter_paint=false tick=false own_window=false items=false inst=false
if has orng_inst_open || has orng_inst_process; then
    # An instrument that hears everything, see instrument.blood.
    all orng_inst_describe orng_inst_params orng_inst_text orng_inst_parse orng_inst_plain orng_inst_norm orng_inst_midi orng_inst_tail orng_inst_save orng_inst_load orng_inst_open orng_inst_close orng_inst_reset orng_inst_process
    inst=true memory=true
elif has orng_block || has orng_wants; then
    # It hears more than its own input: these stand in place of orng_process_held.
    all orng_wants orng_block orng_open orng_clear orng_close; memory=true block=true
elif has orng_open; then all orng_clear orng_close orng_process_held; memory=true; else all orng_process_many; fi
if has orng_tail; then tail=true; fi
if has orng_made || has orng_gone; then all orng_made orng_gone; life=true; fi
if has orng_let_go; then all orng_made; touch=true; fi
if has orng_join_sound || has orng_join_window; then all orng_join_sound orng_join_window orng_made orng_gone; join=true; fi
if has orng_meters; then meters=true; fi
# Data of its own beside the controls: all eleven, and memory to keep it in.
docs="orng_doc_begin orng_doc_feed orng_doc_end orng_doc_size orng_doc_read orng_doc_hold orng_doc_drop orng_doc_use orng_doc_made orng_doc_back orng_doc_seal"
for name in $docs; do if has "$name"; then all $docs; $memory || all orng_open; doc=true; fi; done
# A window that edits that data and steps back: all three, and the eleven.
steps="orng_doc_edit orng_doc_rows orng_doc_steps"
for name in $steps; do if has "$name"; then all $steps $docs; edits=true; fi; done
if has orng_window_open || has orng_window_event; then
    all orng_window_open orng_window_close orng_window_size orng_window_event orng_window_paint orng_gesture
    own_window=true
fi
if has orng_window_items || has orng_window_act; then all orng_window_open orng_window_items orng_window_act; items=true; fi
if has orng_gesture; then
    if ! $own_window; then
        all orng_editor_size
        if has orng_paint_many; then all orng_focus; many=true; else all orng_paint; fi
        if has orng_paint_region; then all orng_bounds; part=true; fi
        if has orng_paint_meters; then all orng_meters orng_paint_region; meter_paint=true; fi
        if has orng_tick; then all orng_paint_region; tick=true; fi
    fi
    if test "$bin" = MacOS; then editor=true
    else echo "The window of $pkg needs a Mac so far. Here the host shows its own controls." >&2; fi
fi

# The plug-in, the edge and one small package that joins them are built as one
# program, so there is one Blood runtime in it. Blood takes no links to
# packages, so this is a copy of the workspace.
work="$stage/work"
mkdir "$work"
{ tr '\n' ' ' < workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\(.*\)".*/\1/p' > "$stage/members"
while read -r member; do
    for folder in $member; do # a member may be a pattern such as examples/*
        test -d "$folder" || continue
        # One member may lie inside another. The source may be read-only, this copy is written to.
        mkdir -p "$work/$folder"
        cp -R "$folder/." "$work/$folder/"
        chmod -R u+w "$work/$folder"
    done
done < "$stage/members"
sed 's/members: \[/members: ["orng_wrap", /' workspace.blood > "$work/workspace.blood"
# The version stands once, in the plug-in's own package.blood. A music program
# and the Finder show the same.
own=$(grep -l "^ *name: \"$pkg\"" "$work"/*/package.blood "$work"/*/*/package.blood "$work"/*/*/*/package.blood 2>/dev/null | head -n 1)
version=$(sed -n 's/^ *version: *"\([0-9]*\.[0-9]*\.[0-9]*\)".*/\1/p' "$own" | head -n 1)
if test -z "$version"; then echo "Write the version of $pkg as three numbers, such as 1.0.0, in its package.blood." >&2; exit 2; fi
sed "s/^priv const VERSION: .*/priv const VERSION: [u8] = b\"$version\"/" "$edge/factory.blood" > "$work/$edge/factory.blood"
if test -e package.lock; then cp package.lock "$work/"; chmod u+w "$work/package.lock"; fi
mkdir "$work/orng_wrap"
if test -n "${ORNG_WEB:-}"; then
    if ! $editor || $own_window || test "$bin" != MacOS; then
        echo "A page needs the regular Mac editor as its fallback." >&2; exit 2
    fi
    sed 's/pub const ENABLED: bool = false/pub const ENABLED: bool = true/' pkg/web/adapter.blood >"$work/pkg/web/adapter.blood"
    grep -q '^pub const ENABLED: bool = true$' "$work/pkg/web/adapter.blood" || {
        echo "Could not enable the page editor." >&2; exit 2
    }
fi
stub() { # NAME "PARAMETERS" "-> RESULT { VALUE }"   for what the plug-in leaves out
    has "$1" || printf '@c_fn("%s") pub fn %s(%s) %s\n' "$1" "$1" "$2" "$3" >> "$work/orng_wrap/wrap.blood"
}
# Two plug-ins in one host must not register the same Objective-C class.
build=
if $editor; then build=$(cat "$stage/look.a" "$edge"/*.blood | shasum -a 256 | cut -c1-16); fi
cat > "$work/orng_wrap/wrap.blood" <<WRAP
// Made by bundle.sh. The entry of $pkg and a stand-in for each function it does not have.
namespace orng_wrap
@export("GetPluginFactory") pub fn factory() -> u64 {
    provide { std.Unsafe } { provide { orng.native.Native, orng.native.Plugin, orng.vst3edge.Table } {
        orng.vst3edge.factory(orng.native.Features {
            memory: $memory, tail: $tail, life: $life, touch: $touch, meters: $meters, editor: $editor, many: $many
            part: $part, meter_paint: $meter_paint, tick: $tick, doc: $doc, edits: $edits, join: $join, own_window: $own_window, items: $items, inst: $inst, block: $block, window: c"OrngEditor_${pkg}_$build"
        })
    } }
}
@export("$entry") pub fn enter(_module: u64) -> bool { true }
@export("$leave") pub fn leave() -> bool { true }
WRAP
sound='_a: u64, _b: u64, _c: u64, _d: u64, _e: f64, _f: u64, _g: u64, _h: u64, _i: u64, _j: u64, _k: u64, _l: u64, _m: u64'
stub orng_describe '_out: u64, _n: u64' '-> i32 { 0 }'
stub orng_controls '_out: u64, _n: u64' '-> i32 { 0 }'
stub orng_text '_text: u64, _n: u64, _value: u64, _value_n: u64, _call: i32' '-> i32 { 0 }'
stub orng_packet '_values: u64, _n: u64, _data: u64, _size: u64, _save: i32' '-> i32 { 0 }'
stub orng_inst_describe '_out: u64, _n: u64' '-> i32 { 0 }'
stub orng_inst_params '_out: u64, _n: u64' '-> i32 { 0 }'
stub orng_inst_wants '' '-> u32 { 0 }'
stub orng_inst_text '_control: i32, _value: f64, _text: u64, _n: u64' '-> i32 { 0 }'
stub orng_inst_parse '_control: i32, _text: u64, _n: u64, _value: u64, _value_n: u64' '-> i32 { 0 }'
stub orng_inst_plain '_control: i32, _value: f64' '-> f64 { 0.0 }'
stub orng_inst_norm '_control: i32, _value: f64' '-> f64 { 0.0 }'
stub orng_inst_midi '_channel: i32, _number: i32' '-> i32 { -1 }'
stub orng_inst_tail '_values: u64, _n: u64, _rate: f64' '-> u32 { 0 }'
stub orng_inst_save '_values: u64, _n: u64, _data: u64, _size: u64' '-> i32 { 0 }'
stub orng_inst_load '_values: u64, _n: u64, _data: u64, _size: u64' '-> i32 { 0 }'
stub orng_inst_open '_rate: f64' '-> u64 { 0 }'
stub orng_inst_close '_memory: u64' '-> i32 { 0 }'
stub orng_inst_reset '_memory: u64' '-> i32 { 0 }'
stub orng_inst_process '_memory: u64, _io: u64, _io_n: u64, _messages: u64, _messages_n: u64' '-> i32 { 0 }'
stub orng_inst_actions '_memory: u64, _rows: u64, _rows_n: u64' '-> i32 { 0 }'
stub orng_process_many "$sound" '-> i32 { 0 }'
stub orng_process_held "_memory: u64, $sound" '-> i32 { 0 }'
stub orng_open '_rate: f64' '-> u64 { 0 }'
stub orng_clear '_memory: u64' '{ }'
stub orng_close '_memory: u64' '{ }'
stub orng_tail '_rate: f64' '-> u32 { 0 }'
stub orng_latency '_rate: f64' '-> u32 { 0 }'
stub orng_wants '' '-> u32 { 0 }'
stub orng_block "_memory: u64, $sound, _parts: u64, _parts_n: u64" '-> i32 { 0 }'
stub orng_made '_host: u64, _n: u64' '-> u64 { 0 }'
stub orng_gone '_made: u64' '{ }'
stub orng_join_sound '_made: u64, _memory: u64' '{ }'
stub orng_join_window '_made: u64, _window: u64' '{ }'
stub orng_let_go '_made: u64, _control: u32, _value: f64' '{ }'
stub orng_meters '_memory: u64, _state: u64, _state_n: u64, _to: u64, _to_n: u64' '-> i32 { 0 }'
stub orng_paint_meters '_rgb: u64, _n: u64, _w: u32, _h: u32, _l: u32, _t: u32, _r: u32, _b: u32, _now: u64, _values: u64, _values_n: u64, _focus: i32, _meters: u64, _meters_n: u64' '-> i32 { 0 }'
stub orng_gesture '_dial: u64, _event: i32, _x: i32, _y: i32, _now: f64' '-> u32 { 0 }'
stub orng_editor_size '_size: u64, _n: u64' '-> i32 { 0 }'
stub orng_focus '_event: i32, _x: i32, _y: i32, _now: i32' '-> i32 { -1 }'
stub orng_paint_many '_rgb: u64, _n: u64, _w: u32, _h: u32, _values: u64, _values_n: u64, _focus: i32' '-> i32 { 0 }'
stub orng_bounds '_index: i32, _points: u64, _n: u64' '-> i32 { 0 }'
stub orng_paint_region '_rgb: u64, _n: u64, _w: u32, _h: u32, _l: u32, _t: u32, _r: u32, _b: u32, _now: u64, _values: u64, _values_n: u64, _focus: i32' '-> i32 { 0 }'
stub orng_tick '_now: u64, _points: u64, _n: u64' '-> i32 { 0 }'
stub orng_window_open '_data: u64' '-> u64 { 0 }'
stub orng_window_close '_window: u64' '{ }'
stub orng_window_size '_window: u64, _size: u64, _n: u64' '-> i32 { 0 }'
stub orng_window_event '_window: u64, _event: u64, _values: u64, _values_n: u64, _meters: u64, _meters_n: u64, _reply: u64' '-> i32 { 0 }'
stub orng_window_paint '_window: u64, _rgb: u64, _n: u64, _w: u32, _h: u32, _l: u32, _t: u32, _r: u32, _b: u32, _scale: f64, _now: u64, _values: u64, _values_n: u64, _meters: u64, _meters_n: u64' '-> i32 { 0 }'
stub orng_window_items '_window: u64, _to: u64, _n: u64, _values: u64, _values_n: u64, _meters: u64, _meters_n: u64' '-> i32 { 0 }'
stub orng_window_act '_window: u64, _id: u32, _option: i32, _what: u32, _value: f64, _values: u64, _values_n: u64, _meters: u64, _meters_n: u64, _reply: u64' '-> i32 { 0 }'
stub orng_paint '_rgb: u64, _n: u64, _width: u32, _height: u32, _value: f64' '-> i32 { 0 }'
stub orng_doc_begin '_size: u64' '-> u64 { 0 }'
stub orng_doc_feed '_loader: u64, _data: u64, _n: u64' '-> i32 { 0 }'
stub orng_doc_end '_loader: u64, _keep: i32' '-> u64 { 0 }'
stub orng_doc_size '_doc: u64' '-> u64 { 0 }'
stub orng_doc_read '_doc: u64, _offset: u64, _out: u64, _n: u64' '-> u64 { 0 }'
stub orng_doc_hold '_doc: u64' '-> u64 { 0 }'
stub orng_doc_drop '_doc: u64' '{ }'
stub orng_doc_use '_memory: u64, _doc: u64' '-> u64 { 0 }'
stub orng_doc_made '_memory: u64' '-> u64 { 0 }'
stub orng_doc_back '_memory: u64, _doc: u64' '{ }'
stub orng_doc_seal '_memory: u64' '-> u64 { 0 }'
stub orng_doc_edit '_doc: u64, _rows: u64, _n: u64' '-> u64 { 0 }'
stub orng_doc_rows '_memory: u64, _rows: u64, _n: u64' '{ }'
stub orng_doc_steps '' '-> u32 { 0 }'
link='macos: Link { frameworks: ["AppKit"] }'
if test -n "$blood_check"; then link=; fi # a static library cannot carry it, nor what the plug-in itself links
# What the plug-in may do, such as read files, the joining package has to allow as well.
caps=
while read -r member; do
    for folder in $member; do
        file="$folder/package.blood"
        if test -f "$file" && grep -Eq "^ *(Package *\{)? *name: \"$pkg\"" "$file"; then
            caps=$(tr '\n' ' ' < "$file" | sed -E 's/Dep *\{[^}]*\}//g' | sed -n 's/.*caps: *\[\([^]]*\)\].*/\1/p')
        fi
    done
done < "$stage/members"
cat > "$work/orng_wrap/package.blood" <<WRAP
Package {
    name: "orng_wrap"
    version: "0.1.0"
    caps: [$caps]
    deps: [
        Dep { name: "$pkg", caps: [$caps], allow_ffi: true }, Dep { name: "orng.native", allow_ffi: true }
        Dep { name: "orng.vst3edge", allow_ffi: true }
    ]
    ffi: Ffi {
        symbols: ["orng_*", "GetPluginFactory", "$entry", "$leave"]
        $link
    }
}
WRAP
(cd "$work" && blood pkg lock --offline >/dev/null)
build() { # TARGET-OPTIONS KIND OUTPUT DB
    # shellcheck disable=SC2086
    (cd "$work" && blood build orng_wrap --release $1 $blood_check --emit "$2" --offline --frozen --db "$4" -o "$3")
}

if test "$bin" != MacOS; then
    build "" staticlib "$stage/engine.a" "$stage/db-wrap"
    # Blood 0.0.28 registers a pthread key whose exit callback lives in this
    # image. blood_thread_leave() flushes the caller but does not revoke the
    # key. A host may close the module before any of its scan or audio threads
    # exit. Keep the code mapped until process exit, even after dlclose.
    # Take the atomics from the archive, so nobody has to install a library.
    echo '{ global: GetPluginFactory; ModuleEntry; ModuleExit; local: *; };' > "$stage/exports"
    "${BLOOD_CC:-clang}" $clang_check -shared -Wl,-u,GetPluginFactory -Wl,-u,ModuleEntry -Wl,-u,ModuleExit "$stage/engine.a" \
        -Wl,--exclude-libs,libatomic.a -Wl,-z,defs -Wl,-z,nodelete -Wl,--version-script="$stage/exports" \
        -Wl,--push-state,-Bstatic -latomic -Wl,--pop-state -pthread -ldl -lm -o "$root/$bin/$pkg.so"
    exit
fi
engine="$root/MacOS/$pkg"
if test -n "$blood_check"; then
    # Only for our tests, on this Mac. Clang brings the sanitizer.
    build "" staticlib "$stage/engine.a" "$stage/db-wrap"
    "${BLOOD_CC:-clang}" $clang_check -bundle "$stage/engine.a" -framework AppKit -Wl,-dead_strip -Wl,-exported_symbol,_bundleEntry \
        -Wl,-exported_symbol,_bundleExit -Wl,-exported_symbol,_GetPluginFactory \
        -Wl,-u,_GetPluginFactory -Wl,-u,_bundleEntry -Wl,-u,_bundleExit -o "$engine"
else
    # Blood makes no static library for Intel Macs. So its dynamic library is
    # the plug-in, one for each processor, joined in one file.
    archs=arm64
    if test "$mode" = universal; then archs="arm64 x86_64"; fi
    set --
    for arch in $archs; do
        { build "--target $arch-apple-darwin" cdylib "$stage/$arch.dylib" "$stage/db-$arch" &&
            sh "$edge/target.sh" "$stage/$arch.dylib" "$stage/$arch.13" && touch "$stage/$arch.ok"; } &
        set -- "$@" "$stage/$arch.13"
    done
    wait
    for arch in $archs; do test -e "$stage/$arch.ok" || { echo "The $arch build failed." >&2; exit 1; }; done
    lipo -create "$@" -output "$engine"
    install_name_tool -id "$pkg" "$engine" # not the path it was built in
    for arch in $archs; do
        floor=$(otool -arch "$arch" -l "$engine" | awk '/minos/ {print $2}')
        test "$floor" = "$MACOSX_DEPLOYMENT_TARGET" || {
            echo "$engine ($arch) targets macOS $floor, expected $MACOSX_DEPLOYMENT_TARGET" >&2
            exit 1
        }
    done
fi
cat > "$root/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>$pkg</string>
<key>CFBundleIdentifier</key><string>$bundle_id</string>
<key>CFBundlePackageType</key><string>BNDL</string>
<key>CFBundleName</key><string>$pkg</string>
<key>CFBundleShortVersionString</key><string>$version</string>
<key>CFBundleVersion</key><string>$version</string>
</dict></plist>
PLIST
if test -n "${ORNG_WEB:-}"; then
    sh pkg/web/pack.sh "$ORNG_WEB" "$root" "${pkg}_$build" "$mode"
fi
codesign --force --sign - "$stage/$pkg.vst3"
codesign --verify --all-architectures --strict --verbose=2 "$stage/$pkg.vst3"
