#!/bin/sh
# sh tests/clap/run.sh /absolute/new/folder
# Dual Gain, Glint and Stairwell as CLAP plug-ins, called through CLAP's own
# records with the VST3 of each beside it: every sample, saved bytes in both
# directions, the frame a change lands on, damaged songs, odd blocks, two copies,
# notes, two threads. Then the same under the address and thread sanitizers,
# with faults planted on purpose that each have to be caught, and through
# clap-validator if it is installed. The tape recorder of tests/doc shows that a
# plug-in's own data is saved and loaded as in the VST3. Apple silicon or Linux. No window, no audio
# device, nothing installed.
set -eu
if test "$#" -ne 1; then
    echo "Usage: sh tests/clap/run.sh /absolute/new/folder" >&2
    exit 2
fi
out=$1
case "$out" in /*) ;; *) echo "Give an absolute path." >&2; exit 2 ;; esac
cd "$(dirname "$0")/../.."
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) mac=true vst3_bin=MacOS ;;
    Linux-x86_64) mac=false vst3_bin=x86_64-linux ;;
    Linux-aarch64) mac=false vst3_bin=aarch64-linux ;;
    *) echo "Use Apple silicon on macOS 15 or later, or Linux on x86_64 or arm64." >&2; exit 2 ;;
esac
mkdir "$out"
export BLOOD_TOOLCHAIN=local BLOOD_TOOLCHAIN_AUTO=0 RAYON_NUM_THREADS=4
tests=tests/clap
edge=pkg/clap/edge
flags="-std=c11 -g -Wall -Wextra -Werror -Itests -Itests/au"
if $mac; then
    export MACOSX_DEPLOYMENT_TARGET=15.0
    libs=
    linked() { printf '%s' "-Wl,-force_load,$1 -framework AppKit"; } # the whole archive, the window code of orng.native too
else
    flags="$flags -D_GNU_SOURCE"
    libs="-ldl -lm -pthread -rdynamic" # a test plug-in finds the host's counter by name
    # Only its counters: with every name exported the VST3 beside it would find the functions of this plug-in.
    linked() { printf '%s' "-Wl,--whole-archive $1 -Wl,--no-whole-archive -Wl,--export-dynamic-symbol=probe_* -latomic -ldl -lm -pthread"; }
fi
asan=detect_leaks=0:abort_on_error=0 # a finding ends the run with an exit code, not with an abort
status=0
say() { printf '%s\n' "$*"; }
# What the test host has to say about each planted fault. Another red line does not count.
sentence() { # fault number, check
    case $1/$2 in
        1/*) echo "mixed block sizes: left differs from the VST3" ;;
        2/* | 5/*) echo "control 1*[0-9]* shows .* at once" ;;
        3/*) echo "hostile song accepted: one flipped bit" ;;
        4/*) echo "parameter 702 at 0 shows" ;;
        6/*) echo "after reset the plug-in does not sound like a fresh one" ;;
        7/*) echo "changes in one block the knob shows" ;;
        8/*) echo "a note released at frame 200 does not sound" ;;
        9/*) echo "a stopped plug-in does not hear a change" ;;
        10/*) echo "right differs from the VST3" ;;
        12/*) echo "the number left open: not the sound of a plain release" ;;
        13/*) echo "two releases for every key and a new note in one block" ;;
        14/*) echo "does not answer 1 (go on)" ;;
        15/* | 17/*) echo "after a take the CLAP plug-in saves" ;;
        16/*) echo "the loaded tape does not play" ;;
        18/random-songs) echo "after step .* the song has .* or other ones" ;;
        18/*) echo "a damaged song was taken: one byte of the data changed" ;;
        19/*) echo "had the controls of one song and the tape of another" ;;
        21/*) echo "a number too small to hear gives" ;;
        22/*) echo "the host's thread counted with" ;;
        23/*) echo "the first was destroyed: 0 ends" ;;
        24/*) echo "one new plug-in, and it was told 2 times" ;;
        25/* | 27/*) echo "a take was made and the plug-in asked the host for no turn" ;;
        26/* | 33/*) echo "after a take and the turn on the main thread the project is marked 0 times" ;;
        28/*) echo "the sound stopped with a take the host had not heard of" ;;
        29/*) echo "blocks and a knob with no take" ;;
        30/*) echo "parameter 100 at 0.875 shows" ;;
        31/* | 32/*) echo "a sound was offered a document before orng_join_sound" ;;
        34/*) echo "a song loaded over a take marked the project" ;;
        40/*) echo "are not the input 0 samples late" ;;
        41/*) echo "are not the input 153 samples late" ;;
        42/*) echo "switched off, .* are not the input 152 samples late" ;;
        43/*) echo "after a reset .* samples of old sound" ;;
        44/*) echo "something old is heard" ;;
        45/*) echo "it does not hear the second input" ;;
        46/*) echo "or no possible level, gets in" ;;
        47/*) echo "no song, and number 0 says" ;;
        48/*) echo "the beat is wrong at" ;;
        49/*) echo "the first block after a stop has" ;;
        50/*) echo "20 ends in, 0 out" ;;
        51/*) echo "is not where it was played" ;;
        52/latency) echo "after a stop alone .* samples of old sound" ;;
        52/*) echo "a stop alone leaves" ;;
        53/*) echo "a broken list" ;;
        54/*) echo "after a refused block, in block .*, it does not sound like a fresh one" ;;
        *) echo "no sentence for fault $1" ;;
    esac
}
# A planted fault is caught when the host ends with its own verdict, 1, and says that sentence. A host
# that fell over, or could not begin, has said nothing about the fault.
planted() { # fault number, check, what was broken, log, then the host and its arguments
    p_fault=$1 p_check=$2 p_what=$3 p_log=$4; shift 4
    p_code=0
    "$@" >"$p_log" 2>&1 || p_code=$?
    case $p_code in
        0) say "FAIL not noticed: $p_what (fault $p_fault, check $p_check)"; status=1 ;;
        1)
            if grep -q "FAIL.*$(sentence "$p_fault" "$p_check")" "$p_log"; then say "caught by $p_check: $p_what"
            else say "FAIL not noticed for its own reason: $p_what (fault $p_fault, check $p_check), see $p_log"; status=1; fi ;;
        *) say "FAIL the test host ended with $p_code and no verdict: $p_what (fault $p_fault, check $p_check), see $p_log"; status=1 ;;
    esac
}
clap_of() { if $mac; then printf '%s' "$1/$2.clap/Contents/MacOS/$2"; else printf '%s' "$1/$2.clap"; fi; }
vst3_of() { if $mac; then printf '%s' "$1/$2.vst3/Contents/MacOS/$2"; else printf '%s' "$1/$2.vst3/Contents/$vst3_bin/$2.so"; fi; }

# A clang without its sanitizer libraries cannot link the sanitizer runs.
printf 'int main(void) { return 0; }\n' >"$out/probe.c"
can() { clang "-fsanitize=$1" "$out/probe.c" -o "$out/probe-$1" >/dev/null 2>&1; }
export ORNG_CLAP_WORKSPACE="$out/workspace" # one copy of the workspace for every build below
# shellcheck disable=SC2086
clang $flags -O1 "$tests/host.c" tests/au/vst3.c $libs -o "$out/host"
for pkg in dualgain glint stairwell; do
    say "== $pkg"
    id="music.jalopy.orng.$pkg"
    sh "$edge/plugin.sh" "$pkg" "$id" "$out/$pkg-clap" >"$out/$pkg-clap.log" 2>&1 || { cat "$out/$pkg-clap.log"; exit 1; }
    sh pkg/vst3/edge/bundle.sh "$pkg" "$id" "$out/$pkg-vst3" >"$out/$pkg-vst3.log" 2>&1 || { cat "$out/$pkg-vst3.log"; exit 1; }
    clap=$(clap_of "$out/$pkg-clap" "$pkg")
    vst3=$(vst3_of "$out/$pkg-vst3" "$pkg")

    say "-- the built plug-in, as a host loads it"
    "$out/host" "$clap" "$vst3" "$id" >"$out/$pkg-plain.log" 2>&1 || status=1
    grep -v '^PASS' "$out/$pkg-plain.log"

    say "-- clap-validator"
    if command -v clap-validator >/dev/null; then
        if clap-validator validate "$out/$pkg-clap/$pkg.clap" >"$out/$pkg-validator.log" 2>&1; then
            say "$(clap-validator --version): $(tail -n 1 "$out/$pkg-validator.log" | sed "s/$(printf '\033')\[[0-9;]*m//g")"
        else
            say "FAIL clap-validator, see $out/$pkg-validator.log"; status=1
        fi
    else
        say "not run: clap-validator is not installed (github.com/free-audio/clap-validator)."
    fi

    # The sanitizer runs link the plug-in into the test host: Blood builds it with
    # its own sanitizer, clang builds the host and entry.c with the same one.
    say "-- address sanitizer"
    if can address; then
        ORNG_CLAP_SANITIZE=asan sh "$edge/plugin.sh" "$pkg" "$id" "$out/$pkg-asan-unit" >"$out/$pkg-asan-unit.log" 2>&1 || { cat "$out/$pkg-asan-unit.log"; exit 1; }
        # shellcheck disable=SC2086,SC2046
        clang $flags -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -DLINKED "$tests/host.c" "$edge/entry.c" tests/au/vst3.c \
            $(linked "$out/$pkg-asan-unit/unit.a") -o "$out/$pkg-asan"
        if ASAN_OPTIONS=$asan "$out/$pkg-asan" linked "$vst3" "$id" >"$out/$pkg-asan.log" 2>&1; then
            say "clean: $(tail -n 1 "$out/$pkg-asan.log")"
        else
            say "FAIL under the address sanitizer, see $out/$pkg-asan.log"; tail -n 5 "$out/$pkg-asan.log"; status=1
        fi
    else
        say "not run: this clang has no address sanitizer library."
    fi
    say "-- thread sanitizer"
    if can thread; then
        ORNG_CLAP_SANITIZE=tsan sh "$edge/plugin.sh" "$pkg" "$id" "$out/$pkg-tsan-unit" >"$out/$pkg-tsan-unit.log" 2>&1 || { cat "$out/$pkg-tsan-unit.log"; exit 1; }
        # shellcheck disable=SC2086,SC2046
        clang $flags -O1 -fsanitize=thread -DLINKED "$tests/host.c" "$edge/entry.c" tests/au/vst3.c tests/au/atomics.c \
            $(linked "$out/$pkg-tsan-unit/unit.a") -o "$out/$pkg-tsan"
        if "$out/$pkg-tsan" linked "$vst3" "$id" >"$out/$pkg-tsan.log" 2>&1 && ! grep -q 'ThreadSanitizer' "$out/$pkg-tsan.log"; then
            say "clean: $(tail -n 1 "$out/$pkg-tsan.log")"
        else
            say "FAIL under the thread sanitizer, see $out/$pkg-tsan.log"; grep -m3 -A6 'WARNING: ThreadSanitizer' "$out/$pkg-tsan.log" || tail -n 5 "$out/$pkg-tsan.log"; status=1
        fi
        # The thread sanitizer has to see a race that is planted: the main thread
        # reading the controls that the audio thread writes.
        ORNG_FAULT=11 ORNG_CLAP_SANITIZE=tsan sh "$edge/plugin.sh" "$pkg" "$id" "$out/$pkg-race-unit" >"$out/$pkg-race-unit.log" 2>&1 || { cat "$out/$pkg-race-unit.log"; exit 1; }
        # shellcheck disable=SC2086,SC2046
        clang $flags -O1 -fsanitize=thread -DLINKED "$tests/host.c" "$edge/entry.c" tests/au/vst3.c tests/au/atomics.c \
            $(linked "$out/$pkg-race-unit/unit.a") -o "$out/$pkg-race"
        "$out/$pkg-race" linked "$vst3" "$id" threads >"$out/$pkg-race.log" 2>&1 || true
        if grep -q 'ThreadSanitizer: data race' "$out/$pkg-race.log"; then
            say "caught by the thread sanitizer: the main thread reads the controls while the audio thread writes them"
        else
            say "FAIL not noticed by the thread sanitizer: a planted race (fault 11)"; status=1
        fi
    else
        say "not run: this clang has no thread sanitizer library."
    fi

    say "-- planted faults: each has to make its own check fail"
    # fault number, the check that has to notice, the plug-in that shows it, what was broken
    while IFS='|' read -r fault check where what; do
        case " $where " in *" any "*|*" $pkg "*) ;; *) continue ;; esac
        ORNG_FAULT="$fault" sh "$edge/plugin.sh" "$pkg" "$id" "$out/$pkg-fault$fault" >"$out/$pkg-fault$fault.build" 2>&1 || { cat "$out/$pkg-fault$fault.build"; exit 1; }
        planted "$fault" "$check" "$what" "$out/$pkg-fault$fault.log" "$out/host" "$(clap_of "$out/$pkg-fault$fault" "$pkg")" "$vst3" "$id" "$check"
    done <<FAULTS
1|sound|any|every change lands at the start of its block
2|state|any|a loaded song forgets the first control
3|hostile-state|any|a damaged song is taken as it stands
5|state|any|a loaded song shows only after the next block
6|reset|stairwell|a reset leaves the sound's memory as it was
7|blocks|any|a change that found no room in a block is forgotten
8|notes|glint|the release of a note is lost
54|refused|glint|a refused block leaves what the plug-in holds
12|note-numbers|glint|a release carries the host's words, not the numbers the note began with
13|note-room|glint|a release for every key takes a place in the block for each key there is
9|parameters|any|a stopped plug-in hears no change
30|parameters|dualgain|a knob shows its number without what stands after the point
10|sound|dualgain stairwell|the left side comes out on both sides
21|tiny-numbers|dualgain|numbers too small to hear stay as they are
22|tiny-numbers|glint|the host's thread does not get its own way of counting back
FAULTS
done

say "== knobs in their own units: the plug-in of tests/life, with dB in third place and Hz in fourth"
# It is no member of the workspace, so it gets a copy of the kit beside it, as in tests/life/run.sh.
mkdir "$out/kit"
{ tr '\n' ' ' <workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\([^"*/]*\).*/\1/p' | sort -u >"$out/kit-folders"
while read -r folder; do cp -R "$folder" "$out/kit/"; done <"$out/kit-folders"
cp LICENSE STEINBERG-LICENSE.txt "$out/kit/"
cp -R tests/life/teller "$tests/drone" tests/doc/tape tests/late/latecomer tests/side/listener tests/song/songteller tests/notes/sender "$out/kit/"
sed 's/members: \[/members: ["teller", "drone", "tape", "latecomer", "listener", "songteller", "sender", /' workspace.blood >"$out/kit/workspace.blood"
(cd "$out/kit" && blood pkg lock --offline >/dev/null)
export ORNG_CLAP_WORKSPACE="$out/kit-workspace"
teller() { # fault number, new folder
    (cd "$out/kit" && ORNG_FAULT="$1" sh pkg/clap/edge/plugin.sh teller org.example.teller "$2") >"$2.log" 2>&1 || { cat "$2.log"; exit 1; }
}
teller 0 "$out/teller-clap"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh teller org.example.teller "$out/teller-vst3") >"$out/teller-vst3.log" 2>&1 || { cat "$out/teller-vst3.log"; exit 1; }
vst3=$(vst3_of "$out/teller-vst3" teller)
"$out/host" "$(clap_of "$out/teller-clap" teller)" "$vst3" org.example.teller >"$out/teller-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/teller-plain.log"
# It also asks when a plug-in begins and ends. Asked for by name, the check fails if it was never told.
"$out/host" "$(clap_of "$out/teller-clap" teller)" "$vst3" org.example.teller life >"$out/teller-life.log" 2>&1 || status=1
grep -v '^PASS' "$out/teller-life.log"
teller 23 "$out/teller-fault23"
planted 23 life "a plug-in that is destroyed is never told" "$out/teller-fault23.log" "$out/host" "$(clap_of "$out/teller-fault23" teller)" "$vst3" org.example.teller life
teller 24 "$out/teller-fault24"
planted 24 life "it is told of a new plug-in with every rate, and of no end between" "$out/teller-fault24.log" "$out/host" "$(clap_of "$out/teller-fault24" teller)" "$vst3" org.example.teller life
teller 4 "$out/teller-fault4"
planted 4 parameters "every knob is asked about as if it were the first in the list" "$out/teller-fault4.log" "$out/host" "$(clap_of "$out/teller-fault4" teller)" "$vst3" org.example.teller parameters

