#!/bin/sh
# sh tests/au/run.sh /absolute/new/folder
# Dual Gain, Glint and Stairwell as Audio Units, checked through Apple's own calls
# with the VST3 of each beside it: every sample, saved state in both directions,
# the frame a change lands on, damaged states, wrong stream formats, block sizes,
# two copies, stop and close during a render. Then the same under the address
# and thread sanitizers, and with faults planted on purpose that each have to be
# caught. Then a plug-in whose knobs speak in dB and Hz, one whose sound comes out
# late (how late it says, and that it is as late switched off), one with data of its own
# in the song (and once more with that data there from its first block), an effect
# with a second input, one that hears the song, plug-ins that send notes, an
# instrument whose sound comes out late, and a product made with new.py, also with
# 1, 5, 12 and 30 knobs of other ranges, as a drum that answers one key, and as a
# project that sends notes. Apple silicon. No window, no audio device, nothing installed.
set -eu
if test "$#" -ne 1; then
    echo "Usage: sh tests/au/run.sh /absolute/new/folder" >&2
    exit 2
fi
out=$1
case "$out" in /*) ;; *) echo "Give an absolute path." >&2; exit 2 ;; esac
cd "$(dirname "$0")/../.."
if test "$(uname -s)-$(uname -m)" != Darwin-arm64; then
    echo "The Audio Unit checks need an Apple silicon Mac." >&2
    exit 2
fi
mkdir "$out"
export BLOOD_TOOLCHAIN=local BLOOD_TOOLCHAIN_AUTO=0 RAYON_NUM_THREADS=4 MACOSX_DEPLOYMENT_TARGET=15.0
tests=tests/au
edge=pkg/au/edge
flags="-std=c11 -g -Wall -Wextra -Werror"
frameworks="-framework AudioToolbox -framework CoreFoundation"
linked="$frameworks -framework AppKit" # the whole archive is linked in, the window code of orng.native too
asan=detect_leaks=0:abort_on_error=0 # a finding ends the run with an exit code, not with an abort
status=0
say() { printf '%s\n' "$*"; }
# A planted fault is caught when the test host says so itself: it ends with 1. A host
# that fell over, or could not start, has given no verdict.
planted() { # fault number, check, what was broken, log, then the host and its arguments
    p_fault=$1 p_check=$2 p_what=$3 p_log=$4; shift 4
    p_code=0
    "$@" >"$p_log" 2>&1 || p_code=$?
    case $p_code in
        0) say "FAIL not noticed: $p_what (fault $p_fault, check $p_check)"; status=1 ;;
        1) # caught only when the check that was meant says so itself
            if grep -Eq "^ *FAIL $p_check( |:|\$)" "$p_log"; then say "caught by $p_check: $p_what"
            else say "FAIL the host ended with 1 and the check $p_check did not say why: $p_what (fault $p_fault), see $p_log"; status=1; fi ;;
        *) say "FAIL the test host ended with $p_code and no verdict: $p_what (fault $p_fault, check $p_check), see $p_log"; status=1 ;;
    esac
}

say "== Blood tests of the event translation"
blood test orng.au --engine native --offline --frozen --db "$out/test-db" >"$out/blood-tests.log" 2>&1 || { say "FAIL the Blood tests, see $out/blood-tests.log"; status=1; }
tail -n 1 "$out/blood-tests.log"
# The same tests have to fail when the translation is broken: no hold before a step.
mkdir "$out/broken" "$out/broken/au"
cp pkg/au/package.blood pkg/au/exports.blood pkg/au/lanes_tests.blood "$out/broken/au/"
sed 's/if at > pos + 1.0 {/if false {/' pkg/au/lanes.blood >"$out/broken/au/lanes.blood"
if cmp -s pkg/au/lanes.blood "$out/broken/au/lanes.blood"; then say "FAIL could not plant the fault in lanes.blood"; status=1; fi
printf 'Workspace { members: ["au"], toolchain: "0.0.28" }\n' >"$out/broken/workspace.blood"
if (cd "$out/broken" && blood test orng.au --engine native --offline --db "$out/broken/db" >"$out/broken/log" 2>&1); then
    say "FAIL the Blood tests passed with the hold before a step removed"; status=1
elif ! grep -q 'fail cases' "$out/broken/log"; then
    say "FAIL the Blood tests ended before one of them could fail, see $out/broken/log"; status=1
else
    say "caught: with the hold before a step removed, $(grep -c 'fail cases' "$out/broken/log") Blood tests fail"
fi

export ORNG_AU_WORKSPACE="$out/workspace" # one copy of the workspace for every build below
built() { # sanitizer, new folder: this plug-in's unit as an archive built with that sanitizer
    ORNG_AU_SANITIZE="$1" sh "$edge/component.sh" "$pkg" "music.jalopy.orng.$pkg" "$2" >"$2.log" 2>&1 || { cat "$2.log"; exit 1; }
}
for pkg in dualgain glint stairwell; do
    say "== $pkg"
    how=native
    if test "$pkg" = dualgain; then how=universal; fi # the starter also for Intel Macs
    sh "$edge/component.sh" "$pkg" "music.jalopy.orng.$pkg" "$out/$pkg-au" $how 2>"$out/$pkg-au.log" || { cat "$out/$pkg-au.log"; exit 1; }
    sh pkg/vst3/edge/bundle.sh "$pkg" "music.jalopy.orng.$pkg" "$out/$pkg-vst3" $how 2>"$out/$pkg-vst3.log" || { cat "$out/$pkg-vst3.log"; exit 1; }
    say "built: $(cat "$out/$pkg-au/codes")  $(sed -n 3p "$out/$pkg-au/identity")  ($(lipo -archs "$out/$pkg-au/$pkg.component/Contents/MacOS/$pkg"))"
    unit="$out/$pkg-au/$pkg.component/Contents/MacOS/$pkg"
    vst3="$out/$pkg-vst3/$pkg.vst3/Contents/MacOS/$pkg"
    clang $flags -O1 -Itests -c "$tests/vst3.c" -o "$out/$pkg-vst3.o"
    clang $flags -O1 -fsanitize=thread -Itests -c "$tests/vst3.c" -o "$out/$pkg-vst3-tsan.o"

    say "-- the built component, as a host loads it"
    clang $flags -O1 -I"$tests" "$tests/host.c" "$out/$pkg-vst3.o" $frameworks -o "$out/$pkg-host"
    "$out/$pkg-host" "$unit" "$vst3" >"$out/$pkg-plain.log" 2>&1 || status=1
    grep -v '^PASS' "$out/$pkg-plain.log"

    # Where a sandbox lets a program open Audio Units at all, as GarageBand's does, macOS asks for this mark.
    if test "$(plutil -extract AudioComponents.0.sandboxSafe raw "$out/$pkg-au/$pkg.component/Contents/Info.plist" 2>&1)" != true; then
        say "FAIL $pkg.component does not say that it is safe in a sandbox"; status=1
    fi
    if ! /usr/bin/sandbox-exec -p '(version 1)(allow default)' /usr/bin/true 2>/dev/null; then
        say "not run: the test host in a sandbox that forbids nothing. These checks run in one already, and macOS allows no second."
    elif /usr/bin/sandbox-exec -p '(version 1)(allow default)' "$out/$pkg-host" "$unit" "$vst3" >"$out/$pkg-sandbox.log" 2>&1; then
        say "passes in a sandbox that forbids nothing"
    else
        say "FAIL in a sandbox that forbids nothing"; tail -n 5 "$out/$pkg-sandbox.log"; status=1
    fi

    if test "$how" = universal; then
        say "-- the Intel half, translated by Rosetta on this Mac"
        if test "${ORNG_AU_INTEL:-}" = skip; then
            say "not run: the Intel half, because ORNG_AU_INTEL=skip was given."
        elif arch -x86_64 /usr/bin/true 2>/dev/null; then
            clang $flags -O1 -arch x86_64 -Itests -I"$tests" "$tests/host.c" "$tests/vst3.c" $frameworks -o "$out/$pkg-host-intel"
            # With a limit: we have seen Rosetta stop translating new programs on a
            # loaded Mac, and a program that hangs there cannot even be ended.
            arch -x86_64 "$out/$pkg-host-intel" "$unit" "$vst3" >"$out/$pkg-intel.log" 2>&1 &
            intel=$!
            waited=0
            while kill -0 "$intel" 2>/dev/null && test "$waited" -lt 300; do sleep 2; waited=$((waited + 2)); done
            if kill -0 "$intel" 2>/dev/null; then
                kill -9 "$intel" 2>/dev/null || true
                say "not run: Rosetta did not finish the Intel half within five minutes on this Mac. ORNG_AU_INTEL=skip leaves it out; try it on an Intel Mac."
            else
                wait "$intel" || status=1
                grep -v '^PASS' "$out/$pkg-intel.log"
            fi
        else
            say "not run: this Mac has no Rosetta. The Intel half is built and not tried."
        fi
    fi

    # The sanitizer runs link the unit into the test host: Blood builds it with
    # its own sanitizer, clang builds the host with the same one.
    say "-- address sanitizer"
    built asan "$out/$pkg-asan-unit"
    clang $flags -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -DLINKED -I"$tests" \
        "$tests/host.c" "$out/$pkg-vst3.o" -Wl,-force_load,"$out/$pkg-asan-unit/unit.a" $linked -o "$out/$pkg-asan"
    if ASAN_OPTIONS=$asan "$out/$pkg-asan" linked "$vst3" >"$out/$pkg-asan.log" 2>&1; then
        say "clean: $(tail -n 1 "$out/$pkg-asan.log")"
    else
        say "FAIL under the address sanitizer, see $out/$pkg-asan.log"; tail -n 5 "$out/$pkg-asan.log"; status=1
    fi

    say "-- thread sanitizer"
    built tsan "$out/$pkg-tsan-unit"
    clang $flags -O1 -fsanitize=thread -DLINKED -I"$tests" "$tests/host.c" "$tests/atomics.c" "$out/$pkg-vst3-tsan.o" \
        -Wl,-force_load,"$out/$pkg-tsan-unit/unit.a" $linked -o "$out/$pkg-tsan"
    if "$out/$pkg-tsan" linked "$vst3" >"$out/$pkg-tsan.log" 2>&1 && ! grep -q 'ThreadSanitizer' "$out/$pkg-tsan.log"; then
        say "clean: $(tail -n 1 "$out/$pkg-tsan.log")"
    else
        say "FAIL under the thread sanitizer, see $out/$pkg-tsan.log"; grep -m3 -A6 'WARNING: ThreadSanitizer' "$out/$pkg-tsan.log" || tail -n 5 "$out/$pkg-tsan.log"; status=1
    fi

    say "-- planted faults: each has to make its own check fail"
    # fault number, the check that has to notice, what was broken. No fault makes
    # two copies share a value: Blood has no variable that two copies could share.
    while IFS='|' read -r fault check what; do
        # Keys reach only an instrument.
        if { test "$check" = panic || test "$check" = refused; } && test "$(sed -n 1p "$out/$pkg-au/identity")" != instrument; then continue; fi
        # The same code in every unit: once is enough.
        if test "$check" = change-after-load && test "$pkg" != dualgain; then continue; fi
        # Only a plain gain shows a single tiny number.
        if test "$fault" = 12 && test "$pkg" != dualgain; then continue; fi
        # An effect has an input, and all take it the same way.
        if test "$fault" = 15 && test "$pkg" != dualgain; then continue; fi
        # Every unit takes its switches the same way.
        if test "$fault" = 14 && test "$pkg" != dualgain; then continue; fi
        ORNG_FAULT="$fault" sh "$edge/component.sh" "$pkg" "music.jalopy.orng.$pkg" "$out/$pkg-fault$fault" >"$out/$pkg-fault$fault.build" 2>&1 || { cat "$out/$pkg-fault$fault.build"; exit 1; }
        planted "$fault" "$check" "$what" "$out/$pkg-fault$fault.log" "$out/$pkg-host" "$out/$pkg-fault$fault/$pkg.component/Contents/MacOS/$pkg" "$vst3" "$check"
    done <<FAULTS
1|same-samples|every edit lands at the start of its block
2|state|a recalled state forgets the first control
3|hostile-state|a damaged state is taken as it stands
4|after-reset|a reset also throws away what the host sent after it
5|close-during-render|stop and close do not wait for a render in flight
6|formats|any stream format is accepted
7|blocks|a block longer than the agreed limit is rendered
8|preset-order|a change that was waiting lands on top of a preset loaded later
9|panic|all notes off is one message for each key, so a panic button fills the queue
12|tiny-numbers|numbers too small to hear stay as they are
15|blocks|a channel the host did not give keeps what lay there a block ago
13|tiny-numbers|the host's thread does not get its own way of counting back
14|state|a loaded state leaves every switch where it was
21|change-after-load|a change sent right after a load is taken by a block that has not got that load yet
41|listeners|a listener that was taken off the list is still called
60|refused|a refused block takes the end of a key with it, and the plug-in keeps the key
62|refused|once a block was refused, every block clears the plug-in again
FAULTS
    if test "$pkg" = dualgain; then
        # 22 is no fault: only the pause of 21, in which a host can load a state
        # and send a change. The change waits for the block that takes the state.
        ORNG_FAULT=22 sh "$edge/component.sh" "$pkg" "music.jalopy.orng.$pkg" "$out/$pkg-pause" >"$out/$pkg-pause.build" 2>&1 || { cat "$out/$pkg-pause.build"; exit 1; }
        if "$out/$pkg-host" "$out/$pkg-pause/$pkg.component/Contents/MacOS/$pkg" "$vst3" change-after-load >"$out/$pkg-pause.log" 2>&1; then
            say "with a pause before the queue is read: $(grep 'the change held' "$out/$pkg-pause.log" | sed 's/^ *//')"
        else
            say "FAIL with a pause before the queue is read, see $out/$pkg-pause.log"; grep FAIL "$out/$pkg-pause.log" | head -n 5; status=1
        fi
    fi
