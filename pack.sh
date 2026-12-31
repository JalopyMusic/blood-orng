#!/bin/sh
# Pack the plug-in for another person's Mac, Apple silicon or Intel, macOS 13 or later:
# the VST3, and the Audio Unit for Logic and GarageBand.
#   sh pack.sh                                      for a friend: a zip. macOS will warn them.
#   sh pack.sh --certificate "NAME" --notary PROFILE   for customers: an installer that opens without a warning.
# NAME is what stands after "Developer ID Application: " in your certificate, such as "Jane Doe (AB12CD34EF)".
# PROFILE is the name you gave to: xcrun notarytool store-credentials PROFILE
# Neither is a secret. This script takes no password and no key, and writes none down.
# --vst3-only leaves the Audio Unit out, for a plug-in that sh au.sh refuses.
# ABOUT.txt, if you write one, goes along: what it does, each knob in one line.
# --as-built packs build/ as it is, for example on another Mac that has the certificate.
set -eu
umask 022
cd "$(dirname "$0")"
pkg=dualgain
title="Dual Gain"
bundle_id=music.jalopy.orng.dualgain
certificate='' profile='' build=yes kinds="vst3 component"
stop() { echo "$1" >&2; exit 1; }
usage() { sed -n '4,5p' "$0" | cut -c3- >&2; exit 2; }
while test "$#" -gt 0; do
    case "$1" in
        --certificate|--notary)
            test "$#" -gt 1 || usage
            # A script whose variable is not set gives an empty name. That must not become the zip for a friend.
            test -n "$2" || stop "The name after $1 is empty."
            if test "$1" = --notary; then profile=$2; else certificate=${2#Developer ID Application: }; fi
            shift 2 ;;
        --as-built) build=; shift ;;
        --vst3-only) kinds=vst3; shift ;;
        *) usage ;;
    esac
done
if test "$(uname -s)" != Darwin; then stop "pack.sh packs for Macs, on a Mac. On Windows and Linux send the .vst3 from build/ in a zip."; fi
if test -n "$certificate" && test -z "$profile"; then stop "Give --notary PROFILE too. Without Apple's check a signed plug-in still brings a warning."; fi
if test -z "$certificate" && test -n "$profile"; then stop "Give --certificate \"NAME\" too. Apple checks only what is signed."; fi
version=$(sed -n 's/^ *version: *"\([0-9]*\.[0-9]*\.[0-9]*\)".*/\1/p' starter/package.blood | head -n 1)
test -n "$version" || stop "Write the version as three numbers, such as 1.0.0, in starter/package.blood."
file="$title $version"
out="build/$file.zip"
if test -n "$certificate"; then out="build/$file.pkg"; fi
# Somebody may have that file already. Two different files with one version help nobody.
if test -e "$out"; then stop "$out is there already. Raise the version in starter/package.blood, or move that file away if nobody has it."; fi
if test -n "$certificate"; then
    known=$(security find-identity -v | sed 's/^[^"]*//')
    for kind in Application Installer; do
        case "$known" in *"\"Developer ID $kind: $certificate\""*) ;; *)
            echo "This Mac has no certificate \"Developer ID $kind: $certificate\"." >&2
            echo "You need two, Application and Installer. Xcode makes both: Settings > Accounts > Manage Certificates. It takes a paid membership in the Apple Developer Program." >&2
            exit 1 ;;
        esac
    done
    # Before anything is built or signed.
    if ! asked=$(xcrun notarytool history --keychain-profile "$profile" 2>&1); then
        echo "Apple's notary does not answer for the profile \"$profile\". It said:" >&2
        echo "$asked" >&2
        stop "Mistyped, or not made yet? xcrun notarytool store-credentials \"$profile\" makes it. See SELLING.md."
    fi
fi
if test -n "$build"; then
    sh build.sh --universal
    if test "$kinds" != vst3 && ! sh au.sh --universal; then stop "The Audio Unit is not good. Repair it, or pack the plug-in without it: sh pack.sh --vst3-only"; fi
fi