say "== an instrument that names a tail: the plug-in of tests/clap/drone"
drone() { # fault number, new folder
    (cd "$out/kit" && ORNG_FAULT="$1" sh pkg/clap/edge/plugin.sh drone org.example.drone "$2") >"$2.log" 2>&1 || { cat "$2.log"; exit 1; }
}
drone 0 "$out/drone-clap"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh drone org.example.drone "$out/drone-vst3") >"$out/drone-vst3.log" 2>&1 || { cat "$out/drone-vst3.log"; exit 1; }
vst3=$(vst3_of "$out/drone-vst3" drone)
"$out/host" "$(clap_of "$out/drone-clap" drone)" "$vst3" org.example.drone >"$out/drone-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/drone-plain.log"
drone 14 "$out/drone-fault14"
planted 14 tail "under a held key the host is told that the tail decides" "$out/drone-fault14.log" "$out/host" "$(clap_of "$out/drone-fault14" drone)" "$vst3" org.example.drone tail

say "== a sound that comes out late: the plug-in of tests/late"
late() { # fault number, new folder
    (cd "$out/kit" && ORNG_FAULT="$1" sh pkg/clap/edge/plugin.sh latecomer org.example.latecomer "$2") >"$2.log" 2>&1 || { cat "$2.log"; exit 1; }
}
late 0 "$out/late-clap"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh latecomer org.example.latecomer "$out/late-vst3") >"$out/late-vst3.log" 2>&1 || { cat "$out/late-vst3.log"; exit 1; }
vst3=$(vst3_of "$out/late-vst3" latecomer)
"$out/host" "$(clap_of "$out/late-clap" latecomer)" "$vst3" org.example.latecomer >"$out/late-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/late-plain.log"
grep -q '48000 Hz: 156 samples late' "$out/late-plain.log" || { say "FAIL the latecomer does not tell 156 samples at 48 kHz"; status=1; }
# The same with a tenth of a second.
cp "$out/kit/latecomer/main.blood" "$out/latecomer.blood"
for folder in "$out/kit" "$out/kit-workspace"; do sed 's/rate\*0.001/rate*0.1/' "$out/latecomer.blood" >"$folder/latecomer/main.blood"; done
late 0 "$out/long-clap"
"$out/host" "$(clap_of "$out/long-clap" latecomer)" "$vst3" org.example.latecomer latency >"$out/long-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/long-plain.log"
grep -q '48000 Hz: 4908 samples late' "$out/long-plain.log" || { say "FAIL the long one does not tell 4908 samples at 48 kHz"; status=1; }
for folder in "$out/kit" "$out/kit-workspace"; do cp "$out/latecomer.blood" "$folder/latecomer/main.blood"; done
late 40 "$out/late-fault40"
planted 40 latency "a late plug-in tells 0" "$out/late-fault40.log" "$out/host" "$(clap_of "$out/late-fault40" latecomer)" "$vst3" org.example.latecomer latency
late 41 "$out/late-fault41"
planted 41 latency "it tells one sample too many" "$out/late-fault41.log" "$out/host" "$(clap_of "$out/late-fault41" latecomer)" "$vst3" org.example.latecomer latency
late 42 "$out/late-fault42"
planted 42 latency "switched off it is not late" "$out/late-fault42.log" "$out/host" "$(clap_of "$out/late-fault42" latecomer)" "$vst3" org.example.latecomer latency
late 52 "$out/late-fault52"
planted 52 latency "a stop without a reset leaves old sound waiting" "$out/late-fault52.log" "$out/host" "$(clap_of "$out/late-fault52" latecomer)" "$vst3" org.example.latecomer latency
late 43 "$out/late-fault43"
planted 43 latency "a reset leaves old sound waiting" "$out/late-fault43.log" "$out/host" "$(clap_of "$out/late-fault43" latecomer)" "$vst3" org.example.latecomer latency

