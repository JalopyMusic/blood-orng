# Blood ORNG • Make a VST3 audio plug-in on Mac, Windows or Linux

Blood ORNG is Jalopy Music’s open source framework for making VST3 audio plug-ins in the Blood language. Try it in your browser at https://bloodorng.com.

[![checks on Mac, Linux and Windows](https://github.com/JalopyMusic/blood-orng/actions/workflows/check.yml/badge.svg?branch=main)](https://github.com/JalopyMusic/blood-orng/actions/workflows/check.yml) [![code scanning of the C and Python files](https://github.com/JalopyMusic/blood-orng/actions/workflows/github-code-scanning/codeql/badge.svg?branch=main)](https://github.com/JalopyMusic/blood-orng/actions/workflows/github-code-scanning/codeql) [![MIT license](https://img.shields.io/github/license/JalopyMusic/blood-orng)](LICENSE)

Build **Dual Gain**, a stereo VST3 effect in [Blood](https://github.com/anomalyco/blood). It has one knob for each channel’s gain and a Bypass switch. The host draws the controls. The [starter](starter/main.blood) and libraries are [MIT licensed](LICENSE).

[Build script](build.sh) · [Audio Unit script](au.sh) · [CLAP script](clap.sh) · [Workspace](workspace.blood) · [Lockfile](package.lock) · [Offline host](check/main.blood) · [Agent guide](AGENTS.md) · [Working on the kit](KIT.md) · [Examples](examples) · [Roadmap](ROADMAP.md) · [Contributing](CONTRIBUTING.md)

## Make your own, alone or with a coding agent

You need no experience and no password. Tell your agent what you want to hear, or type it yourself. On an Apple silicon Mac with Command Line Tools or on x86_64 Linux:

```sh
git clone --branch v0.4.5 https://github.com/JalopyMusic/blood-orng.git && cd blood-orng
sh get.sh
python3 new.py ../mycomp "My Comp" "Your Name" com.yourname.mycomp
cd ../mycomp && sh build.sh
```

[`get.sh`](get.sh) puts Blood, and on Debian or Ubuntu also clang, into your home folder. [`build.sh`](build.sh) builds the plug-in, checks that its settings come back, then plays eight seconds of music through it. You get `build/hear/1-before.wav` and `2-after.wav`, matched by their ear-weighted average over the whole file, pauses included, a [picture](hear.sh) of what changed. [`sh next.sh`](next.sh) says how it gets into the music program on your computer. Nothing is sent anywhere and nothing opens by itself.

Knobs can speak their own units. `orng.vst3.knob(100, "Threshold", -60.0, 0.0, -18.0, "dB", 1)` shows −18 dB, and `orng.vst3.real(CONTROLS[0], p[0])` gives your sound code that same number. `knob_log` does times and frequencies.

On Windows the tools need a one-time setup, then `.\build.cmd` builds and checks. It writes the same two sounds and the picture. The list of music programs comes on Mac and Linux only. A build inside WSL makes a Linux plug-in, which Windows music programs do not load.

## Hear Glint on Windows 11 x64

[Set up Blood, Python and the Windows compiler tools](WINDOWS.md). From PowerShell in this repository, run `.\build.cmd --listen`. Play `build\listen\open.wav` or add `build\listen` to your DAW's VST3 scan folders. Rescan and play **Glint** on a MIDI track.

For Dual Gain or a project made with `new.py`, use `.\build.cmd` instead of `sh build.sh`. Add `--test` for the sound check.

## Build and reopen the VST3 on Apple silicon

Use an Apple silicon Mac with macOS 15 or later and Git. Install Apple’s Command Line Tools with `xcode-select --install` if needed. It returns at once and opens a window: click Install there and wait until it is done. Full Xcode also works.

Install [Blood 0.0.28](https://github.com/anomalyco/blood/releases/tag/v0.0.28) from Terminal. These commands download the Apple silicon release, check its SHA-256 and unpack it in a new directory. Keep the entire directory together so `blood` can find `std-store` and its license files.

```sh
kit="$HOME/blood-0.0.28"
mkdir "$kit" &&
curl -fsSL https://github.com/anomalyco/blood/releases/download/v0.0.28/blood-0.0.28-macos-arm64.tar.gz -o "$kit/blood.tar.gz" &&
(cd "$kit" && echo '67037f4b13d6e8eacfd9f320dac2a02f9f6fe393263bed06d02ba281db2d9ee1  blood.tar.gz' | shasum -a 256 -c - && tar xzf blood.tar.gz) &&
export PATH="$kit:$PATH" && blood --version
```

In a new terminal, run `export PATH="$HOME/blood-0.0.28:$PATH"` again. If you already have the full release, put its directory first on PATH and check that `blood --version` starts with `blood 0.0.28`.

Run this command in an empty directory.

```sh
git clone https://github.com/JalopyMusic/blood-orng.git && cd blood-orng && sh build.sh
```

The result is **`build/dualgain.vst3`**. Rebuild with `sh build.sh`. Each run stages a fresh bundle under `build/`, signs it locally with an ad hoc signature and verifies it. The build works offline after cloning. It installs nothing and opens no audio device.

To hear the effect on Mac, copy the whole `build/dualgain.vst3` bundle into `~/Library/Audio/Plug-Ins/VST3/`, rescan plug-ins in your DAW and add Dual Gain to a stereo track.

Look for these two lines before the bundle path.

```text
Saved the first two controls at 25% and 75% at 48 kHz.
Reopened at 96 kHz. Controls and saved bytes match.
```

The offline host scans the factory, loads the effect and moves one control at a time at 48 kHz. It saves the component state to `build/run.*/settings.bin` and exits. A second process loads that file at 96 kHz, checks both values **before and after** processing and saves the same bytes again. Only load trusted bundles. The host runs native code in its own process.

This checks offline recall. A DAW project, automation recording and a custom editor need separate tests. The signature is for local use. To give a plug-in to somebody else or to sell it, see [SELLING.md](SELLING.md).

### Build for Intel and Apple silicon

On the same Apple silicon build machine, run:

```sh
sh build.sh --universal --test
sh examples/listen.sh --universal
```

Each VST3 contains both architectures in one file. Copy the entire bundle. The plain build makes an Apple silicon plug-in. An Intel Mac can run the universal plug-in, but Blood 0.0.28 has no native Intel Mac compiler. If you sign for other people, sign the bundle.

To move a project made with an earlier `new.py` to this kit, make a new project in another place with this kit's `new.py`. Give it the same folder name, title, company and identifier, and the same `--maker` if you gave one: a DAW takes an Audio Unit with another maker code for another plug-in. Then replace its `starter` and `check` folders with yours. They hold your sound and both IDs, so a DAW opens old songs with the new build. Do not copy the old `pkg` folder. Packages you added yourself go along and into `members` in `workspace.blood`. If the build stops with a message about `allow_ffi`, write `Dep { name: "orng.vst3", allow_ffi: true }` in `starter/package.blood`.

The Mac plug-ins target macOS 13. We tested Dual Gain, Glint and Stairwell on Intel macOS 26.6.2 and on Apple silicon macOS 13.7.4, 14.8.7 and 26.6.2, the first two in virtual Macs. The two architectures exchanged saved state and produced identical audio. In the virtual Mac with macOS 14.8.7, small test programs also opened the compressor, drum and patch page VST3 plug-ins that `new.py` makes with 0.3.0, turned every knob and pressed every drum pad in their windows, played them, saved them and opened the saved state again. Sound and saved bytes were the same as on 26.6.2. The boxes and cables of the patch page were not moved, and no DAW ran there. We checked system imports against the 13.1 SDK. **We have not run them on an Intel Mac with macOS 13.** The [private wait functions](pkg/vst3/exporter/wait.c) use pthreads where the system lacks the macOS 14.4 calls Blood uses. Keep `allow_ffi: true` on the exporter dependency.

One real-time limitation remains. On both architectures, the first call to Blood on a fresh audio thread allocated 1,712 bytes for thread-local storage. We measured no heap calls in the next 10,000 blocks at 64 or 128 frames. A DAW can change threads.

On Apple silicon, `sh check.sh` builds universal plug-ins and prints a transfer folder. Copy that folder to an Intel Mac you trust and run `sh run.sh` inside it. Copy the resulting `x86_64` folder back into the original transfer folder and run `sh run.sh` there. This compares the state packets and WAV files in both directions. The check uses no network. It reports Intel as untested until you run the Intel step.

## Build and reopen the VST3 on Linux

Use Git, Clang 16 or newer, LLD and the standard C development files. On Ubuntu 24.04 or newer that is `sudo apt install git curl clang lld libc6-dev`. These commands download Blood 0.0.28 for x86_64 or arm64, check its SHA-256 and unpack it in a new directory.

```sh
kit="$HOME/blood-0.0.28"
case "$(uname -m)" in
    x86_64) file=blood-0.0.28-linux-x86_64.tar.gz sum=6722f48ec0407017595c0539682077132385607710f1657e3766884a6483365b ;;
    aarch64) file=blood-0.0.28-linux-arm64.tar.gz sum=657610f36a2c0b04148a651f2f1308f58ef304e11f2991a4b7e0ad2207db1bce ;;
esac
mkdir "$kit" &&
curl -fsSL "https://github.com/anomalyco/blood/releases/download/v0.0.28/$file" -o "$kit/blood.tar.gz" &&
(cd "$kit" && echo "$sum  blood.tar.gz" | sha256sum -c - && tar xzf blood.tar.gz) &&
export PATH="$kit:$PATH" && blood --version
```

Run the same clone command as above, or `sh build.sh` in an existing checkout.

The same two processes check recall. The bundle contains `Contents/x86_64-linux/dualgain.so`, or `aarch64-linux` on arm64. The x86_64 file also runs on processors without AVX. To build it you need one with AVX2, because Blood does. To use it in a DAW, copy the whole `build/dualgain.vst3` directory to `~/.vst3/` and rescan.

For a trusted bundle on a Mac or x86_64 Linux, run `sh check.sh --vst3 build/dualgain.vst3` from this checkout. It needs two external validators and opens REAPER if found. Use `--no-reaper` to skip the DAW. See the [setup, failure example and Mac and Linux results](tools/check-vst3/README.md).

## Build an Audio Unit

Logic Pro and GarageBand load Audio Units, not VST3. The same starter builds as one.

```sh
sh au.sh
```

The result is **`build/dualgain.component`**, an Audio Unit (version 2) made from the same `starter/main.blood`, signed locally like the VST3. The part that talks to the host is Blood too ([`pkg/au/edge`](pkg/au/edge)): there is no C in the unit. It runs from macOS 13 like the VST3, and `sh au.sh --universal` makes one file for Apple silicon and Intel Macs. Look for this line before the bundle path.

```text
Same samples and the same saved bytes as the VST3.
```

A [small host](tests/au/host.c) calls the unit through Apple's own functions, with the VST3 beside it. Both get the same input and the same knob moves in blocks of changing size, and every output sample has to be equal. A state saved by one has to open in the other and come back as the same bytes. It opens no window and no audio device.

To use it, copy the whole bundle to `~/Library/Audio/Plug-Ins/Components/` and rescan in your DAW. The script prints the line for Apple's own validator, `auval`.

| The host sees | Where it comes from |
| --- | --- |
| An effect or an instrument | `describe` in `starter/main.blood` |
| Maker `OrnG` and four characters for the plug-in | `maker` in `au.sh`. `new.py` makes yours from the vendor name, or takes `--maker Abcd`. The four characters come from the class ID, so they stay the same across builds |
| One parameter for each control, with the VST3 parameter ID | A knob made with `knob` speaks in its own unit, -18 for -18 dB, with the same range as in the VST3. A plain control runs from 0 to 100, a switch is 0 or 1. Bypass is also the host's own bypass |
| Saved state | The same bytes as the VST3 state, inside Apple's preset dictionary. Data of your plug-in's own, a recording for one, is in them: a song moves between the two formats with it |

A change that the host sends with a position inside a block lands on that sample, and a scheduled ramp is a straight line. A knob with a bent scale (`knob_log`) tells the host that it cannot ramp: a host ramps in hertz, the knob moves in octaves. REAPER 7.86 also moves such a knob evenly in hertz as an Audio Unit, where it moves the VST3 evenly in octaves; the number it shows is right in both. How exact recorded automation is then depends on the host: REAPER 7.86 gives an Audio Unit one value at the start of each block, where its VST3 gets positions inside the block. So in REAPER a drawn line reaches the Audio Unit as small stairs. `orng.vst3.eased` in your sound function makes a slope of them.

**What we tried.** Apple's `auval -strict` passes, and REAPER 7.86 on macOS 15.7 finds the unit, plays it and brings the knobs back after reopening. **Logic Pro and GarageBand have not been tried yet.** If you have one of them, a row in [HOSTS.md](HOSTS.md) is the most useful thing you can send us.

On an Intel Mac with macOS 26.6.2 the three universal Audio Units gave the same samples and saved bytes as their VST3 in the small host. **`auval` and a DAW have not run there:** both ran the Apple silicon half on macOS 15.7 only.

Not there yet: your own window inside the Audio Unit (the host shows its controls, so pads that you play in the window are VST3 only for now). `sh pack.sh` packs and signs both formats for other people's Macs, see [SELLING.md](SELLING.md).

`sh tests/au/run.sh /absolute/new/folder` checks all three plug-ins of this repository as Audio Units, also under Blood's address and thread sanitizers and with faults planted on purpose, runs the Intel half of the starter through Rosetta if the Mac has it, checks knobs in dB and Hz against the VST3 and a late plug-in's delay with Bypass on and off, and builds a product with `new.py` to try `sh au.sh` there. It needs about ten minutes.

**See what your DAW sends.** `ORNG_AU_TRACE=1 sh pkg/au/edge/component.sh dualgain music.jalopy.orng.dualgain /absolute/new/folder` makes a unit that notes every block, parameter change and key. When the DAW closes it, the list is written to `orng-au-trace-PID.tsv` in your temporary folder (`echo $TMPDIR`), and `python3 tests/au/trace.py FILE` sums it up. Use it to find out how a host automates. Do not give a trace build to anyone else.

## Build a CLAP plug-in

Bitwig Studio, REAPER and others load CLAP plug-ins. The same starter builds as one, on a Mac, on Linux and on Windows.

```sh
sh clap.sh
```

On Windows, from PowerShell in this repository, it is `.\build.cmd --clap`.

The result is **`build/dualgain.clap`**, made from the same `starter/main.blood`. On a Mac it is a bundle, signed locally like the VST3, from macOS 13, and `sh clap.sh --universal` makes it for Apple silicon and Intel Macs. On Linux and on Windows it is one file, with its licenses in `build/dualgain.clap.licenses` beside it. The part that talks to the host is Blood ([`pkg/clap/edge`](pkg/clap/edge)). A CLAP host looks one record up by name, and Blood exports functions only, so that record is under fifty lines of C ([`entry.c`](pkg/clap/edge/entry.c)). Look for this line before the path:

```text
Same samples and the same saved bytes as the VST3.
```

A [small host](tests/clap/host.c) calls the plug-in through CLAP's own records, with the VST3 beside it. Both get the same input, the same knob moves and the same notes in blocks of changing size, and every output sample has to be equal. A song saved by one has to open in the other and come back as the same bytes. It opens no window and no audio device.

To use it, copy it to `~/Library/Audio/Plug-Ins/CLAP/` on a Mac, `~/.clap/` on Linux or `%COMMONPROGRAMFILES%\CLAP` on Windows and rescan in your DAW.

| The host sees | Where it comes from |
| --- | --- |
| An effect or an instrument, by the identifier of your project | `describe` in `starter/main.blood`, and `bundle_id` in `clap.sh` |
| One parameter for each control, with the VST3 parameter ID | Every parameter runs from 0 to 1, as in the VST3, so a recorded curve moves the knob the same way in both. Its text is the knob's own: `-18.0 dB`. Bypass is marked as the bypass |
| Changes inside a block | A change lands on the sample the host names |
| Notes, for an instrument | CLAP's own note events or MIDI bytes. A release ends the notes it names: one key, one note by the host's number for it, or every key |
| Saved state | The same bytes as the VST3 state. Data of your plug-in's own, a recording for one, is in them: a song moves between the formats with it |

**What we tried.** [clap-validator](https://github.com/free-audio/clap-validator) 0.4.1 passes for Dual Gain, Glint and Stairwell on macOS 26.6 on Apple silicon and on Ubuntu 26.04 on x86_64. Its tests that do not apply are skipped: 64-bit sound, preset lists, notes into an effect. On Linux on x86_64 it still warns for Dual Gain that sound far too small to hear takes longer to work out. Such numbers count as zero while a block runs, and our own timing of the same blocks finds no difference; we have not found what the warning measures. On Windows on x64 the small host passes for Dual Gain, Glint, Stairwell and a tape recorder that keeps its recording in the song; clap-validator has not run there. REAPER 7.86 on a Mac automated Record on the tape recorder of `tests/doc` as a CLAP plug-in and reopened the song with the take intact. **We have not tried knobs by hand or a Windows or Linux DAW.** If you have Bitwig Studio or REAPER, a row in [HOSTS.md](HOSTS.md) is the most useful thing you can send us.

Not there yet: your own window (the host shows its controls), modulation and expression for single notes, and signing for other people's Macs.

`sh tests/clap/run.sh /absolute/new/folder` checks all three plug-ins of this repository as CLAP plug-ins, also under Blood's address and thread sanitizers and with thirty-three faults planted on purpose, each of which has to be caught.

## Change the gain

Open [`starter/main.blood`](starter/main.blood). In `stereo`, change `f.left * (2.0 * p[0])` to `f.left * (1.0 * p[0])`. Run `sh build.sh` again. The left channel now has half its previous gain. The build checks that the controls survive reopening, so you can change the sound freely.

**Optional sound test** — Run `sh build.sh --test` to compare the output with [`check/sound.blood`](check/sound.blood). The original effect passes input (0.75, −0.25) unchanged at 50%. Moving Left to 25% gives (0.375, −0.25). Moving Right to 75% then gives (0.375, −0.375). The test checks both stereo frames, reopened sound and all 32 frames of the bypass fade.

After the edit above, the optional test reports `Default sound changed at sample 0. Expected 0.75, got 0.375.` The bundle has already built and reopened. For your own sound, set the expected samples in `DEFAULT`, `LEFT` and `BOTH`. The bypass test uses those same values. Restore the original line to start the next example with Dual Gain.

## Start your own effect

With Python 3.9 or later, run these commands from the repository root. Choose a new sibling directory, display name, vendor and reverse-domain bundle ID. Use a lowercase Blood package name for the directory.

```sh
python3 new.py ../mylevel "My Level" "Example Audio" com.example.mylevel
cd ../mylevel
sh build.sh
```

You now have an independent workspace and `build/mylevel.vst3`. The [copy tool](new.py) gives each new effect two fresh class IDs. Keep both IDs and the parameter IDs stable across updates so hosts can find saved projects. Rebuild the same workspace to update it.

Add `--from one-knob` to start with a single Mix knob, `--from stairwell` to start from the echo below, or `--from patchbay` for an effect with a [patch page](#a-patch-page-with-cables) as its window. Add `--look enamel`, `cream`, `print`, `poster` or `device` to start from a compressor with a [finished window](pkg/looks). `--from pads`, with or without `--look`, starts from a drum instrument with eight pads you can play in its window. `--from keys` starts from a synth with eight voices, a keyboard in its window, MPE and an echo in time with the song; it builds as a VST3, the Audio Unit and CLAP do not take this kind of instrument yet.

For the same drums with a [local web editor](pkg/web) in a Mac VST3, use `--from web-pads`. Run `sh build.sh` in the generated project. Its `AGENTS.md` explains how the pads, four knobs and display work.

- Edit `stereo` in `starter/main.blood` for DSP. The two normalized gains are `p[0]` and `p[1]`.
- Set `DISPLAY` in `starter/main.blood` for the unit label and decimal places (0–6) on the 0–100 scale. The host shows whole numbers without a fraction. Rounding affects only the text.
- Edit `CONTROLS` there for host labels. Left, Right and Bypass have IDs 100, 101 and 102. Adding or removing parameters needs a state migration.
- The offline check edits every writable continuous control. Every switch, the Bypass too, goes to its other position in a second saved state. Keep at least one knob and a Bypass switch. The [sound test](check/sound.blood) belongs to your effect. Adapt its edits and expected samples to your design.
- [Exporter](pkg/vst3/exporter) handles controls, automation, bypass and state. The [edge](pkg/vst3/edge) is what a DAW talks to: factory, processor, controller and window, in Blood like the rest. A plug-in that draws no window of its own gets none, and the host shows its controls. [bundle.sh](pkg/vst3/edge/bundle.sh), or [windows.py](windows.py) on Windows, joins your package and the edge into one program.
- The [offline host library](pkg/vst3/host) is Blood. It loads plug-ins through CoreFoundation on Mac, `LoadLibraryExW` on Windows and `dlopen` on Linux. [calls.c](pkg/vst3/host/calls.c) holds one line of C for each kind of call into a plug-in, which Blood does not yet let a downloaded package make by itself. The edge has its own [record layouts](pkg/vst3/edge/steinberg.blood). No separate VST SDK download is needed. If you already have [Steinberg’s validator](https://github.com/steinbergmedia/vst3sdk), run `validator -e "$PWD/build/dualgain.vst3"` from the original checkout.

### Start with one knob

```sh
python3 new.py ../fold "Fold" "Example Audio" com.example.fold --from one-knob
cd ../fold
sh build.sh --test
```

**Mix** goes from the untouched stereo sound at 0% to mono at 100%, so you hear what disappears when the two channels are added. To try your own effect, replace `wet` in `starter/main.blood` and set `MIXED` in `check/sound.blood` to what you expect at 25%. For example, return the two channels in reverse order and expect `[0.5, 0.0, -0.34375, -0.03125]`. If your effect delays the sound, delay the untouched signal by the same amount.

### Build quickly while you try things

`sh build.sh --build-only`, or `.\build.cmd --build-only` on Windows, builds the plug-in and does not check that its controls survive saving. It writes to `build/preview`, so the last checked plug-in in `build` stays as it is. The quick one carries a file `NOT-CHECKED.txt` inside. Before you give a plug-in to anybody, run the build without that option.

### Hear from the host

A plug-in may also export these. Without them nothing changes.

- `orng_made(host: [u8]) -> u64` and `orng_gone(made: u64)` go together. Each processor calls the first once when it begins, with the name of the host in UTF-8, or nothing if the host has none. The second gets your number back when the processor ends, once, also in a host that forgets to say so. `orng_made` runs on the main thread. `orng_gone` runs on the thread that lets go of the last hold.
- `orng_join_sound(made: u64, memory: u64)` and `orng_join_window(made: u64, window: u64)`, both or neither, bring the number from `orng_made` to your sound and to your window, so that the two can share one thing of yours. They need `orng_made` and `orng_gone`.
  - The sound gets it on the main thread after every `orng_open` or `orng_inst_open`, before a document and before its first block. The window gets it on its own thread as soon as its half has found the processor. That can be with a later picture, or never, in a host that keeps the halves apart: a window has to work without it.
  - Either can come again with a new number, when the host ends a processor and begins it anew, or puts another one under the window. Then the old number is over.
  - Count the holders yourself: one more in a join, one fewer in `orng_close` or `orng_inst_close` and in `orng_window_close`. `orng_gone` gives back only what `orng_made` took, your sound and your window may still have theirs. No join brings a number whose `orng_gone` has begun.
  - `orng_join_window` runs under the lock that window and processor share. Only count there: do not wait, do not clean up, and do not call `document`, `edit`, `undo`, `redo` or `steps`, they would wait for that lock for ever. A `WINDOW_FRAME` follows with the next picture. Let go of an old number there.
  - The Audio Unit and the CLAP plug-in call `orng_made` and `orng_gone`, once each: when the unit or the plug-in is made and when it is closed. A new rate in between is neither. The CLAP plug-in passes the host's name on; an Audio Unit has none to give at that time, so the name is empty there. They bring that number to each sound they open with `orng_join_sound`, before its document. `orng_join_window` never comes there: the window is the host's.
- `orng_let_go(made: u64, control: u32, value: f64)` comes when a hand or a key has finished a change in your window and the host took it. It names the control by its ID. Automation, presets and a refused change do not call it. It needs `orng_made` and `orng_gone`.

The kit does nothing with any of this and sends nothing anywhere.

## Hear two plug-ins together

```sh
sh examples/listen.sh
```

This builds two more plug-ins, plays a tune through both and writes `build/listen/open.wav`, twelve seconds long. No audio device is opened. The bundles are beside the WAV.

To hear them play something of yours, add a MIDI file: `sh examples/listen.sh YOUR.mid`. Every track and channel goes to Glint, which plays one note at a time.

- [Glint](examples/glint) is a small synthesizer with one Brightness knob. On Mac and Windows it draws its own window. [Duet](examples/duet) has two knobs in one.
- [Stairwell](examples/stairwell) is an echo that crosses from side to side in a reverberant room. It has Time, Repeats, Stairs and Mix.
- [Ducker](examples/ducker) listens to another track through a second input and makes room for it.
- [Arpeggiator](examples/arpeggiator) turns a held chord into single notes, in time with the song, and sends them to the instrument behind it.
- [listen](examples/listen) is the program that hosts them. Change the notes in `tune` or the knob values in `main` and run it again.

The first process turns the knobs, saves them and plays in blocks of 480 samples. The second has only the saved files and plays in blocks of 64. The script fails unless both WAVs hold the same bytes.

## Use the sound library

[`orng.sound`](pkg/sound) has filters, oscillators, echoes, rooms, a phaser, a drive stage, a fast Fourier transform (FFT), a spectrum analyser and a convolver. `python3 show.py` lists them, and `python3 show.py Split` shows one with its functions and a short example that runs. Projects made with `new.py` have both, and `starter/package.blood` there already names the library.

**A real room or a guitar cabinet.** `orng.sound.Convolver` plays your sound through an impulse response, the recorded answer of a church, a speaker or a spring. The answer to a sample already holds that sample, so nothing is late and there is nothing to report. Use one for each side, built in `orng_open`, and send the recording through `orng.sound.resampled` when it was made at another sample rate. The kit does not read WAV files for you.

| One side at 48 kHz, on an M2 Ultra | Blocks of 16 | 64 | 128 | Memory |
|---|---|---|---|---|
| Cabinet, 2,048 samples | 1.8 µs | 5.3 µs | 10 µs | 0.14 MB |
| Room, 3 seconds | 3.2 µs | 11.5 µs | 21 µs | 5 MB |
| Church, 10 seconds | 5.5 µs | 18.5 µs | 36 µs | 16 MB |

For each block position in the 4,096-sample cycle we took the median of 31 runs. The table shows the largest of those medians. The mean is close to it, because the work for long rooms is shared out in portions of 16 samples. A block of 64 lasts 1,333 µs. A laptop with an Intel i7-9750H needs up to twice as long. At 96 kHz a church needs twice the memory. All of it is asked for in `orng_open`.

**An analyser in your window.** Keep an `orng.sound.Spectrum` with your sound, give it each sample, and let `orng_meters` return `seen.read(mut out)`. The window of an effect gets up to 32 readings, which is room for the 31 third octaves. Each shows the strongest tone in it, so noise reads lower than on a level meter. If all 31 entries of `live` are zero, draw the curve at rest. Otherwise draw each band at `1.0 + live[i]/120.0`, with 0 dB at full height. Measured at ten sample rates from 8 to 192 kHz, a new tone of 1 kHz is within 6 dB after 0.08 s at most, and one of 25 Hz after 0.4 s: below 300 Hz it takes a longer look to tell 25 Hz from 31.5. A tone just under half the sample rate can take longer and read low. On an M-series Mac it takes about 0.3 % of the time there is at 48 kHz.

A plug-in gets 256 numbers of memory, set to zero whenever the host stops it. That is enough for a filter. An echo needs more, and Stairwell shows how to keep it.

1. Put your sound objects in one struct.
2. Export `orng_open`, which builds the struct and returns `orng.vst3.hold(...)`. The host calls it before playback, never during a block, so it may allocate.
3. Export `orng_clear` to silence the struct when playback stops and `orng_close` to free it. An instrument is also cleared after a block that was refused, because the end of a note may have been in it: forget the held keys there too.
4. Export `orng_process_held` in place of `orng_process_many`. It calls `orng.vst3.render_held` with your function, which receives the struct.

Export `orng_tail` as well if the sound rings on after the input ends.

Some sound comes out late: the drive stage by 108 samples as `Drive.new()`, 116 as `Drive.studio()` and 212 as `Drive.master()` or `Drive.offline()`, a `Crossover` by its radius, anything that looks ahead. Export `orng_latency` and return the delay of the whole effect in samples at that rate, one second at most. `Drive` and `Crossover` both have `latency()`. If the sound runs through one after the other, add them up. The music program moves the other tracks to match. The kit then does the switching off: it keeps the untouched sound back for just as long and fades over to it, so your own function never sees Bypass switched on. An Audio Unit tells the same number, in seconds as its hosts want it. The build measures an effect at four rates and says so when the sound clearly comes out at another place than told. It cannot tell a delay from an echo that is meant, and it does not measure an instrument.

```blood
@export("orng_latency")
pub fn latency(_rate: f64) -> u32 { orng.sound.Drive.new().latency().to_u32() }
```

An echo that dies away ends in numbers far too small to hear, and Intel and AMD processors are slow with them. While your sound runs they count as zero, on every system, as a VST3, as an Audio Unit and as a CLAP plug-in. You need no code of your own for that.

### Listen to another track

A kick drum that makes room for itself in the bass needs an effect with a second input. Export `orng_wants` and return `orng.vst3.SIDE`, and export `orng_block` in place of `orng_process_held`. It calls `orng.vst3.render_block`, and your function gets a `Block` as its last argument: `b.side.left`, `b.side.right` and `b.side.on`. `python3 show.py side` prints all of it, and [Ducker](examples/ducker) is such an effect.

The music program shows the input as Sidechain. While nothing is connected `on` is false and both sides are 0. CLAP has no word for that: there a music program may send silence, and then `on` is true. A track with one channel is given on both sides.

### Follow the song's tempo

An echo or a tremolo in time needs the tempo. Return `orng.vst3.SONG` from `orng_wants`, or `orng.vst3.SIDE | orng.vst3.SONG` for both, and your `Block` has `b.song`: `tempo`, `beat`, `bar`, `upper` and `lower`, and whether it `plays`. While the song plays and the host tells both tempo and beat, `beat` moves on with every sample. `python3 show.py song` prints a tremolo that does it.

Not every music program tells everything. What it leaves out is 0, and `has_tempo`, `has_beat`, `has_bar` or `has_meter` is false. The kit never makes up 120: you choose what your sound does then. A program may also tell the tempo and not the beat. Then count one yourself from `b.song.tempo` and `f.rate`. In an Audio Unit host that does not say whether the song plays, it counts as standing.

### Send notes

An arpeggiator or a chord maker sends notes on to the next plug-in. Return `orng.vst3.NOTES` from `orng_wants`, with the others if you need them, and your `Block` has three calls: `b.next_note()` gives the notes that come in at this sample, `b.on(channel, key, velocity)` begins one and `b.off(channel, key)` ends it. `python3 show.py notes` prints an example, and [Arpeggiator](examples/arpeggiator) is a whole one. In `describe` write `.Notes` in place of `.Effect` for a plug-in that has no sound of its own.

The kit keeps account of what is on. A key that begins twice ends first, an end without a beginning is not sent, and when Bypass goes on everything ends at that sample. A `.Notes` plug-in that is switched off lets the incoming notes through. As an Audio Unit a `.Notes` plug-in is listed among the MIDI plug-ins, and an `.Effect` that sends notes gets none itself: there a music program plays keys only into instruments and `.Notes` plug-ins.

A note that sounds when the music program stops the plug-in ends in the first block after it. No format can send one in between: until then the program's own "all notes off" has to do it.

When a block is refused, because it breaks a rule or because your function returned 0, everything that is on ends and `orng_clear` is called, once before the next block: the end of a held key may have been lost with it. A music program that takes no more notes is asked once for each: it may miss a new note, and an end comes first in the next block.

### Save data of your own in the song

The controls are saved for you. A recording, a pattern or a list of clips is yours: export the eleven `orng_doc_` functions, all or none, beside `orng_open`. Your data is a document: a number you give out, 0 for the empty one. A document never changes once it is made, and you count who holds it.

Off the sound thread:

- `orng_doc_begin(size: u64) -> u64`, `orng_doc_feed(loader: u64, data: [u8]) -> i32` and `orng_doc_end(loader: u64, keep: i32) -> u64` make a document from the bytes in a song. The size comes from a file that somebody may have damaged: answer 0 to refuse it. With `keep` 0 the song did not fit: free what you built and answer 0.
- `orng_doc_size(doc: u64) -> u64` and `orng_doc_read(doc: u64, offset: u64, mut out: [u8]) -> u64` give the bytes to a save.
- `orng_doc_hold(doc: u64) -> u64` counts one more holder, `orng_doc_drop(doc: u64)` one fewer. Free it at none.
- `orng_doc_seal(memory: u64) -> u64` comes when the sound has stopped or is about to be closed. Finish what is unfinished, a take that was still running for one, and answer like `orng_doc_made`. It may wait for a disk.

On the sound thread, so without asking for memory, freeing or waiting:

- `orng_doc_use(memory: u64, doc: u64) -> u64` brings a loaded document, once, in the same block as that song's controls. Answer with one document you no longer need: the one before, `doc` itself if you keep your own, or 0. It is dropped for you on another thread.
- `orng_doc_made(memory: u64) -> u64` is asked after each block: a document you made since, counted once more for its new holder, or 0.
- `orng_doc_back(memory: u64, doc: u64)` returns one of those that a newer one overtook before anybody read it.

`memory` is what `orng_open` returned. The newest document is kept beside your sound and not inside it. So a save waits for no block, a new sample rate keeps the document, and one load is one step. [`tests/doc/tape`](tests/doc/tape/main.blood) is a small tape recorder that does all of this, and the top of [`pkg/vst3/edge/saved.blood`](pkg/vst3/edge/saved.blood) has the bytes in the song.

### Change it in your window, with steps back and forward

A plug-in that owns its window (`orng_window_open` and the rest, below) can change its document there. Export three more functions, all or none, beside the eleven:

- `orng_doc_edit(doc: u64, rows: [u64]) -> u64`, off the sound thread: a new document, which is `doc` with one gesture done to it. The rows are numbers of your own that say what the gesture came to ("clip 7 starts at bar 12"), not the way there. Answer 0 to refuse the gesture, and nothing changes. `doc` is 0 for the empty document.
- `orng_doc_rows(memory: u64, rows: [u64])`, on the sound thread before a block: the same rows, for your sound to do the same to what it plays. Do not hand the result out with `orng_doc_made`, the edge has it already.
- `orng_doc_steps() -> u32` says how many documents the edge may keep for steps back and forward, 64 at most. With the current one it holds one more than that.

In the window `data` is the number that `orng_window_open` was given. These need `provide { orng.vst3.Saved }`:

- `orng.vst3.document(data)` is the document as it is now. It stays good until you ask again or the window closes.
- `orng.vst3.edit(data, rows)` is one gesture from its begin to its end: one call, one step. The next save has it at once, and your sound gets the rows before its next block. Up to 4096 numbers. False means refused, by you, or because eight megabytes of rows still wait for a sound that runs no blocks.
- `orng.vst3.undo(data)` and `orng.vst3.redo(data)` step back and forward, and `orng.vst3.steps(data)` counts the steps each way, for two buttons. Which keys do it is yours to say: a host's own undo does not reach a plug-in's data in VST3.
- The event `WINDOW_DATA` tells the window that the document is another one: after a step, a loaded song, or something your sound made. Ask `document(data)` again. Your own `edit` brings no such event. Edits of controls in the answer to it do not count, as with a value the host set: a song that was only opened would count as changed.
- With the eleven names alone, without these three, a window still gets `data`: `document(data)` reads, `WINDOW_DATA` comes for a loaded song and for what your sound made, and the host hears of the latter. `edit`, `undo` and `redo` answer false.

What happens around it:

- A step back or forward goes to your sound whole, with `orng_doc_use`, as a loaded song does. It can be a document your sound made itself and still holds.
- What your sound makes is a step too. If it made it before a gesture reached it, the edge does the gesture to it with `orng_doc_edit`, and your sound gets the rows as always. If it made it before a step back reached it, it becomes the last step forward, so it is not lost.
- A loaded song begins the list anew.
- The host hears that the project changed, `IComponentHandler2::setDirty`, where it offers that: after an edit, a step, and what your sound made. Not after a loaded song, which the host has; its own undo loads too.
- With your window closed as well, on a Mac and on Windows. While the host has given the controller its handler, the controller of a plug-in with data of its own looks by itself four times a second, on the host's main thread: three numbers while nothing has happened, and when your sound has made a document it takes that in and tells the host, within the second. If a save is being written just then, it comes again. A gesture in your window that closed before its next picture is told the same way. REAPER 7.86 writes a line "Edit FX parameter" into its undo history each time it is told. Nothing is added to what the host sees of your plug-in: no control in its list, nothing in an envelope. When the sound is stopped the host hears there and then of whatever it has not been told, over the connection between the two halves. On Linux that is the only time: there is no loop to look from without a window, so the host is not told while the sound runs on with your window closed. A host has to join the two halves for any of this, as for your window.
- In the CLAP plug-in and in the Audio Unit, where your window is not there yet, the host hears of what your sound made, and of nothing else. Not after a loaded song either.
  - CLAP has a rule for it. A host marks its project on its main thread, and a take ends on the audio thread: the block that gave the take asks the host for a turn there (`request_callback`), and in that turn the host's `clap.state` side is told (`mark_dirty`). When the sound is stopped the host hears there and then of what it has not been told. In REAPER 7.86, with no window open and Record moved by an envelope, the project is marked within the second after a take, also after a save and a second take. A take that leaves the saved bytes as they were is not marked there. The same build without the call never marks the project.
  - Apple names no call for an Audio Unit of version 2. A unit with data of its own keeps a clock on the main loop, four times a second, and tells the listeners a host has put on its state (`kAudioUnitProperty_ClassInfo`) and on the name of that state (`kAudioUnitProperty_PresentPreset`), in that order, on the main thread, never from the render. What a host does with that is the host's: **REAPER 7.86 listens to neither**, so there a take alone does not make it ask: save before you close. Logic Pro and GarageBand have not run here. The makers of another open plug-in project report that Logic Pro answers to the second of the two and to nothing else; we have not seen it ourselves.

[`tests/doc/steps`](tests/doc/steps/window.blood) is the tape recorder with such a window, and `sh tests/doc/steps.sh NEW_FOLDER` runs it on a Mac with faults planted in the edge. It has not run on Windows.

The Audio Unit and the CLAP plug-in save the document too, in the same bytes, and give it to your sound in the block that takes the song's controls ([`pkg/native/docs.blood`](pkg/native/docs.blood)). Their window is the host's, so there are no edits and no steps from a window there.

Not there yet: on Linux a take with your window closed is told only when the sound stops; on Windows with no window open the edge cannot tell the host's main thread from another and takes the host's word that it calls a controller there, and a host that gives the handler on a thread which then reads no messages gets no look from it: there a take is told when the sound stops, or while your window is open; in an Audio Unit REAPER does not ask about a take with nothing else changed, and no other host has been watched with one; a build of your plug-in from before you added a document, in any of the three formats, takes the controls of such a song and saves it without the document. An Audio Unit that was built before ORNG saved documents in Audio Units refuses such a song.

### Listen to parts of it

```sh
python3 sounds/run.py dubtest
```

builds a small program, runs it and leaves its WAV in `build/sounds`: a plucked string through a tempo echo, first plain, then with an echo that steps back while the string plays. [`sounds`](sounds) has 22 of them, with a line on what to listen for in each. The first one you run downloads Blood's `audio` package once.

### An instrument that hears everything

The way above gives an instrument its notes. When it needs more, the tuning, pressure and expression of single notes, MIDI controllers, sound coming in, the song's place or up to 256 controls, export the fourteen `orng_inst_` functions in place of `orng_describe`, `orng_open` and `orng_process_many`, all or none. The top of [`instrument.blood`](pkg/vst3/edge/instrument.blood) lists the messages: eight numbers each, in the order in which they have to be heard, with the sample they belong to. The edge has no opinion about them. Voices, pedals and what a pitch bend means are yours.

- `orng_inst_open` returns `orng.vst3.hold(...)`, as above. A host opens on one thread and plays on another, and a box that only its own thread can open stays silent there.
- `orng_inst_wants` says whether sound comes in and whether you want the song's place. Without it you get neither.
- `orng_inst_tail` may be asked on the sound thread: no memory, no waiting.
- `orng_inst_reset` ends every note and forgets the held keys. It comes when the instrument is switched off, and on the sound thread before the next block when one was refused, because the end of a note may have been in it: no memory, no waiting.
- `orng_inst_save` and `orng_inst_load` turn the controls into bytes and back, so a sound you have published keeps opening its old songs. Refuse what is damaged and nothing changes. `orng_doc_` data goes beside it.
- `orng_inst_actions` hears your own window: what `WindowReply.act` was given arrives before the next block, for a pad you press or a cut you drag. It is not a control, so the host does not record it. A short tap brings its press and its release together, in front of one block: let it sound all the same. A row that begins with 9 comes from the edge and means let go of everything: the window has closed, the sound was stopped, a block was refused, or rows were lost because there were more than 256.

Such an instrument opens its window with the `orng_window` functions, and `orng_meters` may bring up to 672 readings to it. [`tests/inst/witness`](tests/inst/witness/main.blood) is one with 200 controls that writes down all it hears, and `sh tests/inst/run.sh NEW_FOLDER` reads it back. `new.py` with `--from keys` makes a project of this kind. Not there yet: the CLAP plug-in and the Audio Unit do not carry it.

## Drawing, MIDI, FM and tests for sound

| Package | What it does |
| --- | --- |
| [`orng.draw`](pkg/draw) | Knobs, pads, lamps and letters into the pixels of a window, smooth at every scale |
| [`orng.hands`](pkg/hands) | One list of controls for mouse, several fingers, wheel and keyboard, with begin, change and end for the DAW |
| [`orng.page`](pkg/page) | A window as one function: things you move and join with cables, or rows along time, with tools, menus, zoom, wheel and keys |
| [`orng.field`](pkg/field) | What is where in something larger than its window, and the hand on it: scroll, zoom, drag |
| [`orng.song`](pkg/song) | Painters for songs, notes, waves and steps, for `orng.field` |
| [`orng.window`](pkg/window) | A whole window of a plug-in from one list of controls: mouse, keys, wheel, VoiceOver, automation, and only what changed is painted |
| [`orng.files`](pkg/files) | The system's own dialog to open or to save a file, Mac and Windows. An answer cannot reach a window that is gone |
| [`orng.pane`](pkg/pane) | An `orng.page` as the window of a plug-in, saved with the song, with undo and automation |
| [`orng.referee`](pkg/referee) | Uses your window like a hand and says in sentences what does not work |
| [`orng.panel`](pkg/panel) | Moulded plastic, rubber, metal and glass under one lamp: pads, knobs, faders and displays like a hardware box |
| [Five looks](pkg/looks) | Complete sets of controls with finished windows, to copy and change |
| [`orng.midi`](pkg/midi) | MIDI files, cables, clocks, MPE and MIDI 2.0 packets, as bytes |
| [`orng.synth`](pkg/synth) | The voices of a synth that is played with keys: pedal, wheel, each finger's own bend, the song's tempo. You write one sample of one voice |
| [`orng.fm`](pkg/fm) | A six-operator FM voice, and a bank of 32 |
| [`orng.judge`](pkg/judge) | Compares two renders and says where they part |
| [`orng.hosting`](pkg/hosting) | Block lengths, event offsets and latency for a program that hosts plug-ins |

Each has a readme with a small program to start from. To use one in a project made with `new.py`, copy its folder into your `pkg/`, add it to `members` in `workspace.blood` and to `deps` in `starter/package.blood`. [`checks`](checks) has more than 70 short programs that use them, one line about each.

`orng.draw` needs `orng.hands`, so take both. `orng.page` needs those two, `orng.field` and `orng.song`. [Holdfast](examples/holdfast) is drawn with them. The next chapter shows how a window works that does everything itself.

### A patch page with cables

[`checks/patch/window.blood`](checks/patch/window.blood) is one, in under 40 lines: four boxes you move, and cables you pull from one to the other. In the folder of this repository, build it, let it pull its own cables, and look at the picture:

```sh
blood build patch.main --release --offline --frozen -o build/patch && build/patch build/patch.png
```

The page is one function. It says which boxes and cables there are, and the board answers with what the hand did: `Place`, `Join`, `Cut`. What you do not carry out does not happen. Mouse, two fingers, wheel, zoom and arrows come with it, and Delete takes away the cable you clicked. To make it yours, change `NAMES` and `COLORS`, run the line again and look at the new picture. Each box needs its own name.

**In your own plug-in:** [`examples/patchbay`](examples/patchbay) is an effect with such a page as its window, a drive and an echo whose cables say what goes where. Start from it with

```sh
python3 new.py ../mypatch "My Patch" "Your Name" com.yourname.mypatch --from patchbay
cd ../mypatch && sh build.sh && sh look.sh
```

Every box and every cable is a parameter of the music program, so they are saved with the song, and undo and automation work on them. [`orng.pane`](pkg/pane) does that. A plug-in has at most 256 parameters; four boxes with all their cables and three knobs take 19. In REAPER 7.86 on a Mac a script moved a box, pulled a cable, deleted it and turned a knob with made-up mouse and key events. One undo took each back, and the saved song opened again with the same 19 values. A drawn line of automation turned a knob. Not tried: a real hand, a screen reader, another music program.

### A curve you pull, and a loop

[`checks/plot/window.blood`](checks/plot/window.blood) has a curve with three handles that move both ways, and a sound with a loop whose edges and middle you pull. Build it, let it pull its own handles, and look:

```sh
blood build plot.main --release --offline --frozen -o build/plot && build/plot build/plot.png
```

A handle writes its two numbers by itself. Fingers, wheel, arrows and Escape come with it, and a screen reader finds each number by name. It works inside a plug-in like the patch page: give `orng.pane` a `window` that calls it.

### Use one library in your own Blood program

Run this in the folder of your `package.blood`. It fetches the library from GitHub once.

```sh
blood pkg add github:JalopyMusic/blood-orng@v0.4.5 --name orng.sound --path pkg/sound
```

It works the same way for `orng.midi`, `orng.fm`, `orng.judge`, `orng.hosting` and `orng.state`, each with its own folder under `pkg`. For a plug-in start with `new.py`, because `orng.vst3` needs the build scripts around it. `orng.draw` needs `orng.hands`, so add both. On Windows this needs Git for Windows 2.56.0(2) or newer.

## Draw your own window on Mac or Windows

[`examples/glint/editor.blood`](examples/glint/editor.blood) sets the window size, decides where a press turns the knob and paints the pixels. The rest is shared. To give a one-knob effect a window, copy `editor.blood`, `draw.blood` and `legend.blood` from there into `starter/`, change their first line to your package's namespace and add `orng_editor_size`, `orng_gesture` and `orng_paint` to `symbols` in `starter/package.blood`. The word under the number is drawn as dots in `legend.blood`, so replace BRIGHTNESS there. This works for plug-ins with exactly one knob besides switches. On Linux the host shows its own controls.

### Several knobs in one window

[Duet](examples/duet) sets the gain of each side with a knob of its own and has a switch that swaps the sides. Build it with

```sh
sh pkg/vst3/edge/bundle.sh duet com.example.duet /absolute/new/folder
```

On Windows run `.\build.cmd --duet` and scan `build\duet.vst3`. Plane is built the same way, with its name in place of Duet's.

Two exports make the difference to Glint. Both name a knob or switch by its place in `CONTROLS`.

- `orng_paint_many` takes the place of `orng_paint`. It gets all values and the knob the keys go to.
- `orng_focus` says which knob an event is for, or −1 for none. A press picks the knob under it. `orng.vst3.tab` lets Tab and Shift-Tab walk through the first knobs of the list and then leave the window to the host.

```blood
@export("orng_focus")
pub fn focus(event: i32, x: i32, y: i32, now: i32) -> i32 {
    if event != orng.vst3.PRESS { return orng.vst3.tab(event, x, now, SHOWN) }
    if on_knob(LEFT_X, x, y) { 0 } else if on_knob(RIGHT_X, x, y) { 1 } else if on_swap(x, y) { 2 } else { -1 }
}
```

Each knob has a `Dial` of its own, and one drag is open at a time. The host hears one begin, the values and one end for the knob that moved. While a hand holds a knob, automation of the others still shows. Your `orng_gesture` can read `time_ns` and `pointer_id` from the Dial, and `orng.vst3.gesture` turns a drag, the arrows, Home, End and Escape into edits.

When `orng_focus` answers with a switch, a click flips it at once and no drag follows. Space and Return flip it as well while the keys go to it. With a knob they stay with the host, so Space still starts playback.

**Paint only what changed.** The window keeps its picture. Without the next two exports every change paints all of it.

- `orng_bounds(index, mut out)` names the place of a control in points: left, top, right, bottom. Take in every pixel that its value or the focus can change. Answer 0 for a control the window does not show.
- `orng_paint_region` paints one such part, given in pixels, into the full picture. Answer 0 to have everything painted instead. Bypass always repaints everything.

For something that moves by itself, also export `orng_tick(now_ns: u64, mut out: [i32]) -> i32`. It is asked once for each picture of the screen. Answer 1 and fill in the part that has to be painted, or 0 for nothing.

**Meters**, needles and lamps, show what the sound does. Two exports bring up to 32 numbers from the sound to the window.

- `orng_meters(memory: u64, state: [f64], mut out: [f64]) -> i32` runs on the sound thread after each block. Fill in the readings and return how many. `memory` is what your `orng_open` returned, or 0, and `state` is what your `orng_process_many` gets. Do not allocate or wait there. The window sees only the newest block, so keep your peaks and how they fall in your own state.
- `orng_paint_meters` paints a part of the picture like `orng_paint_region`, with the readings as its last argument. None at all means that the sound has stopped, or that the host does not connect the two halves of a plug-in: draw the needles at rest.

`orng_bounds` names the place of the first meter at −1, of the second at −2 and so on. Only meters that moved are painted.

**VoiceOver** finds a slider for each knob, with its name, its place and the value as your `orng_text` writes it. A switch becomes a check box if `orng_bounds` says where it is. A helper's change reaches the host as a begin, a value and an end, as a key does.

**The whole window yourself.** For a view that zooms and scrolls, export the five `orng_window` functions instead. Then every event of the window comes to you: the mouse with all its buttons, the wheel and the trackpad both ways, zoom, and the keys. You say what to paint, you can move several controls with one hand, and the host may change the size between the least and the most you allow. Nobody has pinched on a real trackpad yet: zoom is tested with events we made ourselves. What you leave unused goes on to the host, so Space still starts playback. [Plane](examples/plane) is a small one, and the records are in [`window.blood`](pkg/vst3/exporter/window.blood). If your plug-in has knobs and switches only, the way above is less work.

VoiceOver finds nothing in such a window until you export two more. `orng_window_items` lists what is in view, each thing with its name, its place, its value in words and what can be done with it. `orng_window_act` does what a helper asks: focus, press, more, less or a value. Keep the `id` of a thing the same for as long as it exists, so that a blind person does not lose their place when the view scrolls. VoiceOver itself has read and moved the controls of Plane in REAPER, driven by a script; no blind person has worked with such a window yet.

**Show what the last event left.** When you paint a part, and when you list your items, use the values as they are now, not those of your last full picture. The edge paints only what you name in `damage`, and tells you of a control the host has moved. If a small repaint quietly updates what you compare against, the next news finds nothing changed, and an old value stays on the screen.

`sh tests/window/run.sh /absolute/new/folder` checks the window with a scripted host. It presses, drags, closes the window in the middle of a drag, and repeats that with faults planted on purpose. It needs Apple silicon and about a minute.

## Check the workspace

Use [Blood 0.0.28](https://github.com/anomalyco/blood/releases/tag/v0.0.28) and Git. For Linux native library tests use Clang 16 or newer and LLD. Run these in order at the workspace root.

```sh
blood check --offline --frozen
blood lint --frozen
blood test --release --engine native --offline --frozen
```

If the Mac linker reports `unknown architecture` for `arm64e.x1` with standalone Command Line Tools, retry with `SDKROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk blood test --release --engine native --offline --frozen`.

## Save and restore audio engine state

[`orng.state`](pkg/state/packet.blood) wraps a payload with its schema, sample rate and engine revision. Opening a packet with the wrong revision fails before the caller replaces any live state. The library has no package dependencies or network calls.

[Read the six executable tests](pkg/state/packet_tests.blood) for the public API, error cases and exact version 1 bytes.

### Use the package

Blood requires local dependencies to share a workspace. For an app in `app/`, copy `pkg/state` into your workspace at `pkg/state` and keep the MIT license with it. Include both paths in `workspace.blood`, for example `Workspace { members: ["app", "pkg/state"], toolchain: "0.0.28" }`. From `app/`, run `blood pkg add ../pkg/state --offline`.

Use a nonzero schema and sample rate, and assign 32 revision bytes that identify your engine. The all-zero revision is invalid.

1. Call `orng.state.seal` on a control thread. It allocates an owned packet.
2. Call `orng.state.open` with the expected key. The returned slice borrows the packet.
3. Decode into a candidate. Validate it before replacing the live state. Keep the old state on any failure.

The checksum detects accidental damage. It does not authenticate data. Keep serialization and validation outside the audio callback.

### Let a song grow without breaking old ones

A packet opens only in the engine that sealed it. For a song that people keep for years, write a record of [named fields](pkg/state/fields.blood) instead. A newer version of your plug-in adds a field. The older version steps over it and still opens the song, and the newer one uses its own value where an old song has none.

```blood
let w = orng.state.Writer {}
let song = w.record()
w.real(song, "tempo", 96.0)
w.real(song, "swing", 0.25)     // new in version 2
let bytes = w.out

if orng.state.measure(bytes)? != bytes.len() { fail orng.state.Error.Size }  // one record, whole, and nothing after it
let tempo = orng.state.real(bytes, "tempo") ?? 120.0
let swing = orng.state.real(bytes, "swing") ?? 0.0  // an old song has none
```

`measure` checks the one record that `bytes` begins with and tells how long it is. What comes after it is yours to check. A list is a count of your own followed by that many records. Never give an old name a new meaning, take a new name. Records carry no checksum: add your own around them. `seal` is no help here. A sealed record opens only with the key it was sealed with, the same schema, rate and revision, so a newer version with a new revision refuses it. [The tests](pkg/state/fields_tests.blood) hold a whole example, a drum pattern in two versions, and the exact bytes.

## Take part

[CONTRIBUTING.md](CONTRIBUTING.md) says how, step by step. [ROADMAP.md](ROADMAP.md) says what works, what does not and what we would like you to decide. [HOSTS.md](HOSTS.md) lists the DAWs people have tried.

## Licenses

ORNG and the starter are [MIT licensed](LICENSE) by Jalopy Music. Keep the notice with your copy.

The layouts in pkg/vst3/edge and tests/abi.h follow Steinberg’s [VST 3.8 pluginterfaces](https://github.com/steinbergmedia/vst3_pluginterfaces/tree/31d6eeba6daaa3e2a8bfbe3e7a90ca0b7fbfbc1c). The [Steinberg MIT notice](STEINBERG-LICENSE.txt) accompanies them. VST is a registered trademark of Steinberg Media Technologies GmbH. See [Steinberg’s usage guidelines](https://github.com/steinbergmedia/vst3sdk#license--usage-guidelines).

The bundle includes both notices and the Blood release’s MIT license, Unicode license and third-party notices under `Contents/Resources/Licenses`. Retain the applicable notices when redistributing software.