done
say "== knobs in their own units: the plug-in of tests/life, with dB in third place and Hz in fourth"
# It is no member of the workspace, so it gets a copy of the kit beside it, as in tests/life/run.sh.
mkdir "$out/kit"
{ tr '\n' ' ' <workspace.blood; echo; } | sed 's/.*members: *\[\([^]]*\)\].*/\1/' | tr ',' '\n' | sed -n 's/[^"]*"\([^"*/]*\).*/\1/p' | sort -u >"$out/kit-folders"
while read -r folder; do cp -R "$folder" "$out/kit/"; done <"$out/kit-folders"
cp LICENSE STEINBERG-LICENSE.txt "$out/kit/"
cp -R tests/life/teller tests/doc/tape tests/late/latecomer tests/side/listener tests/song/songteller tests/notes/sender tests/late/latekey "$out/kit/"
sed 's/members: \[/members: ["teller", "tape", "latecomer", "listener", "songteller", "sender", "latekey", /' workspace.blood >"$out/kit/workspace.blood"
(cd "$out/kit" && blood pkg lock --offline >/dev/null)
export ORNG_AU_WORKSPACE="$out/kit-workspace"
teller() { # fault number, new folder
    (cd "$out/kit" && ORNG_FAULT="$1" sh pkg/au/edge/component.sh teller org.example.teller "$2") >"$2.log" 2>&1 || { cat "$2.log"; exit 1; }
}
teller 0 "$out/teller-au"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh teller org.example.teller "$out/teller-vst3") >"$out/teller-vst3.log" 2>&1 || { cat "$out/teller-vst3.log"; exit 1; }
vst3="$out/teller-vst3/teller.vst3/Contents/MacOS/teller"
"$out/dualgain-host" "$out/teller-au/teller.component/Contents/MacOS/teller" "$vst3" >"$out/teller-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/teller-plain.log"
# It also asks when a unit begins and ends. Asked for by name, the check fails if it was never told.
"$out/dualgain-host" "$out/teller-au/teller.component/Contents/MacOS/teller" "$vst3" life >"$out/teller-life.log" 2>&1 || status=1
grep -v '^PASS' "$out/teller-life.log"
while IFS='|' read -r fault check what; do
    teller "$fault" "$out/teller-fault$fault"
    planted "$fault" "$check" "$what" "$out/teller-fault$fault.log" "$out/dualgain-host" "$out/teller-fault$fault/teller.component/Contents/MacOS/teller" "$vst3" "$check"