say "== a second input: the plug-in of tests/side"
side() { # fault number, new folder
    (cd "$out/kit" && ORNG_FAULT="$1" sh pkg/clap/edge/plugin.sh listener org.example.listener "$2") >"$2.log" 2>&1 || { cat "$2.log"; exit 1; }
}
side 0 "$out/side-clap"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh listener org.example.listener "$out/side-vst3") >"$out/side-vst3.log" 2>&1 || { cat "$out/side-vst3.log"; exit 1; }
vst3=$(vst3_of "$out/side-vst3" listener)
"$out/host" "$(clap_of "$out/side-clap" listener)" "$vst3" org.example.listener >"$out/side-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/side-plain.log"
for line in "44:what was heard last stays when nothing is sent" "45:both channels land on the left" "46:what is no number gets in"; do
    fault=${line%%:*}
    side "$fault" "$out/side-fault$fault"
    planted "$fault" side "${line#*:}" "$out/side-fault$fault.log" "$out/host" "$(clap_of "$out/side-fault$fault" listener)" "$vst3" org.example.listener side
done

say "== the song: the plug-in of tests/song"
song() { # fault number, new folder
    (cd "$out/kit" && ORNG_FAULT="$1" sh pkg/clap/edge/plugin.sh songteller org.example.songteller "$2") >"$2.log" 2>&1 || { cat "$2.log"; exit 1; }
}
song 0 "$out/song-clap"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh songteller org.example.songteller "$out/song-vst3") >"$out/song-vst3.log" 2>&1 || { cat "$out/song-vst3.log"; exit 1; }
vst3=$(vst3_of "$out/song-vst3" songteller)
"$out/host" "$(clap_of "$out/song-clap" songteller)" "$vst3" org.example.songteller >"$out/song-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/song-plain.log"
for line in "47:the song that was told last stays when none is told" "48:one beat is taken for two"; do
    fault=${line%%:*}
    song "$fault" "$out/song-fault$fault"
    planted "$fault" song "${line#*:}" "$out/song-fault$fault.log" "$out/host" "$(clap_of "$out/song-fault$fault" songteller)" "$vst3" org.example.songteller song