both_macs() {
    arches=$(lipo -archs "$1")
    case " $arches " in
        *" arm64 "*) ;; *) stop "$1 leaves out Macs with Apple silicon. Run sh pack.sh without --as-built." ;;
    esac
    case " $arches " in
        *" x86_64 "*) ;; *) stop "$1 leaves out Intel Macs. Run sh pack.sh without --as-built." ;;
    esac
}
for kind in $kinds; do
    made="build/$pkg.$kind"
    test -d "$made" || stop "There is no $made. Run sh pack.sh without --as-built."
    if test -e "$made/Contents/Resources/NOT-CHECKED.txt"; then stop "This is a quick build that nobody checked. Run sh pack.sh without --as-built."; fi
    both_macs "$made/Contents/MacOS/$pkg"
    for library in "$made"/Contents/Frameworks/*; do
        if test -f "$library"; then both_macs "$library"; fi
    done
    inside=$(plutil -extract CFBundleShortVersionString raw "$made/Contents/Info.plist")
    test "$inside" = "$version" || stop "$made says version $inside, starter/package.blood says $version. Run sh pack.sh without --as-built."
done

mkdir -p build
work=$(mktemp -d build/pack.XXXXXX)
trap 'if test -d "$work"; then echo "Stopped. $work holds what was made so far. Do not send it. You may delete it." >&2; fi' EXIT
mkdir "$work/root" "$work/send" "$work/parts"
vst3="$work/root/VST3/$title.vst3"
unit="$work/root/Components/$title.component"
ditto "build/$pkg.vst3" "$vst3"
if test "$kinds" != vst3; then ditto "build/$pkg.component" "$unit"; fi
# Such as the address a file was downloaded from.
xattr -cr "$work/root"
# The installer sets these rights on the shared folder for plug-ins too. Too narrow, and nobody can open any plug-in there.
chmod -R u=rwX,go=rX "$work/root"
for_logic="It does not work in Logic or GarageBand."
if test -z "$certificate"; then
    codesign --verify --deep --strict --all-architectures "$vst3"
    mkdir "$work/$file"
    ditto "$vst3" "$work/$file/$title.vst3"
    place="Drag" line=
    if test "$kinds" != vst3; then
        codesign --verify --deep --strict --all-architectures "$unit"
        ditto "$unit" "$work/$file/$title.component"
        for_logic="It has two files: one for Logic and GarageBand, one for other music programs."
        place="For Logic and GarageBand drag \"$title.component\" into the folder Components.
   For other music programs drag"
        line="xattr -dr com.apple.quarantine \"\$HOME/Library/Audio/Plug-Ins/Components/$title.component\"
   "
    fi
    cat > "$work/$file/Read me first.txt" <<TEXT
$title $version, a plug-in for macOS 13 or later. $for_logic

1. Close your music program.
2. In the Finder choose Go > Go to Folder and type ~/Library/Audio/Plug-Ins
3. $place "$title.vst3" into the folder VST3.
   If the folder is missing, create it.
4. Apple has not checked this plug-in, so macOS normally refuses it. Go on only if you know who sent it to you.
   Open the program Terminal, paste the line for the file you took and press Return:
   ${line}xattr -dr com.apple.quarantine "\$HOME/Library/Audio/Plug-Ins/VST3/$title.vst3"
5. Open your music program. If $title is not in the list, let the program scan its plug-ins again.
TEXT
    if test -f ABOUT.txt; then { echo; cat ABOUT.txt; } >> "$work/$file/Read me first.txt"; fi
    ditto -c -k --norsrc --keepParent "$work/$file" "$work/send/$file.zip"
else
    # The signature carries a time from Apple, so it stays good after the certificate has ended.
    echo "Signing. If macOS asks for your keychain's password, that is the certificate."
    sign_code() {
        codesign --force --timestamp --options runtime --sign "Developer ID Application: $certificate" "$1" 2> "$work/sign.txt" ||
            { cat "$work/sign.txt" >&2; exit 1; }
    }
    for bundle in "$work"/root/*/*; do
        for library in "$bundle"/Contents/Frameworks/*; do
            if test -f "$library"; then sign_code "$library"; fi
        done
        sign_code "$bundle"
        codesign --verify --deep --strict --all-architectures "$bundle"
    done
    pkgbuild --analyze --root "$work/root" "$work/parts.plist" >/dev/null
    # Otherwise the installer looks for an older copy anywhere on the disk and replaces that one.
    n=0
    for kind in $kinds; do # as many entries as there are formats
        plutil -replace "$n.BundleIsRelocatable" -bool NO "$work/parts.plist"
        plutil -replace "$n.BundleIsVersionChecked" -bool NO "$work/parts.plist"
        n=$((n + 1))
    done
    pkgbuild --quiet --root "$work/root" --component-plist "$work/parts.plist" --identifier "$bundle_id.pkg" \
        --version "$version" --install-location /Library/Audio/Plug-Ins "$work/named.pkg"
    # pkgbuild writes the login name of whoever packs into its list of files. Packed again without it.
    pkgutil --expand "$work/named.pkg" "$work/open"
    (cd "$work/open" && xar --compression none --distribution -cf ../parts/part.pkg -- *)
    mkdir "$work/words"
    cat > "$work/words/end.txt" <<TEXT
$title is installed. Open your music program.
If it is not in the list, let the program scan its plug-ins again.

To remove it, delete in /Library/Audio/Plug-Ins:
VST3/$title.vst3
TEXT
    if test "$kinds" != vst3; then
        echo "Components/$title.component" >> "$work/words/end.txt"
    else
        { echo; echo "$for_logic"; } >> "$work/words/end.txt"
    fi
    about=
    if test -f ABOUT.txt; then cp ABOUT.txt "$work/words/about.txt"; about='<readme file="about.txt" mime-type="text/plain"/>'; fi
    shown=$(printf '%s' "$title" | sed 's/&/\&amp;/g')
    cat > "$work/plan.xml" <<XML
<?xml version="1.0" encoding="UTF-8"?>
<installer-gui-script minSpecVersion="2">
    <title>$shown $version</title>
    <options customize="never" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <domains enable_localSystem="true"/>
    <volume-check><allowed-os-versions><os-version min="13.0"/></allowed-os-versions></volume-check>
    $about
    <conclusion file="end.txt" mime-type="text/plain"/>
    <choices-outline><line choice="all"/></choices-outline>
    <choice id="all" title="$shown"><pkg-ref id="$bundle_id.pkg"/></choice>
    <pkg-ref id="$bundle_id.pkg" version="$version">part.pkg</pkg-ref>
</installer-gui-script>
XML
    productbuild --quiet --distribution "$work/plan.xml" --package-path "$work/parts" --resources "$work/words" \
        --timestamp --sign "Developer ID Installer: $certificate" "$work/send/$file.pkg"
    pkgutil --check-signature "$work/send/$file.pkg" >/dev/null
    xar --dump-toc="$work/list.xml" -f "$work/send/$file.pkg"
    if grep '<user>' "$work/list.xml" | grep -qv '<user>root</user>'; then stop "The installer would show your login name. Nothing to send was made."; fi
    echo "Apple checks it now. This usually takes some minutes."
    xcrun notarytool submit "$work/send/$file.pkg" --keychain-profile "$profile" --wait --timeout 60m \
        --output-format json > "$work/apple.json" || true
    # On macOS 15 plutil prints its error where the answer belongs, so take only what it calls good.
    from_apple() { if got=$(plutil -extract "$1" raw "$work/apple.json" 2>/dev/null); then echo "$got"; else echo "$2"; fi; }
    said=$(from_apple status "no answer")
    if test "$said" != Accepted; then
        echo "Apple did not accept it: $said. Nothing to send was made." >&2
        id=$(from_apple id "")
        if test -n "$id"; then xcrun notarytool log "$id" --keychain-profile "$profile" >&2 || true; else cat "$work/apple.json" >&2; fi
        exit 1
    fi
    xcrun stapler staple -q "$work/send/$file.pkg"
    xcrun stapler validate -q "$work/send/$file.pkg"
    spctl --assess --type install "$work/send/$file.pkg"
fi
mv -n "$work/send/$(basename "$out")" "$out"
if test -e "$work/send/$(basename "$out")"; then stop "$out appeared while this ran, so it was left alone."; fi
rm -r "$work"
echo
echo "To send: $out"
echo "  SHA-256 $(shasum -a 256 "$out" | cut -c1-64)"
if test -z "$certificate"; then
    echo "  For a friend who trusts you. macOS will refuse it until they take step 4 of \"Read me first.txt\"."
    echo "  Selling it? Then sign it, and the warning is gone: the top of pack.sh says how."
else
    echo "  Signed by $certificate and checked by Apple. It opens with a double click."
fi
echo "  Nobody has installed it on another Mac yet. Try that before you charge money."