done <<FAULTS
10|units|every knob is asked about as if it were the first in the list
11|parameters|every knob is shown as 0 to 100 percent, whatever its unit
23|life|a unit that closes never tells the plug-in
24|life|the plug-in is told of a new unit with every rate, and of no end between
FAULTS

say "== a plug-in whose sound comes out late: tests/late/latecomer, the kit's drive and one millisecond more"
late() { # fault number, sanitizer or nothing, new folder
    (cd "$out/kit" && ORNG_FAULT="$1" ORNG_AU_SANITIZE="$2" sh pkg/au/edge/component.sh latecomer org.example.latecomer "$3") >"$3.log" 2>&1 || { cat "$3.log"; exit 1; }
}
late 0 "" "$out/late-au"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh latecomer org.example.latecomer "$out/late-vst3") >"$out/late-vst3.log" 2>&1 || { cat "$out/late-vst3.log"; exit 1; }
vst3="$out/late-vst3/latecomer.vst3/Contents/MacOS/latecomer"
"$out/dualgain-host" "$out/late-au/latecomer.component/Contents/MacOS/latecomer" "$vst3" >"$out/late-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/late-plain.log"
# The sound that waits lies in memory the edge counts out itself: both sanitizers look at it.
late 0 asan "$out/late-asan-unit"
clang $flags -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -DLINKED -I"$tests" \
    "$tests/host.c" "$out/dualgain-vst3.o" -Wl,-force_load,"$out/late-asan-unit/unit.a" $linked -o "$out/late-asan"
if ASAN_OPTIONS=$asan "$out/late-asan" linked "$vst3" >"$out/late-asan.log" 2>&1; then
    say "address sanitizer clean: $(tail -n 1 "$out/late-asan.log")"
else
    say "FAIL under the address sanitizer, see $out/late-asan.log"; tail -n 5 "$out/late-asan.log"; status=1
fi
late 0 tsan "$out/late-tsan-unit"
clang $flags -O1 -fsanitize=thread -DLINKED -I"$tests" "$tests/host.c" "$tests/atomics.c" "$out/dualgain-vst3-tsan.o" \
    -Wl,-force_load,"$out/late-tsan-unit/unit.a" $linked -o "$out/late-tsan"
if "$out/late-tsan" linked "$vst3" >"$out/late-tsan.log" 2>&1 && ! grep -q 'ThreadSanitizer' "$out/late-tsan.log"; then
    say "thread sanitizer clean: $(tail -n 1 "$out/late-tsan.log")"
else
    say "FAIL under the thread sanitizer, see $out/late-tsan.log"; grep -m3 -A6 'WARNING: ThreadSanitizer' "$out/late-tsan.log" || tail -n 5 "$out/late-tsan.log"; status=1
fi
while IFS='|' read -r fault check what; do
    late "$fault" "" "$out/late-fault$fault"
    planted "$fault" "$check" "$what" "$out/late-fault$fault.log" "$out/dualgain-host" "$out/late-fault$fault/latecomer.component/Contents/MacOS/latecomer" "$vst3" "$check"
