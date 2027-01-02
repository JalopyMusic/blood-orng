#!/bin/sh
# sh report.sh   Build once more and write build/report.md, a report about the kit that is safe to post.
# It copies nothing from the build, the system or your files. Every line is one of the sentences below, with plain
# numbers in it. So no name, address, path, program or line of your code can get in. Nothing is sent and no log is kept.
# Add your own sentence at the top, read it, then post it yourself if you want to:
#   https://github.com/JalopyMusic/blood-orng/issues/new?template=problem.yml
set -eu
cd "$(dirname "$0")"
if test "$#" -ne 0; then echo "Usage: sh report.sh. Your own sentence goes into build/report.md afterwards." >&2; exit 2; fi
mkdir -p build
if said=$(ORNG_TALK=all sh build.sh 2>&1); then ended=yes; else ended=no; fi
nl='
'
has() { case "$nl$said$nl" in *"$1"*) return 0 ;; esac; return 1; }
whole() { has "$nl$1$nl"; }
# A version is digits and dots, at most twelve of them. Anything else is left out.
version() {
    case "$1" in ''|*[!0-9.]*|?????????????*) echo "unknown" ;; *) echo "$1" ;; esac
}
number() { # how often a fixed word begins a line
    printf '%s\n' "$said" | grep -c "^$1" || true
}

case "$(uname -s)" in
    Darwin) system="macOS $(version "$(sw_vers -productVersion 2>/dev/null)")" ;;
    Linux)
        kind=$(sed -n 's/^ID=//p' /etc/os-release 2>/dev/null | tr -d '"')
        case "$kind" in ubuntu|debian|fedora|arch|linuxmint|pop|opensuse-tumbleweed|opensuse-leap|nixos|manjaro) ;; *) kind="another kind" ;; esac
        system="Linux, $kind $(version "$(sed -n 's/^VERSION_ID=//p' /etc/os-release 2>/dev/null | tr -d '"')")"
        if grep -qi microsoft /proc/version 2>/dev/null; then system="$system, inside WSL"; fi ;;
    *) system="another system" ;;
esac
case "$(uname -m)" in arm64|aarch64) chip="ARM, 64 bit" ;; x86_64) chip="Intel or AMD, 64 bit" ;; *) chip="another processor" ;; esac
blood=$(PATH="$PATH:$HOME/blood-0.0.30" blood --version 2>/dev/null | awk 'NR == 1 && $1 == "blood" { print $2 }' || true)
clang=$("${BLOOD_CC:-clang}" -dumpversion 2>/dev/null || true)

{
    echo "**What I wanted and what happened:** (one sentence of your own)"
    echo "**Made with an agent:** (which one, if any)"
    echo
    echo "- System: $system. $chip."
    echo "- Blood: $(version "$blood"). Clang: $(version "$clang")."
    if test "$ended" = yes; then echo "- The build ended well."; else echo "- The build stopped with an error."; fi
    # How far it came
    if has "ok: check"; then echo "- The Blood code was accepted."; fi
    if has "$nl""Reopened at 96 kHz. Controls and saved bytes match."; then echo "- Settings came back in a second process."; fi
    if has "$nl""Built "; then echo "- A bundle was built."; fi
    if has "$nl""Knobs, as a person reads them:"; then echo "- Music was played through it."; fi
    refused=$(number '\[check\] rejected ')
    if test "$refused" -gt 0; then echo "- The Blood compiler refused $refused places."; fi
    for code in untyped_literal type_mismatch service_wiring convention_mismatch; do
        if has "[check] rejected $code:"; then echo "- One reason it gave: $code."; fi
    done
    # Where, but only in files that every project has
    for file in starter/main.blood starter/package.blood check/main.blood check/sound.blood hear/main.blood hear/files.blood hear/tune.blood \
        pkg/vst3/edge/controller.blood pkg/vst3/edge/view.blood pkg/vst3/exporter/bank.blood pkg/vst3/exporter/knob.blood pkg/vst3/exporter/render.blood; do
        for line in $(printf '%s\n' "$said" | grep -oE "(^|[ /])$file:[0-9]{1,5}" | grep -oE '[0-9]+$' | sort -nu | head -5); do
            echo "- It points at $file, line $line."
        done
    done
    # What the kit itself said, word for word from this list
    while IFS= read -r line; do
        if whole "$line"; then echo "- The kit said: $line"; fi
    done <<'END'
Blood 0.0.30 is missing. Run sh get.sh here. It needs no password. Or put its unpacked folder on PATH.
"${BLOOD_CC:-clang}" and lld are missing. Run sh get.sh here. It needs no password.
Use Apple silicon on macOS 15 or later, or Linux on x86_64 or arm64.
Use a local build directory, not a symbolic link.
Missing Mac wait functions. Check allow_ffi on orng.vst3.
The class IDs differ between the starter and check/main.blood.
No editable continuous control was found. Add a knob in starter/main.blood.
The control edits did not reach the controller before saving.
A knob shows one number and tells the host another.
The host could not open the finished plug-in. If no other line above says why, look at CONTROLS in starter/main.blood: 2 to 32 controls, each with an ID of its own and a start inside its range, and one switch with true at the end, as the starter has it. That true means the bypass of the host, not switched on.
The host could not start the processor or controller. Check the instrument or effect kind, its audio and note ports, and orng_open if you use it.
The plug-in refused a value of one of its own controls. Look at CONTROLS and orng_text in starter/main.blood.
The plug-in refused a block of sound. Look first at the function with orng_process in its name in starter/main.blood: a 0 from it refuses the block.
The sound holds something that is no number. Look for a division by zero or a filter that runs away.
The plug-in refused to save its settings or to take them back. Look at orng_packet in starter/main.blood.
The check itself could not use the plug-in as it asked to. That is more likely a fault of the kit than yours: please run sh report.sh.
The saved control values were missing before the first audio block.
The restored controls changed during the first audio block.
Saving again produced different state bytes.
END
    # What it heard, in fixed words
    while IFS='|' read -r mark words; do
        if has "$mark"; then echo "- Listening found: $words"; fi
    done <<'END'
LOOK: at its starting knobs the plug-in changes nothing here.|it changes nothing at its starting knobs
LOOK: turned alone, from one end to the other, nothing changes here with:|a knob does nothing
LOOK: the sound changes with the block length of the host|the sound depends on the block length
LOOK: music goes in and silence comes out.|it makes silence out of music
LOOK: what comes out is more than 60 dB quieter|it is far too quiet
LOOK: music on the left comes out on the right.|left and right are swapped
LOOK: it cuts the loudest peaks off flat|it cuts the loudest peaks off flat
LOOK: it makes a sound of its own when nothing goes in.|it makes a sound of its own in silence
 dB above full level at its starting knobs.|it is too loud at its starting knobs
 dB above full level. That can hurt ears and speakers.|a knob makes it far too loud
 makes silence at both ends.|a knob makes silence at both ends
LOOK: the instrument stays silent when eight notes are played|the instrument stays silent
Listening to the plug-in failed (exit |listening stopped with an error
END
} > build/report.md
echo "Written: build/report.md. Add one sentence of your own at the top and read it with your person. Nothing was sent."
echo "If they want to send it, they paste it here: https://github.com/JalopyMusic/blood-orng/issues/new?template=problem.yml"
