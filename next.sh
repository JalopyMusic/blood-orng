#!/bin/sh
# sh next.sh           Say what was built, how a person hears it, and the best next check.
# sh next.sh --short   The same in a few lines, for the end of build.sh.
# sh next.sh --facts   List what next.sh believes about other programs and nobody has seen for 180 days. A warning only.
#                      With --strict as well, an old line ends with an error. That is for the maintainers' own daily run.
# Looks only whether programs are there. Opens nothing, reads no sign-in, sends nothing.
set -eu
cd "$(dirname "$0")"
days() { # days since 1970 of a date like 2026-12-30
    echo "$1" | awk -F- '{ y=$1; m=$2; d=$3; if (m<=2) { y--; m+=12 } print 365*y+int(y/4)-int(y/100)+int(y/400)+int((153*(m-3)+2)/5)+d-719469 }'
}
today=$(days "$(date +%Y-%m-%d)")
if test "${1:-}" = --facts; then
    old=0
    bad=0
    while IFS='|' read -r kind name where use seen; do
        case "$kind" in ''|'#'*) continue ;; esac
        date=${seen%% *}
        case "$date" in [0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]) ;; *) echo "No date: $name"; bad=1; continue ;; esac
        if test $((today - $(days "$date"))) -gt 180; then echo "Look again: $name, last seen $date"; old=1; fi
    done < facts.txt
    if test "$old" = 1 && test "${2:-}" = --strict; then bad=1; fi
    exit "$bad"
fi
bundle="build/$(sed -n 's/^pkg=//p' build.sh).vst3"
if ! test -d "$bundle"; then echo "Nothing is built yet. Run sh build.sh first." >&2; exit 2; fi
name=$(basename "$bundle" .vst3)
if ! test -f build/hear/2-after.wav && ! test -f build/hear/sound.wav && ! test -f build/hear/notes.txt; then
    echo "Nobody has listened to this build, or listening found something broken. Run sh hear.sh first. Until it ends well, do not hand it on." >&2
    exit 2
fi
case "$(uname -s)" in
    Darwin) here=mac; system="Mac"; folder=Library/Audio/Plug-Ins/VST3 ;;
    *) here=linux; system="Linux computer"; folder=.vst3 ;;
esac
found() { # FIELD KIND...  the name or use of everything on this computer, one per line
    field=$1; shift
    while IFS='|' read -r kind who where use seen; do
        for want in "$@"; do
            test "$kind" = "$want" || continue
            rest=$where
            while test -n "$rest"; do
                place=${rest%%;*}
                case "$rest" in *\;*) rest=${rest#*;} ;; *) rest= ;; esac
                case "$place" in
                    "~/"*) place="$HOME/${place#\~/}" ;;
                    /*) ;;
                    *) place=$(command -v "$place" || true) ;;
                esac
                test -n "$place" || continue
                # A name may hold a star, for the edition of a program.
                dir=${place%/*}; leaf=${place##*/}
                if find "$dir/" -maxdepth 1 -name "$leaf" 2>/dev/null | grep -q .; then
                    if test "$field" = all; then echo "$who|$use"; else echo "$who"; fi
                    break
                fi
            done
        done
    done < facts.txt
}
daws=$(found all "daw-$here")
vst=$(echo "$daws" | sed -n 's/|vst3$//p' | head -3)
au=$(echo "$daws" | sed -n 's/|au$//p' | head -3)
screen=$(found name "screen-$here" screen-any)
agents=$(found name agent-any)
line() { echo "$1" | awk 'NF { s = s (s ? ", " : "") $0 } END { print s }'; }

wsl=
if grep -qi microsoft /proc/version 2>/dev/null; then wsl=yes; fi
first=$(echo "$vst" | head -1)
helper=$(echo "$screen" | head -1)
sounds=
if test -f build/hear/2-after.wav; then sounds="build/hear/1-before.wav and 2-after.wav"; fi
if test -f build/hear/sound.wav; then sounds="build/hear/sound.wav"; fi
if test -f build/hear/notes.txt; then sounds="nothing, it only sends notes. They are in build/hear/notes.txt"; fi

if test "${1:-}" = --short; then
    echo
    if test -f build/hear/picture.png; then echo "To hear: $sounds. To see: build/hear/picture.png, the music before and after."
    else echo "To hear: $sounds."; fi
    if test -n "$wsl"; then echo "This was built inside WSL. It is a LINUX plug-in, and no Windows music program can load it. For Windows, build in Windows itself: WINDOWS.md in the ORNG repository says how."; fi
    echo "No music program has loaded this build. sh next.sh says which ones are here and how it gets there. AGENTS.md says how to finish."
    exit
fi

echo
echo "What is here now, in this folder:"
echo "  Plug-in: $bundle ($system, VST3). This build has not been in a music program."
if test -n "$sounds"; then echo "  To hear without a music program: $sounds"; fi
if test -f build/hear/2-after.wav; then echo "    With a recording of theirs: sh hear.sh FILE"; fi
if test -f build/hear/picture.png; then
    echo "  To see: build/hear/picture.png. Top: the music before. Middle: after. Bottom: louder (up) or quieter (down), 6 dB per line."
fi
if test -n "$wsl"; then
    echo "  This was built inside WSL. It is a LINUX plug-in, and no Windows music program can load it. For Windows, build in Windows itself: WINDOWS.md in the ORNG repository says how."
elif test -n "$vst"; then
    echo "  Music programs found here, not opened: $(line "$vst"). They load VST3. To put it there, with the program closed:"
    echo "    mkdir -p \"\$HOME/$folder\" && cp -R \"$bundle\" \"\$HOME/$folder/\""
    echo "    Ask your person before you do that."
    case "$vst" in *REAPER*) echo "    If REAPER does not list it after a restart: Preferences > Plug-ins > VST > Re-scan > Re-scan VST paths for new/modified plug-ins. Still missing: Clear cache and re-scan, in the same menu." ;; esac
else
    echo "  No music program that loads VST3 was found in the usual places."
fi
if test -n "$au"; then echo "  Found, and they take Audio Units, not VST3: $(line "$au"). sh au.sh builds one, build/$name.component. It has not been tried in Logic Pro or GarageBand yet."; fi
if test -n "$helper" && test -n "$vst" && test -z "$wsl"; then echo "  Found, and may be able to try it in $first the way a musician would: $helper."; fi
if test "$(echo "$agents" | awk 'NF' | wc -l)" -gt 1; then echo "  Found, and may be able to review the sound code with fresh eyes: $(line "$agents")."; fi
if test -f build/hear/picture.png; then
    echo "AGENTS.md says how to finish: look at the picture, then tell your person and ask them."
else
    echo "AGENTS.md says how to finish: tell your person, give them the sound and ask them."
fi