done <<FAULTS
43|delay|the host is told that nothing is late
44|delay|the host is told one sample too many
45|delay|at a new rate the host is not told that the delay is another one
46|delay|switched off, the sound is not held back
47|delay|after a reset the sound that waited comes out
FAULTS
# More than a second: the same plug-in with one line changed, in a kit copy of its own.
cp -R "$out/kit" "$out/hour-kit"
sed 's/(orng.sound.Drive.new().latency() + ahead(rate)).to_u32()/rate.to_u32() + 1/' tests/late/latecomer/main.blood >"$out/hour-kit/latecomer/main.blood"
if cmp -s tests/late/latecomer/main.blood "$out/hour-kit/latecomer/main.blood"; then say "FAIL could not make latecomer more than a second late"; status=1; fi
export ORNG_AU_WORKSPACE="$out/hour-workspace"
hour() { # fault number, new folder
    (cd "$out/hour-kit" && ORNG_FAULT="$1" sh pkg/au/edge/component.sh latecomer org.example.latecomer "$2") >"$2.log" 2>&1 || { cat "$2.log"; exit 1; }
}
hour 0 "$out/hour-au"
if "$out/dualgain-host" "$out/hour-au/latecomer.component/Contents/MacOS/latecomer" "$vst3" too-late >"$out/hour.log" 2>&1; then
    say "more than a second: $(sed 's/^PASS too-late: //' "$out/hour.log")"
else
    say "FAIL more than a second, see $out/hour.log"; cat "$out/hour.log"; status=1
fi
hour 48 "$out/hour-fault48"
planted 48 too-late "a plug-in more than a second late is switched on" "$out/hour-fault48.log" "$out/dualgain-host" "$out/hour-fault48/latecomer.component/Contents/MacOS/latecomer" "$vst3" too-late
# A long delay that is allowed, a tenth of a second: more samples than many a block, and than this check once took for granted.
cp -R "$out/kit" "$out/long-kit"
sed 's/rate\*0.001/rate*0.1/' tests/late/latecomer/main.blood >"$out/long-kit/latecomer/main.blood"
if cmp -s tests/late/latecomer/main.blood "$out/long-kit/latecomer/main.blood"; then say "FAIL could not make latecomer a tenth of a second late"; status=1; fi
export ORNG_AU_WORKSPACE="$out/long-workspace"
(cd "$out/long-kit" && sh pkg/au/edge/component.sh latecomer org.example.latecomer "$out/long-au") >"$out/long-au.log" 2>&1 || { cat "$out/long-au.log"; exit 1; }
(cd "$out/long-kit" && sh pkg/vst3/edge/bundle.sh latecomer org.example.latecomer "$out/long-vst3") >"$out/long-vst3.log" 2>&1 || { cat "$out/long-vst3.log"; exit 1; }
"$out/dualgain-host" "$out/long-au/latecomer.component/Contents/MacOS/latecomer" "$out/long-vst3/latecomer.vst3/Contents/MacOS/latecomer" >"$out/long.log" 2>&1 || status=1
grep -E '^FAIL|^  FAIL|^FAILED|told [0-9]+ samples' "$out/long.log"
for told in "44100 Hz: told 4518" "48000 Hz: told 4908" "96000 Hz: told 9708"; do
    grep -q "at $told samples" "$out/long.log" || { say "FAIL a tenth of a second: no line 'at $told samples', see $out/long.log"; status=1; }
done
if test "$(tail -n 1 "$out/long.log")" = "ALL PASS: 0 failure(s)"; then say "a tenth of a second late: every check of the host passes, $(grep -c '^PASS' "$out/long.log") of them"; fi
# The checks listen longer for a late plug-in. That must not let more through: the same late plug-in, broken
# on purpose, is still caught, each fault by its own check. (No fault makes two copies share a value, see above.)
while IFS='|' read -r fault check what; do
    (cd "$out/long-kit" && ORNG_FAULT="$fault" sh pkg/au/edge/component.sh latecomer org.example.latecomer "$out/long-fault$fault") >"$out/long-fault$fault.build" 2>&1 || { cat "$out/long-fault$fault.build"; exit 1; }
    planted "$fault" "$check" "a tenth of a second late, and $what" "$out/long-fault$fault.log" "$out/dualgain-host" "$out/long-fault$fault/latecomer.component/Contents/MacOS/latecomer" "$out/long-vst3/latecomer.vst3/Contents/MacOS/latecomer" "$check"
done <<FAULTS
1|same-samples|every edit lands at the start of its block
5|close-during-render|stop and close do not wait for a render in flight
FAULTS
say "== data of its own: the tape recorder of tests/doc, in the song of an Audio Unit and of a VST3"
tape() { # fault number, sanitizer, new folder
    (cd "$out/kit" && ORNG_FAULT="$1" ORNG_AU_SANITIZE="$2" sh pkg/au/edge/component.sh tape org.example.tape "$3") >"$3.log" 2>&1 || { cat "$3.log"; exit 1; }
}
tape 0 "" "$out/tape-au"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh tape org.example.tape "$out/tape-vst3") >"$out/tape-vst3.log" 2>&1 || { cat "$out/tape-vst3.log"; exit 1; }
vst3="$out/tape-vst3/tape.vst3/Contents/MacOS/tape"
"$out/dualgain-host" "$out/tape-au/tape.component/Contents/MacOS/tape" "$vst3" >"$out/tape-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/tape-plain.log"
"$out/dualgain-host" "$out/tape-au/tape.component/Contents/MacOS/tape" "$vst3" saved-data >"$out/tape-data.log" 2>&1 || status=1
grep -v '^PASS' "$out/tape-data.log"
# A take reaches the host: the listeners of the unit's state and of its name, on the main thread.
"$out/dualgain-host" "$out/tape-au/tape.component/Contents/MacOS/tape" "$vst3" told >"$out/tape-told.log" 2>&1 || status=1
grep -v '^PASS' "$out/tape-told.log"
tape 0 asan "$out/tape-asan-unit"
clang $flags -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -DLINKED -I"$tests" \
    "$tests/host.c" "$out/dualgain-vst3.o" -Wl,-force_load,"$out/tape-asan-unit/unit.a" $linked -o "$out/tape-asan"
if ASAN_OPTIONS=$asan "$out/tape-asan" linked "$vst3" saved-data >"$out/tape-asan.log" 2>&1; then
    say "address sanitizer clean: $(tail -n 1 "$out/tape-asan.log")"
else
    say "FAIL under the address sanitizer, see $out/tape-asan.log"; tail -n 5 "$out/tape-asan.log"; status=1