done

say "== notes going out: the plug-in of tests/notes"
sender() { # fault number, new folder
    (cd "$out/kit" && ORNG_FAULT="$1" sh pkg/clap/edge/plugin.sh sender org.example.sender "$2") >"$2.log" 2>&1 || { cat "$2.log"; exit 1; }
}
sender 0 "$out/sender-clap"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh sender org.example.sender "$out/sender-vst3") >"$out/sender-vst3.log" 2>&1 || { cat "$out/sender-vst3.log"; exit 1; }
vst3=$(vst3_of "$out/sender-vst3" sender)
"$out/host" "$(clap_of "$out/sender-clap" sender)" "$vst3" org.example.sender notes-out >"$out/sender-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/sender-plain.log"
for line in "49:what was on at a stop never ends" "50:the ends are lost" "51:every note at the start of its block" "52:a stop without a reset leaves notes on" \
    "53:a list that breaks a rule is taken"; do
    fault=${line%%:*}
    sender "$fault" "$out/sender-fault$fault"
    planted "$fault" notes-out "${line#*:}" "$out/sender-fault$fault.log" "$out/host" "$(clap_of "$out/sender-fault$fault" sender)" "$vst3" org.example.sender notes-out
done

say "== data of its own: the tape recorder of tests/doc, in the song of a CLAP plug-in and of a VST3"
tape() { # fault number, sanitizer, new folder
    (cd "$out/kit" && ORNG_FAULT="$1" ORNG_CLAP_SANITIZE="$2" sh pkg/clap/edge/plugin.sh tape org.example.tape "$3") >"$3.log" 2>&1 || { cat "$3.log"; exit 1; }
}
tape 0 "" "$out/tape-clap"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh tape org.example.tape "$out/tape-vst3") >"$out/tape-vst3.log" 2>&1 || { cat "$out/tape-vst3.log"; exit 1; }
vst3=$(vst3_of "$out/tape-vst3" tape)
"$out/host" "$(clap_of "$out/tape-clap" tape)" "$vst3" org.example.tape >"$out/tape-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/tape-plain.log"
"$out/host" "$(clap_of "$out/tape-clap" tape)" "$vst3" org.example.tape saved-data >"$out/tape-data.log" 2>&1 || status=1
grep -v '^PASS' "$out/tape-data.log"
# A take marks the host's project: asked for on the audio thread, told on the main one.
"$out/host" "$(clap_of "$out/tape-clap" tape)" "$vst3" org.example.tape told >"$out/tape-told.log" 2>&1 || status=1
grep -v '^PASS' "$out/tape-told.log"
"$out/host" "$(clap_of "$out/tape-clap" tape)" "$vst3" org.example.tape random-songs >"$out/tape-random.log" 2>&1 || status=1
grep -v '^PASS' "$out/tape-random.log"
if can address; then
    tape 0 asan "$out/tape-asan-unit"
    # shellcheck disable=SC2086,SC2046
    clang $flags -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -DLINKED "$tests/host.c" "$edge/entry.c" tests/au/vst3.c \
        $(linked "$out/tape-asan-unit/unit.a") -o "$out/tape-asan"
    if ASAN_OPTIONS=$asan "$out/tape-asan" linked "$vst3" org.example.tape saved-data >"$out/tape-asan.log" 2>&1; then
        say "address sanitizer clean: $(tail -n 1 "$out/tape-asan.log")"
    else
        say "FAIL under the address sanitizer, see $out/tape-asan.log"; tail -n 5 "$out/tape-asan.log"; status=1
    fi
    if ASAN_OPTIONS=$asan "$out/tape-asan" linked "$vst3" org.example.tape told >"$out/tape-asan-told.log" 2>&1; then
        say "address sanitizer clean, a take told: $(tail -n 1 "$out/tape-asan-told.log")"
    else
        say "FAIL under the address sanitizer, see $out/tape-asan-told.log"; tail -n 5 "$out/tape-asan-told.log"; status=1
    fi
    if ASAN_OPTIONS=$asan "$out/tape-asan" linked "$vst3" org.example.tape random-songs >"$out/tape-asan-random.log" 2>&1; then
        say "address sanitizer clean, random songs: $(tail -n 1 "$out/tape-asan-random.log")"
    else
        say "FAIL under the address sanitizer, see $out/tape-asan-random.log"; tail -n 5 "$out/tape-asan-random.log"; status=1
    fi
