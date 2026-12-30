# Blood ORNG • Make a VST3 audio plug-in on Mac, Windows or Linux

Blood ORNG is Jalopy Music’s open source framework for making VST3 audio plug-ins in the Blood language. Try it in your browser at https://bloodorng.com.

[![checks on Mac, Linux and Windows](https://github.com/JalopyMusic/blood-orng/actions/workflows/check.yml/badge.svg?branch=main)](https://github.com/JalopyMusic/blood-orng/actions/workflows/check.yml) [![code scanning of the C and Python files](https://github.com/JalopyMusic/blood-orng/actions/workflows/github-code-scanning/codeql/badge.svg?branch=main)](https://github.com/JalopyMusic/blood-orng/actions/workflows/github-code-scanning/codeql) [![MIT license](https://img.shields.io/github/license/JalopyMusic/blood-orng)](LICENSE)

Build **Dual Gain**, a stereo VST3 effect in [Blood](https://github.com/anomalyco/blood). It has one knob for each channel’s gain and a Bypass switch. The host draws the controls. The [starter](starter/main.blood) and libraries are [MIT licensed](LICENSE).

[Build script](build.sh) · [Workspace](workspace.blood) · [Lockfile](package.lock) · [Offline host](check/main.blood) · [Agent guide](AGENTS.md) · [Examples](examples) · [Roadmap](ROADMAP.md) · [Contributing](CONTRIBUTING.md)

## Make your own, alone or with a coding agent

You need no experience and no password. Tell your agent what you want to hear, or type it yourself. On an Apple silicon Mac with Command Line Tools or on x86_64 Linux:

```sh
git clone https://github.com/JalopyMusic/blood-orng.git && cd blood-orng
sh get.sh
python3 new.py ../mycomp "My Comp" "Your Name" com.yourname.mycomp
cd ../mycomp && sh build.sh
```

[`get.sh`](get.sh) puts Blood, and on Debian or Ubuntu also clang, into your home folder. [`build.sh`](build.sh) builds the plug-in, checks that its settings come back, then plays eight seconds of music through it. You get `build/hear/1-before.wav` and `2-after.wav`, brought to the same average level, a [picture](hear.sh) of what changed, and the [next step](next.sh) for the music program on your computer. Nothing is sent anywhere and nothing opens by itself.

Knobs can speak their own units. `orng.vst3.knob(100, "Threshold", -60.0, 0.0, -18.0, "dB", 1)` shows −18 dB, and `orng.vst3.real(CONTROLS[0], p[0])` gives your sound code that same number. `knob_log` does times and frequencies.

On Windows the tools need a one-time setup, then `.\build.cmd` builds and checks. It writes the same two sounds and the picture. The list of music programs comes on Mac and Linux only. A build inside WSL makes a Linux plug-in, which Windows music programs do not load.

## Hear Glint on Windows 11 x64

[Set up Blood, Python and the Windows compiler tools](WINDOWS.md). From PowerShell in this repository, run `.\build.cmd --listen`. Play `build\listen\open.wav` or add `build\listen` to your DAW's VST3 scan folders. Rescan and play **Glint** on a MIDI track.

For Dual Gain or a project made with `new.py`, use `.\build.cmd` instead of `sh build.sh`. Add `--test` for the sound check.

## Build and reopen the VST3 on Apple silicon

Use an Apple silicon Mac with macOS 15 or later and Git. Install Apple’s Command Line Tools with `xcode-select --install` if needed. Full Xcode also works.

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

This checks offline recall. A DAW project, automation recording and a custom editor need separate tests. The signature is for local use. Distribution signing and notarization are outside this build.

### Build for Intel and Apple silicon

On the same Apple silicon build machine, run:

```sh
sh build.sh --universal --test
sh examples/listen.sh --universal
```

Each VST3 contains both architectures. Copy the entire bundle, including the engine in `Contents/Frameworks`. The plain build makes an Apple silicon plug-in. An Intel Mac can run the universal plug-in, but Blood 0.0.28 has no native Intel Mac compiler. If you sign for other people, sign the engine first, then the bundle.

A project made with an earlier `new.py` needs one change when it takes over the new `pkg` folder. Write `Dep { name: "orng.vst3", allow_ffi: true }` in its `starter/package.blood`. Without it the build stops with a message about `allow_ffi`.

The Mac plug-ins target macOS 13. We tested Dual Gain, Glint and Stairwell on Intel macOS 26.6.2 and on Apple silicon macOS 13.7.4, 14.8.7 and 26.6.2, the first two in virtual Macs. The two architectures exchanged saved state and produced identical audio. We checked system imports against the 13.1 SDK. **We have not run them on an Intel Mac with macOS 13.** The [private wait functions](pkg/vst3/exporter/wait.c) use pthreads where the system lacks the macOS 14.4 calls Blood uses. Keep `allow_ffi: true` on the exporter dependency.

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

Add `--from one-knob` to start with a single Mix knob, or `--from stairwell` to start from the echo below.

- Edit `stereo` in `starter/main.blood` for DSP. The two normalized gains are `p[0]` and `p[1]`.
- Set `DISPLAY` in `starter/main.blood` for the unit label and decimal places (0–6) on the 0–100 scale. The host shows whole numbers without a fraction. Rounding affects only the text.
- Edit `CONTROLS` there for host labels. Left, Right and Bypass have IDs 100, 101 and 102. Adding or removing parameters needs a state migration.
- The offline check edits every writable continuous control, skipping switches. Keep at least one knob and a Bypass switch. The [sound test](check/sound.blood) belongs to your effect. Adapt its edits and expected samples to your design.
- [Exporter](pkg/vst3/exporter) handles controls, automation, bypass and state. The [native factory](pkg/vst3/edge/export.c) links to the Blood exports. Its `view` returns NULL unless the plug-in draws its own window, so the host provides the controls.
- The [offline host library](pkg/vst3/host) is Blood. It loads plug-ins through CoreFoundation on Mac, `LoadLibraryExW` on Windows and `dlopen` on Linux. [calls.c](pkg/vst3/host/calls.c) holds one line of C for each kind of call into a plug-in, which Blood does not yet let a downloaded package make by itself. The factory has its own [ABI declarations](pkg/vst3/edge/abi.h). No separate VST SDK download is needed. If you already have [Steinberg’s validator](https://github.com/steinbergmedia/vst3sdk), run `validator -e "$PWD/build/dualgain.vst3"` from the original checkout.

### Start with one knob

```sh
python3 new.py ../fold "Fold" "Example Audio" com.example.fold --from one-knob
cd ../fold
sh build.sh --test
```

**Mix** goes from the untouched stereo sound at 0% to mono at 100%, so you hear what disappears when the two channels are added. To try your own effect, replace `wet` in `starter/main.blood` and set `MIXED` in `check/sound.blood` to what you expect at 25%. For example, return the two channels in reverse order and expect `[0.5, 0.0, -0.34375, -0.03125]`. If your effect delays the sound, delay the untouched signal by the same amount.

### Build quickly while you try things

`sh build.sh --build-only`, or `.\build.cmd --build-only` on Windows, builds the plug-in and does not check that its controls survive saving. It writes to `build/preview`, so the last checked plug-in in `build` stays as it is. The quick one carries a file `NOT-CHECKED.txt` inside. Before you give a plug-in to anybody, run the build without that option.

## Hear two plug-ins together

```sh
sh examples/listen.sh
```

This builds two more plug-ins, plays a tune through both and writes `build/listen/open.wav`, twelve seconds long. No audio device is opened. The bundles are beside the WAV.

To hear them play something of yours, add a MIDI file: `sh examples/listen.sh YOUR.mid`. Every track and channel goes to Glint, which plays one note at a time.

- [Glint](examples/glint) is a small synthesizer with one Brightness knob. On Mac and Windows it draws its own window.
- [Stairwell](examples/stairwell) is an echo that crosses from side to side in a reverberant room. It has Time, Repeats, Stairs and Mix.
- [listen](examples/listen) is the program that hosts them. Change the notes in `tune` or the knob values in `main` and run it again.

The first process turns the knobs, saves them and plays in blocks of 480 samples. The second has only the saved files and plays in blocks of 64. The script fails unless both WAVs hold the same bytes.

## Use the sound library

[`orng.sound`](pkg/sound) has filters, oscillators, echoes, rooms, a phaser, a drive stage, a resampler and a voice allocator. List it with `blood map --sig pkg/sound`. New projects made with `new.py` include it. Add `Dep { name: "orng.sound" }` to `deps` in `starter/package.blood`.

A plug-in gets 256 numbers of memory, set to zero whenever the host stops it. That is enough for a filter. An echo needs more, and Stairwell shows how to keep it.

1. Put your sound objects in one struct.
2. Export `orng_open`, which builds the struct and returns `orng.vst3.hold(...)`. The host calls it before playback, never during a block, so it may allocate.
3. Export `orng_clear` to silence the struct when playback stops and `orng_close` to free it.
4. Export `orng_process_held` in place of `orng_process_many`. It calls `orng.vst3.render_held` with your function, which receives the struct.

Export `orng_tail` as well if the sound rings on after the input ends.

### Listen to parts of it

```sh
python3 sounds/run.py dubtest
```

builds a small program, runs it and leaves its WAV in `build/sounds`: a plucked string through a tempo echo, first plain, then with an echo that steps back while the string plays. [`sounds`](sounds) has 22 of them, with a line on what to listen for in each. The first one you run downloads Blood's `audio` package once.

## MIDI, FM and tests for sound

| Package | What it does |
| --- | --- |
| [`orng.midi`](pkg/midi) | MIDI files, cables, clocks, MPE and MIDI 2.0 packets, as bytes |
| [`orng.fm`](pkg/fm) | A six-operator FM voice, and a bank of 32 |
| [`orng.judge`](pkg/judge) | Compares two renders and says where they part |
| [`orng.hosting`](pkg/hosting) | Block lengths, event offsets and latency for a program that hosts plug-ins |

Each has a readme with a small program to start from. To use one in a project made with `new.py`, copy its folder into your `pkg/`, add it to `members` in `workspace.blood` and to `deps` in `starter/package.blood`. [`checks`](checks) has 70 short programs that use them, one line about each.

### Use one library in your own Blood program

Run this in the folder of your `package.blood`. It fetches the library from GitHub once.

```sh
blood pkg add github:JalopyMusic/blood-orng@v0.1.2 --name orng.sound --path pkg/sound
```

It works the same way for `orng.midi`, `orng.fm`, `orng.judge`, `orng.hosting` and `orng.state`, each with its own folder under `pkg`. For a plug-in start with `new.py`, because `orng.vst3` needs the build scripts around it.

## Draw your own window on Mac or Windows

[`examples/glint/editor.blood`](examples/glint/editor.blood) sets the window size, decides where a press turns the knob and paints the pixels. The rest is shared. To give a one-knob effect a window, copy `editor.blood`, `draw.blood` and `legend.blood` from there into `starter/`, change their first line to your package's namespace and add `orng_editor_size`, `orng_gesture` and `orng_paint` to `symbols` in `starter/package.blood`. The word under the number is drawn as dots in `legend.blood`, so replace BRIGHTNESS there. This works for plug-ins with exactly one knob besides switches. With more knobs, or on Linux, the host shows its own controls.

`sh tests/window/run.sh /absolute/new/folder` checks the window with a scripted host. It presses, drags, closes the window in the middle of a drag, and repeats that with faults planted on purpose. It needs Apple silicon and about a minute.

## Check the workspace

Use [Blood 0.0.28](https://github.com/anomalyco/blood/releases/tag/v0.0.28) and Git. For Linux native library tests use Clang 16 or newer and LLD. Run these in order at the workspace root.

```sh
blood check --offline --frozen
blood lint --frozen
blood test --engine native --offline --frozen
```

If the Mac linker reports `unknown architecture` for `arm64e.x1` with standalone Command Line Tools, retry with `SDKROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk blood test --engine native --offline --frozen`.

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

## Take part

[CONTRIBUTING.md](CONTRIBUTING.md) takes five minutes. [ROADMAP.md](ROADMAP.md) says what works, what does not and what we would like you to decide. [HOSTS.md](HOSTS.md) lists the DAWs people have tried.

## Licenses

ORNG and the starter are [MIT licensed](LICENSE) by Jalopy Music. Keep the notice with your copy.

The local C declarations follow Steinberg’s [VST 3.8 pluginterfaces](https://github.com/steinbergmedia/vst3_pluginterfaces/tree/31d6eeba6daaa3e2a8bfbe3e7a90ca0b7fbfbc1c). The [Steinberg MIT notice](STEINBERG-LICENSE.txt) accompanies them. VST is a registered trademark of Steinberg Media Technologies GmbH. See [Steinberg’s usage guidelines](https://github.com/steinbergmedia/vst3sdk#license--usage-guidelines).

The bundle includes both notices and the Blood release’s MIT license, Unicode license and third-party notices under `Contents/Resources/Licenses`. Retain the applicable notices when redistributing software.