fi
if ASAN_OPTIONS=$asan "$out/tape-asan" linked "$vst3" told >"$out/tape-asan-told.log" 2>&1; then
    say "address sanitizer clean, a take told: $(tail -n 1 "$out/tape-asan-told.log")"
else
    say "FAIL under the address sanitizer, see $out/tape-asan-told.log"; tail -n 5 "$out/tape-asan-told.log"; status=1
fi
tape 0 tsan "$out/tape-tsan-unit"
clang $flags -O1 -fsanitize=thread -DLINKED -I"$tests" "$tests/host.c" "$tests/atomics.c" "$out/dualgain-vst3-tsan.o" \
    -Wl,-force_load,"$out/tape-tsan-unit/unit.a" $linked -o "$out/tape-tsan"
if "$out/tape-tsan" linked "$vst3" saved-data >"$out/tape-tsan.log" 2>&1 && ! grep -q 'ThreadSanitizer' "$out/tape-tsan.log"; then
    say "thread sanitizer clean: $(tail -n 1 "$out/tape-tsan.log")"
else
    say "FAIL under the thread sanitizer, see $out/tape-tsan.log"; grep -m3 -A6 'WARNING: ThreadSanitizer' "$out/tape-tsan.log" || tail -n 5 "$out/tape-tsan.log"; status=1
fi
if "$out/tape-tsan" linked "$vst3" told >"$out/tape-tsan-told.log" 2>&1 && ! grep -q 'ThreadSanitizer' "$out/tape-tsan-told.log"; then
    say "thread sanitizer clean, a take told: $(tail -n 1 "$out/tape-tsan-told.log")"
else
    say "FAIL under the thread sanitizer, see $out/tape-tsan-told.log"; grep -m3 -A6 'WARNING: ThreadSanitizer' "$out/tape-tsan-told.log" || tail -n 5 "$out/tape-tsan-told.log"; status=1
fi
while IFS='|' read -r fault check what; do
    tape "$fault" "" "$out/tape-fault$fault"
    planted "$fault" "$check" "$what" "$out/tape-fault$fault.log" "$out/dualgain-host" "$out/tape-fault$fault/tape.component/Contents/MacOS/tape" "$vst3" "$check"
done <<FAULTS
25|saved-data|the plug-in's own data is left out of a save
26|saved-data|a loaded song's data never reaches the sound
27|saved-data|what the sound has taped never reaches a save
28|saved-data|the check sum of the data is not compared
29|saved-data|a block looks a second time for a loaded song's data, and finds the next song's
31|saved-data|single edits are read while a load writes its controls, and arrive before the song's data
38|saved-data|a sound never hears which unit it belongs to
39|saved-data|a sound hears which unit it belongs to only after its document
32|told|a unit with data of its own gets no clock, and its listeners never hear of a take
33|told|a unit closes while a call of the clock is still in it
34|told|the clock comes and tells the listeners nothing
35|told|the listeners are told with no take made
36|told|the render thread tells the listeners itself
37|told|the listeners of the state's name are not told
40|told|the listeners of the state are not told
42|told|a loaded song leaves the news of a take in the song before
FAULTS
# 30 is no fault: only the pause of 29, in which a load can send the next song.
# The block has looked once and keeps to what it saw.
tape 30 "" "$out/tape-pause"
if "$out/dualgain-host" "$out/tape-pause/tape.component/Contents/MacOS/tape" "$vst3" saved-data >"$out/tape-pause.log" 2>&1; then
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
(cd "$out/kit" && ORNG_AU_WORKSPACE="$out/fulltape-workspace" sh pkg/au/edge/component.sh fulltape org.example.fulltape "$out/fulltape-au") >"$out/fulltape-au.log" 2>&1 || { cat "$out/fulltape-au.log"; exit 1; }
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh fulltape org.example.fulltape "$out/fulltape-vst3") >"$out/fulltape-vst3.log" 2>&1 || { cat "$out/fulltape-vst3.log"; exit 1; }
if "$out/dualgain-host" "$out/fulltape-au/fulltape.component/Contents/MacOS/fulltape" "$out/fulltape-vst3/fulltape.vst3/Contents/MacOS/fulltape" >"$out/fulltape.log" 2>&1; then
    say "passes: $(grep 'state bytes' "$out/fulltape.log" | sed 's/^ *//')"
else
    say "FAIL with a full tape from the first block on, see $out/fulltape.log"; grep FAIL "$out/fulltape.log" | head -n 5; status=1
fi

say "== a second input: the plug-in of tests/side, which gives back what it hears there, and the kit's ducker"
export ORNG_AU_WORKSPACE="$out/kit-workspace"
side() { # package, fault number, sanitizer or nothing, new folder
    (cd "$out/kit" && ORNG_FAULT="$2" ORNG_AU_SANITIZE="$3" sh pkg/au/edge/component.sh "$1" "org.example.$1" "$4") >"$4.log" 2>&1 || { cat "$4.log"; exit 1; }
}
side listener 0 "" "$out/side-au"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh listener org.example.listener "$out/side-vst3") >"$out/side-vst3.log" 2>&1 || { cat "$out/side-vst3.log"; exit 1; }
vst3="$out/side-vst3/listener.vst3/Contents/MacOS/listener"
"$out/dualgain-host" "$out/side-au/listener.component/Contents/MacOS/listener" "$vst3" >"$out/side-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/side-plain.log"
grep -q 'heard sample for sample in blocks of' "$out/side-plain.log" || { say "FAIL the second input was not heard sample for sample, see $out/side-plain.log"; status=1; }
# The second input is pulled into buffers of the unit or of the host, and copied into the plug-in's list.
side listener 0 asan "$out/side-asan-unit"
clang $flags -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -DLINKED -I"$tests" \
    "$tests/host.c" "$out/dualgain-vst3.o" -Wl,-force_load,"$out/side-asan-unit/unit.a" $linked -o "$out/side-asan"
if ASAN_OPTIONS=$asan "$out/side-asan" linked "$vst3" >"$out/side-asan.log" 2>&1; then
    say "address sanitizer clean: $(tail -n 1 "$out/side-asan.log")"
else
    say "FAIL under the address sanitizer, see $out/side-asan.log"; tail -n 5 "$out/side-asan.log"; status=1
fi
side listener 0 tsan "$out/side-tsan-unit"
clang $flags -O1 -fsanitize=thread -DLINKED -I"$tests" "$tests/host.c" "$tests/atomics.c" "$out/dualgain-vst3-tsan.o" \
    -Wl,-force_load,"$out/side-tsan-unit/unit.a" $linked -o "$out/side-tsan"