else
    say "not run: this clang has no address sanitizer library."
fi
if can thread; then
    tape 0 tsan "$out/tape-tsan-unit"
    # shellcheck disable=SC2086,SC2046
    clang $flags -O1 -fsanitize=thread -DLINKED "$tests/host.c" "$edge/entry.c" tests/au/vst3.c tests/au/atomics.c \
        $(linked "$out/tape-tsan-unit/unit.a") -o "$out/tape-tsan"
    if "$out/tape-tsan" linked "$vst3" org.example.tape saved-data >"$out/tape-tsan.log" 2>&1 && ! grep -q 'ThreadSanitizer' "$out/tape-tsan.log"; then
        say "thread sanitizer clean: $(tail -n 1 "$out/tape-tsan.log")"
    else
        say "FAIL under the thread sanitizer, see $out/tape-tsan.log"; grep -m3 -A6 'WARNING: ThreadSanitizer' "$out/tape-tsan.log" || tail -n 5 "$out/tape-tsan.log"; status=1
    fi
    if "$out/tape-tsan" linked "$vst3" org.example.tape told >"$out/tape-tsan-told.log" 2>&1 && ! grep -q 'ThreadSanitizer' "$out/tape-tsan-told.log"; then
        say "thread sanitizer clean, a take told: $(tail -n 1 "$out/tape-tsan-told.log")"
    else
        say "FAIL under the thread sanitizer, see $out/tape-tsan-told.log"; grep -m3 -A6 'WARNING: ThreadSanitizer' "$out/tape-tsan-told.log" || tail -n 5 "$out/tape-tsan-told.log"; status=1
    fi