if "$out/side-tsan" linked "$vst3" >"$out/side-tsan.log" 2>&1 && ! grep -q 'ThreadSanitizer' "$out/side-tsan.log"; then
    say "thread sanitizer clean: $(tail -n 1 "$out/side-tsan.log")"
else
    say "FAIL under the thread sanitizer, see $out/side-tsan.log"; grep -m3 -A6 'WARNING: ThreadSanitizer' "$out/side-tsan.log" || tail -n 5 "$out/side-tsan.log"; status=1
fi
while IFS='|' read -r fault check what; do
    side listener "$fault" "" "$out/side-fault$fault"
    planted "$fault" "$check" "$what" "$out/side-fault$fault.log" "$out/dualgain-host" "$out/side-fault$fault/listener.component/Contents/MacOS/listener" "$vst3" "$check"
done <<FAULTS
49|side|what was heard last stays when nothing is connected
50|side|both channels land on the left
51|side|what is no number gets in
15|side|a channel the host did not give keeps what lay there a block ago
FAULTS
# The ducker: every check of the host, and while the second input is loud its sound is clearly quieter.
side ducker 0 "" "$out/ducker-au"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh ducker org.example.ducker "$out/ducker-vst3") >"$out/ducker-vst3.log" 2>&1 || { cat "$out/ducker-vst3.log"; exit 1; }
"$out/dualgain-host" "$out/ducker-au/ducker.component/Contents/MacOS/ducker" "$out/ducker-vst3/ducker.vst3/Contents/MacOS/ducker" >"$out/ducker.log" 2>&1 || status=1
grep -v '^PASS' "$out/ducker.log" | grep -E 'FAIL|second called Sidechain'
quieter=$(sed -n 's/.*With it loud the sound is \([0-9.]*\) times.*/\1/p' "$out/ducker.log")
case "$quieter" in 0.[0-4]*) say "the ducker: all checks of the host, and $quieter times as loud while the second input is loud" ;;
    *) say "FAIL the ducker is '$quieter' times as loud while its second input is loud; less than half was expected, see $out/ducker.log"; status=1 ;; esac

say "== the song: the plug-in of tests/song, which says what the host tells of tempo, beat, bar and meter"
# Only the check 'song' runs on it. Without a song this plug-in is silent, and the other checks rightly
# call a silent plug-in a fault; the listener and the ducker above went through all of them.
side songteller 0 "" "$out/song-au"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh songteller org.example.songteller "$out/song-vst3") >"$out/song-vst3.log" 2>&1 || { cat "$out/song-vst3.log"; exit 1; }
vst3="$out/song-vst3/songteller.vst3/Contents/MacOS/songteller"
"$out/dualgain-host" "$out/song-au/songteller.component/Contents/MacOS/songteller" "$vst3" song >"$out/song-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/song-plain.log"
grep -q 'the beat for every sample' "$out/song-plain.log" || { say "FAIL the song was not heard, see $out/song-plain.log"; status=1; }
# The unit calls into the host from the render, and reads its answers out of memory of its own.
side songteller 0 asan "$out/song-asan-unit"
clang $flags -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -DLINKED -I"$tests" \
    "$tests/host.c" "$out/dualgain-vst3.o" -Wl,-force_load,"$out/song-asan-unit/unit.a" $linked -o "$out/song-asan"
if ASAN_OPTIONS=$asan "$out/song-asan" linked "$vst3" song >"$out/song-asan.log" 2>&1; then
    say "address sanitizer clean: $(tail -n 1 "$out/song-asan.log")"
else
    say "FAIL under the address sanitizer, see $out/song-asan.log"; tail -n 5 "$out/song-asan.log"; status=1
fi
while IFS='|' read -r fault check what; do
    side songteller "$fault" "" "$out/song-fault$fault"
    planted "$fault" "$check" "$what" "$out/song-fault$fault.log" "$out/dualgain-host" "$out/song-fault$fault/songteller.component/Contents/MacOS/songteller" "$vst3" "$check"
done <<FAULTS
52|song|the song that was told last stays when none is told
53|song|a tempo of 120 where the host said none
54|song|one beat is taken for two
FAULTS
# A plug-in that did not ask for the song costs the host no questions: check 'song' on the ducker says so.
grep -q 'and never asked' "$out/ducker.log" || { say "FAIL the ducker did not ask for the song and the host was asked all the same, see $out/ducker.log"; status=1; }

say "== notes going out: the plug-in of tests/notes, a unit for notes alone, and the kit's arpeggiator"
# The sender gives what comes in an octave higher, forgets every end, floods, or writes a list
# that cannot be, as its knob says. Only the check 'notes' runs on it: the other checks turn that
# knob through all its places and rightly call a refused block a fault. The arpeggiator below goes
# through all of them. Both are silent, and for a unit for notes alone the host asks for exactly that.
side sender 0 "" "$out/notes-au"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh sender org.example.sender "$out/notes-vst3") >"$out/notes-vst3.log" 2>&1 || { cat "$out/notes-vst3.log"; exit 1; }
vst3="$out/notes-vst3/sender.vst3/Contents/MacOS/sender"
test "$(plutil -extract AudioComponents.0.type raw "$out/notes-au/sender.component/Contents/Info.plist")" = aumi || { say "FAIL the sender is not a unit of type aumi"; status=1; }
"$out/dualgain-host" "$out/notes-au/sender.component/Contents/MacOS/sender" "$vst3" notes >"$out/notes-plain.log" 2>&1 || status=1
grep -v '^PASS' "$out/notes-plain.log"
grep -q 'notes going out: 1000 beginnings and 1000 ends' "$out/notes-plain.log" || { say "FAIL the notes were not followed one by one, see $out/notes-plain.log"; status=1; }
# The unit hands each note to the host out of memory of its own, from the render.
side sender 0 asan "$out/notes-asan-unit"
clang $flags -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -DLINKED -I"$tests" \
    "$tests/host.c" "$out/dualgain-vst3.o" -Wl,-force_load,"$out/notes-asan-unit/unit.a" $linked -o "$out/notes-asan"
if ASAN_OPTIONS=$asan "$out/notes-asan" linked "$vst3" notes >"$out/notes-asan.log" 2>&1; then
    say "address sanitizer clean: $(tail -n 1 "$out/notes-asan.log")"
else
    say "FAIL under the address sanitizer, see $out/notes-asan.log"; tail -n 5 "$out/notes-asan.log"; status=1
fi
while IFS='|' read -r fault check what; do
    side sender "$fault" "" "$out/notes-fault$fault"
    planted "$fault" "$check" "$what" "$out/notes-fault$fault.log" "$out/dualgain-host" "$out/notes-fault$fault/sender.component/Contents/MacOS/sender" "$vst3" "$check"
done <<FAULTS
55|notes|what was on at a stop or a reset never ends
56|notes|ends are lost
57|notes|every note lands at the start of its block
59|notes|a list with a row that cannot be is sent
60|notes|a refused block takes the end of a key with it, and the plug-in keeps the key
61|notes|a note that finds no room among those waiting for later blocks is dropped without a word
FAULTS
# The arpeggiator: every check of the host, and with three keys held it sends notes and leaves none on.
side arpeggiator 0 "" "$out/arp-au"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh arpeggiator org.example.arpeggiator "$out/arp-vst3") >"$out/arp-vst3.log" 2>&1 || { cat "$out/arp-vst3.log"; exit 1; }
"$out/dualgain-host" "$out/arp-au/arpeggiator.component/Contents/MacOS/arpeggiator" "$out/arp-vst3/arpeggiator.vst3/Contents/MacOS/arpeggiator" >"$out/arp.log" 2>&1 || status=1
grep -v '^PASS' "$out/arp.log" | grep -E 'FAIL|called Notes'
grep -q 'three keys held for two seconds, [1-9][0-9]* notes sent' "$out/arp.log" || { say "FAIL the arpeggiator sent no notes as an Audio Unit, see $out/arp.log"; status=1; }
# A plug-in that sends no notes has no output for them: check 'notes' on the ducker says so.
grep -q 'this plug-in sends no notes, and the unit has no output for them' "$out/ducker.log" || { say "FAIL the ducker sends no notes and the unit has an output for them all the same, see $out/ducker.log"; status=1; }

say "== an instrument whose sound comes out late: tests/late/latekey, twenty milliseconds behind its keys"
# At 48000 Hz that is 960 samples, more than a block: a key is heard only in the block after it.
# Every check of keys listens that much longer, and a reset has to clear what was still on its way out.
side latekey 0 "" "$out/latekey-au"
(cd "$out/kit" && sh pkg/vst3/edge/bundle.sh latekey org.example.latekey "$out/latekey-vst3") >"$out/latekey-vst3.log" 2>&1 || { cat "$out/latekey-vst3.log"; exit 1; }
vst3="$out/latekey-vst3/latekey.vst3/Contents/MacOS/latekey"
if "$out/dualgain-host" "$out/latekey-au/latekey.component/Contents/MacOS/latekey" "$vst3" >"$out/latekey.log" 2>&1 && grep -q 'at 48000 Hz: 960 samples late' "$out/latekey.log"; then
    say "a late instrument: every check of the host passes, $(grep -c '^PASS' "$out/latekey.log") of them, 960 samples late at 48000 Hz"
else
    say "FAIL the late instrument, see $out/latekey.log"; grep -E 'FAIL|samples late' "$out/latekey.log"; status=1
fi
while IFS='|' read -r fault check what; do
    side latekey "$fault" "" "$out/latekey-fault$fault"
    planted "$fault" "$check" "$what" "$out/latekey-fault$fault.log" "$out/dualgain-host" "$out/latekey-fault$fault/latekey.component/Contents/MacOS/latekey" "$vst3" "$check"
done <<FAULTS
58|after-reset|a reset leaves the plug-in's sound that was on its way out
FAULTS

say "== a product made with new.py, by a vendor with an ampersand"
unset ORNG_AU_WORKSPACE
# new.py wants a place outside this workspace, and the folder given above may lie inside it.
product=$(mktemp -d "${TMPDIR:-/tmp}/orng-au-product.XXXXXX")/mylevel
python3 -EsB new.py "$product" "My Level" "Smith & Sons" com.example.mylevel >"$out/product.log" 2>&1 || { cat "$out/product.log"; exit 1; }
if (cd "$product" && sh au.sh >"$out/product-au.log" 2>&1) && grep -q '^Same samples and the same saved bytes as the VST3.$' "$out/product-au.log"; then
    shown=$(plutil -extract AudioComponents.0.name raw "$product/build/mylevel.component/Contents/Info.plist")
    if test "$shown" = "Smith & Sons: My Level"; then
        say "sh au.sh passes in the new product ($product), and the system will show: $shown"
    else
        say "FAIL the new product's name is: $shown"; status=1
    fi
else
    say "FAIL sh au.sh in a product made with new.py, see $out/product-au.log"; tail -n 5 "$out/product-au.log"; status=1
fi
# A sandbox can keep macOS from loading any Audio Unit, as the default one of some coding
# agents does. Then nothing was tested, and sh au.sh has to say so: no success, and no word
# against the plug-in. A unit that is broken still has to fail, inside and outside.
closed='(version 1)(allow default)(deny mach-lookup (global-name "com.apple.audio.AudioComponentRegistrar"))'
if ! /usr/bin/sandbox-exec -p "$closed" /usr/bin/true 2>/dev/null; then
    say "not run: sh au.sh in a closed sandbox. These checks run in a sandbox already, and macOS allows no second."
else
    before=$(shasum "$product/build/mylevel.component/Contents/MacOS/mylevel" 2>/dev/null || true)
    answer=0
    (cd "$product" && /usr/bin/sandbox-exec -p "$closed" sh au.sh >"$out/product-closed.log" 2>&1 </dev/null) || answer=$?
    if test "$answer" = 3 && grep -q '^NOT TESTED' "$out/product-closed.log" && ! grep -q 'disagree\|Same samples' "$out/product-closed.log" &&
        test "$before" = "$(shasum "$product/build/mylevel.component/Contents/MacOS/mylevel" 2>/dev/null || true)"; then
        say "in a closed sandbox sh au.sh says NOT TESTED, ends with 3 and leaves the last unit alone"
    else
        say "FAIL sh au.sh in a closed sandbox, exit $answer, see $out/product-closed.log"; status=1
    fi
    answer=0
    /usr/bin/sandbox-exec -p "$closed" "$out/dualgain-host" "$out/dualgain-vst3/dualgain.vst3/Contents/MacOS/dualgain" "$out/dualgain-vst3/dualgain.vst3/Contents/MacOS/dualgain" >"$out/closed-broken.log" 2>&1 || answer=$?
    if test "$answer" = 2; then say "caught in a closed sandbox too: a program that is no Audio Unit"
    else say "FAIL a program that is no Audio Unit ends with $answer in a closed sandbox"; status=1; fi