else
    say "not run: this clang has no thread sanitizer library."
fi
while IFS='|' read -r fault check what; do
    tape "$fault" "" "$out/tape-fault$fault"
    planted "$fault" "$check" "$what" "$out/tape-fault$fault.log" "$out/host" "$(clap_of "$out/tape-fault$fault" tape)" "$vst3" org.example.tape "$check"
done <<FAULTS
15|saved-data|the plug-in's own data is left out of a save
16|saved-data|a loaded song's data never reaches the sound
17|saved-data|what the sound has taped never reaches a save
18|saved-data|the check sum of the data is not compared
19|saved-data|a block looks a second time for a loaded song's data, and finds the next song's
31|saved-data|a sound never hears which plug-in it belongs to
32|saved-data|a sound hears which plug-in it belongs to only after its document
25|told|a take is made and the host is asked for no turn on its main thread
26|told|the turn on the main thread tells the host nothing
27|told|the audio thread marks the host's project itself
28|told|the stop of the sound does not tell of a take
29|told|the host's project is marked with no take made
33|told|the host is never told that its project changed
34|told|a loaded song leaves the news of a take in the song before
FAULTS
# The random walk has to notice a fault too: the build with 18 once more.
planted 18 random-songs "the check sum of the data is not compared" "$out/tape-fault18-random.log" "$out/host" "$(clap_of "$out/tape-fault18" tape)" "$vst3" org.example.tape random-songs
# 20 is no fault: only the pause of 19, in which a load can send the next song.
# The block has looked once and keeps to what it saw.
tape 20 "" "$out/tape-pause"
if "$out/host" "$(clap_of "$out/tape-pause" tape)" "$vst3" org.example.tape saved-data >"$out/tape-pause.log" 2>&1; then
    say "with a pause between the look and the taking: $(grep 'loads beside' "$out/tape-pause.log" | sed 's/^ *//')"
else
    say "FAIL with a pause between the look and the taking, see $out/tape-pause.log"; grep FAIL "$out/tape-pause.log" | head -n 5; status=1
fi

say "== data from the first block on: the tape recorder with a full tape when it opens"
mkdir "$out/kit/fulltape"
sed 's/name: "tape"/name: "fulltape"/' tests/doc/tape/package.blood >"$out/kit/fulltape/package.blood"
sed -e 's/^namespace tape$/namespace fulltape/' \
    -e 's/ doc: 0, at: 0, take: shell(), filled: 0, recording: false, changed: false,/ doc: full(), at: 0, take: shell(), filled: 0, recording: false, changed: true,/' \
    tests/doc/tape/main.blood >"$out/kit/fulltape/main.blood"