fi
answer=0
(cd "$product" && ORNG_FAULT=1 sh au.sh >"$out/product-fault.log" 2>&1 </dev/null) || answer=$?
if test "$answer" = 1 && grep -q 'disagree' "$out/product-fault.log"; then say "caught by sh au.sh: every edit lands at the block start"
else say "FAIL sh au.sh with a planted fault, exit $answer, see $out/product-fault.log"; status=1; fi
# Most checks turn the first knob, some turn all. It may have any range, also one
# without 0 to 100 in it, and there may be 2 to 32 controls. In the last product
# another switch stands before the bypass.
cp "$product/starter/main.blood" "$out/plain.blood"
passed=0
while IFS='|' read -r name knobs switches first; do
    awk -v knobs="$knobs" -v switches="$switches" -v first="$first" '
        /Control; 3\]/ { sub(/Control; 3\]/, "Control; " (knobs + switches + 1) "]") }
        /^    orng\.vst3\.control\(100, / { print "    orng.vst3." first ","; next }
        /^    orng\.vst3\.control\(101, / {
            for (i = 2; i <= knobs; i++) printf "    orng.vst3.knob(%d, \"More %d\", -60.0, 0.0, -18.0, \"dB\", 1),\n", 199 + i, i
            for (i = 1; i <= switches; i++) printf "    orng.vst3.toggle(%d, \"Soft\", false),\n", 300 + i
            next
        }
        { gsub(/p\[1\]/, "p[0]"); print }' "$out/plain.blood" >"$product/starter/main.blood"
    count=$((knobs + switches + 1))
    if (cd "$product" && sh au.sh >"$out/product-$knobs.log" 2>&1 </dev/null) && grep -q "with $count controls" "$product"/build/unit.*/host.log; then
        say "sh au.sh passes with $count controls, the first $name"; passed=$((passed + 1))
    else
        say "FAIL with $count controls, the first $name, see $out/product-$knobs.log"; grep -m 3 'FAIL' "$out/product-$knobs.log" || true; status=1
    fi
done <<KNOBS
-60 to 0 dB|1|0|knob(100, "Left", -60.0, 0.0, -18.0, "dB", 1)
20 to 20000 Hz|5|0|knob_log(100, "Left", 20.0, 20000.0, 1000.0, "Hz", 0)
200 to 2000 ms|12|0|knob(100, "Left", 200.0, 2000.0, 500.0, "ms", 0)
-20 to 40 dB|30|1|knob(100, "Left", -20.0, 40.0, 0.0, "dB", 1)
KNOBS
if test "$passed" -ne 4; then status=1; fi
# A drum answers few keys, here one: the host has to find it. It may ignore the release of
# its key and ring for seconds. The oscillator of a synth may run on between keys (saw). One that
# never sounds has to fail.
while read -r key fade wave; do
    awk -v key="$key" -v fade="$fade" -v wave="$wave" '
        /^fn stereo\(/ {
            print "fn stereo(mut s: [f64], _f: orng.vst3.Frame, p: [f64], notes: [f64]) -> orng.vst3.Stereo {"
            print "    for i in 0..notes.len()/6 { if notes[i*6 + 1] > 0.0 && notes[i*6 + 2] == " key ".0 { s[0] = 1.0 } }"
            print "    s[0] = s[0]*" fade
            print "    s[1] = s[1] + 0.0137"
            print "    if s[1] >= 1.0 { s[1] = s[1] - 1.0 }"
            print "    let x = " (wave == "saw" ? "s[0]*s[1]" : "s[0]")
            print "    orng.vst3.Stereo { left: x*p[0], right: x*p[1] }"
            skip = 1; next
        }
        skip { if ($0 == "}") skip = 0; else next }
        { sub(/\.Effect/, ".Instrument"); print }' "$out/plain.blood" >"$product/starter/main.blood"
    answer=0
    (cd "$product" && sh au.sh >"$out/product-key$key-$fade.log" 2>&1 </dev/null) || answer=$?
    if test "$key" = 36 && test "$answer" = 0; then
        say "sh au.sh passes with an instrument that answers key 36 only, times $fade each sample, $wave"
    elif test "$key" = 200 && test "$answer" = 1 && grep -q 'the output is silent' "$out/product-key$key-$fade.log"; then
        say "caught: an instrument that never sounds"
    else
        say "FAIL with an instrument that answers key $key, exit $answer, see $out/product-key$key-$fade.log"; status=1
    fi
done <<DRUMS
36 0.999 saw
36 0.99995 flat
200 0.999 flat
DRUMS
# The project once more in the shape of show.py notes: as an effect that also sends notes, and as a plug-in for
# notes alone, which the system lists under another type.
for kind in Effect Notes; do
    python3 -EsB - "$out/plain.blood" "$product/starter/main.blood" "$kind" <<'SHAPE' || { say "FAIL show.py has no shape for notes that fits the new project"; status=1; continue; }
import sys
sys.dont_write_bytecode = True
sys.path.insert(0, ".")
import show
plain, main, kind = sys.argv[1:]
first = open(plain, encoding="utf-8").read()
start = first.index("fn stereo(")
other = first[:start] + show.examples()["notes"][2] + first[first.index("\n}\n", start) + 3:]
start = other.index('@export("orng_process_many")')
other = other[:start] + other[other.index("\n}\n", start) + 3:]
if "(mut out, .Effect," not in other: sys.exit(1)
open(main, "w", encoding="utf-8").write(other.replace("(mut out, .Effect,", "(mut out, ." + kind + ","))
SHAPE
    case $kind in Effect) type=aufx ;; *) type=aumi ;; esac
    answer=0
    (cd "$product" && sh au.sh >"$out/product-notes-$kind.log" 2>&1 </dev/null) || answer=$?
    listed=$(plutil -extract AudioComponents.0.type raw "$product/build/mylevel.component/Contents/Info.plist" 2>/dev/null || true)
    # Only the effect is told that it gets no keys as an Audio Unit.
    told=no; if grep -q 'sends notes and gets none' "$out/product-notes-$kind.log"; then told=yes; fi
    case $kind in Effect) want=yes ;; *) want=no ;; esac
    if test "$answer" = 0 && test "$listed" = "$type" && test "$told" = "$want" && grep -q 'not run: note for note at its sample' "$out/product-notes-$kind.log"; then
        say "sh au.sh passes with a project that sends notes, as .$kind: a unit of type $type with an output for notes"
    else
        say "FAIL sh au.sh with a project that sends notes, as .$kind: exit $answer, type '$listed', told that it gets no keys: $told, see $out/product-notes-$kind.log"; status=1
    fi
done
if test "$status" = 0; then say "ALL CHECKS PASS"; else say "SOME CHECKS FAILED, logs in $out"; fi
exit "$status"