sed 's/^namespace tape$/namespace fulltape/' tests/doc/tape/joins.blood >"$out/kit/fulltape/joins.blood" # or no sound of it hears where it belongs
echo 'priv fn full() -> u64 needs { std.Unsafe, Raw } { let d = shell(); put<u64>(d + BYTES, 8 + 8*TAKE); d }' >>"$out/kit/fulltape/main.blood"
grep -q 'doc: full()' "$out/kit/fulltape/main.blood" && grep -q '^namespace fulltape$' "$out/kit/fulltape/main.blood" || { say "FAIL could not give the tape recorder a full tape"; status=1; }
sed 's/members: \[/members: ["fulltape", /' "$out/kit/workspace.blood" >"$out/kit/workspace.next" && mv "$out/kit/workspace.next" "$out/kit/workspace.blood"
(cd "$out/kit" && blood pkg lock --offline >/dev/null)
# The copy of the workspace that the builds above share has no such member: this one gets its own.
(cd "$out/kit" && ORNG_CLAP_WORKSPACE="$out/fulltape-workspace" sh pkg/clap/edge/plugin.sh fulltape org.example.fulltape "$out/fulltape-clap") >"$out/fulltape-clap.log" 2>&1 || { cat "$out/fulltape-clap.log"; exit 1; }
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh fulltape org.example.fulltape "$out/fulltape-vst3") >"$out/fulltape-vst3.log" 2>&1 || { cat "$out/fulltape-vst3.log"; exit 1; }
if "$out/host" "$(clap_of "$out/fulltape-clap" fulltape)" "$(vst3_of "$out/fulltape-vst3" fulltape)" org.example.fulltape >"$out/fulltape.log" 2>&1; then
    say "passes: $(grep 'saved bytes' "$out/fulltape.log" | sed 's/^ *//')"
else
    say "FAIL with a full tape from the first block on, see $out/fulltape.log"; grep FAIL "$out/fulltape.log" | head -n 5; status=1
fi

if $mac; then
    say "== one bundle for Apple silicon and Intel Macs"
    sh "$edge/plugin.sh" dualgain music.jalopy.orng.dualgain "$out/universal" universal >"$out/universal.log" 2>&1 || { cat "$out/universal.log"; exit 1; }
    sh pkg/vst3/edge/bundle.sh dualgain music.jalopy.orng.dualgain "$out/universal-vst3" universal >"$out/universal-vst3.log" 2>&1 || { cat "$out/universal-vst3.log"; exit 1; }
    clap=$(clap_of "$out/universal" dualgain)
    say "built for: $(lipo -archs "$clap"), its Blood library for: $(lipo -archs "$out/universal/dualgain.clap/Contents/Frameworks/dualgain.engine.dylib")"
    "$out/host" "$clap" "$(vst3_of "$out/universal-vst3" dualgain)" music.jalopy.orng.dualgain >"$out/universal-arm.log" 2>&1 || status=1
    tail -n 1 "$out/universal-arm.log"
    if test "${ORNG_CLAP_INTEL:-}" = skip; then
        say "not run: the Intel half, because ORNG_CLAP_INTEL=skip was given."
    elif arch -x86_64 /usr/bin/true 2>/dev/null; then
        # shellcheck disable=SC2086
        clang $flags -O1 -arch x86_64 "$tests/host.c" tests/au/vst3.c -o "$out/host-intel"
        # With a limit: we have seen Rosetta stop translating new programs on a
        # loaded Mac, and a program that hangs there cannot even be ended.
        arch -x86_64 "$out/host-intel" "$clap" "$(vst3_of "$out/universal-vst3" dualgain)" music.jalopy.orng.dualgain >"$out/universal-intel.log" 2>&1 &
        intel=$!
        waited=0
        while kill -0 "$intel" 2>/dev/null && test "$waited" -lt 300; do sleep 2; waited=$((waited + 2)); done
        if kill -0 "$intel" 2>/dev/null; then
            kill -9 "$intel" 2>/dev/null || true
            say "not run: Rosetta did not finish the Intel half within five minutes on this Mac. ORNG_CLAP_INTEL=skip leaves it out; try it on an Intel Mac."
        else
            wait "$intel" || status=1
            say "the Intel half, translated by Rosetta: $(tail -n 1 "$out/universal-intel.log")"
        fi
    else
        say "not run: this Mac has no Rosetta. The Intel half is built and not tried."
    fi
fi
say "== a product made with new.py, by a vendor with an ampersand"
unset ORNG_CLAP_WORKSPACE
# new.py wants a place outside this workspace, and the folder given above may lie inside it.
product=$(mktemp -d "${TMPDIR:-/tmp}/orng-clap-product.XXXXXX")/mylevel
python3 -EsB new.py "$product" "My Level" "Smith & Sons" com.example.mylevel >"$out/product.log" 2>&1 || { cat "$out/product.log"; exit 1; }
if (cd "$product" && sh clap.sh >"$out/product-clap.log" 2>&1 </dev/null) && grep -q '^Same samples and the same saved bytes as the VST3.$' "$out/product-clap.log"; then
    # The small host inside clap.sh says who the plug-in says it is.
    if grep -q '^  com.example.mylevel, "My Level" by Smith & Sons, version ' "$product"/build/clap.*/host.log; then
        say "sh clap.sh passes in the new product ($product), as com.example.mylevel by Smith & Sons"
    else
        say "FAIL the new product does not carry its vendor's name"; status=1
    fi
else
    say "FAIL sh clap.sh in a product made with new.py, see $out/product-clap.log"; tail -n 5 "$out/product-clap.log"; status=1
fi
# The same product as a drum: it answers one key, takes no notice of a release and
# rings on. The test host has to find the key and may not ask for silence after a
# release. A drum that rings for seconds, too. One that never sounds has to fail.
cp "$product/starter/main.blood" "$out/plain.blood"
drum() { # key, how much of the sound is left after each sample
    awk -v key="$1" -v left="$2" '
        /^fn stereo\(/ {
            print "fn stereo(mut s: [f64], _f: orng.vst3.Frame, p: [f64], notes: [f64]) -> orng.vst3.Stereo {"
            print "    for i in 0..notes.len()/6 { if notes[i*6 + 1] > 0.0 && notes[i*6 + 2] == " key ".0 { s[0] = 1.0 } }"
            print "    s[0] = s[0]*" left
            print "    orng.vst3.Stereo { left: s[0]*p[0], right: s[0]*p[1] }"
            skip = 1; next
        }
        skip { if ($0 == "}") skip = 0; else next }
        { sub(/\.Effect/, ".Instrument"); print }' "$out/plain.blood" >"$product/starter/main.blood"
    answer=0
    (cd "$product" && sh clap.sh >"$out/product-drum-$1-$2.log" 2>&1 </dev/null) || answer=$?
}
drum 36 0.999
if test "$answer" = 0; then say "sh clap.sh passes with a drum that answers key 36 only"; else say "FAIL a drum on key 36, exit $answer, see $out/product-drum-36-0.999.log"; status=1; fi
drum 38 0.99995
if test "$answer" = 0; then say "sh clap.sh passes with a drum on key 38 that rings for seconds"; else say "FAIL a long drum on key 38, exit $answer, see $out/product-drum-38-0.99995.log"; status=1; fi
drum 200 0.999
if test "$answer" = 1 && grep -q 'a note makes no sound' "$out/product-drum-200-0.999.log"; then
    say "caught: an instrument that never sounds"
else
    say "FAIL an instrument that never sounds, exit $answer, see $out/product-drum-200-0.999.log"; status=1
fi
# And as a synth with eight voices that tells two notes on one key apart by the
# host's number for them. Glint has one voice and cannot show that.
awk '
    /^fn stereo\(/ {
        print "fn stereo(mut s: [f64], f: orng.vst3.Frame, p: [f64], notes: [f64]) -> orng.vst3.Stereo {"
        print "    // A voice is six numbers: gate, level, key, channel, the number of the note, phase."
        print "    for i in 0..notes.len()/6 {"
        print "        let n = i*6"
        print "        let mine = 8u64"
        print "        let quiet = 0u64"
        print "        for v in 0..8u64 {"
        print "            if s[v*6] + s[v*6+1] > 0.0001 && s[v*6+2] == notes[n+2] && s[v*6+3] == notes[n+3] && s[v*6+4] == notes[n+4] { mine = v }"
        print "            if s[v*6] + s[v*6+1] < s[quiet*6] + s[quiet*6+1] { quiet = v }"
        print "        }"
        print "        if notes[n+1] < 0.0 {"
        print "            if mine < 8 { s[mine*6] = 0.0 }"
        print "        } else {"
        print "            let v = if mine < 8 { mine } else { quiet }"
        print "            s[v*6] = notes[n+1]"
        print "            s[v*6+2] = notes[n+2]"
        print "            s[v*6+3] = notes[n+3]"
        print "            s[v*6+4] = notes[n+4]"
        print "        }"
        print "    }"
        print "    let sum = 0.0f64"
        print "    for v in 0..8u64 {"
        print "        s[v*6+1] = s[v*6+1] + (s[v*6] - s[v*6+1])*0.005"
        print "        s[v*6+5] = (s[v*6+5] + 440.0*((s[v*6+2] - 69.0)/12.0).exp2()/f.rate).fract()"
        print "        sum = sum + (s[v*6+5] - 0.5)*s[v*6+1]*0.1"
        print "    }"
        print "    orng.vst3.Stereo { left: sum*p[0], right: sum*p[1] }"
        skip = 1; next
    }
    skip { if ($0 == "}") skip = 0; else next }
    { sub(/\.Effect/, ".Instrument"); print }' "$out/plain.blood" >"$product/starter/main.blood"
if (cd "$product" && sh clap.sh >"$out/product-synth.log" 2>&1 </dev/null); then
    say "sh clap.sh passes with a synth of eight voices that knows its notes by their numbers"
else
    say "FAIL a synth of eight voices, see $out/product-synth.log"; tail -n 5 "$out/product-synth.log"; status=1
fi
if test "$status" -ne 0; then say "FAILED: see the lines above and the logs in $out"; exit 1; fi
say "CLAP: all checks passed."
