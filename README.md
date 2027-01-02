# Blood ORNG • Make a VST3 audio plug-in on Mac, Windows or Linux

Blood ORNG is Jalopy Music’s open source framework for making VST3 audio plug-ins in the Blood language. Try it in your browser at https://bloodorng.com.

[![checks on Mac, Linux and Windows](https://github.com/JalopyMusic/blood-orng/actions/workflows/check.yml/badge.svg?branch=main)](https://github.com/JalopyMusic/blood-orng/actions/workflows/check.yml) [![code scanning of the C and Python files](https://github.com/JalopyMusic/blood-orng/actions/workflows/github-code-scanning/codeql/badge.svg?branch=main)](https://github.com/JalopyMusic/blood-orng/actions/workflows/github-code-scanning/codeql) [![MIT license](https://img.shields.io/github/license/JalopyMusic/blood-orng)](LICENSE)

**Are you a coding agent? [AGENTS.md](AGENTS.md) is the one page you need.** This one is for people.

Build **Dual Gain**, a stereo VST3 effect in [Blood](https://github.com/anomalyco/blood). It has one knob for each channel’s gain and a Bypass switch. The host draws the controls. The [starter](starter/main.blood) and libraries are [MIT licensed](LICENSE).

[Build script](build.sh) · [Audio Unit script](au.sh) · [CLAP script](clap.sh) · [Workspace](workspace.blood) · [Lockfile](package.lock) · [Offline host](check/main.blood) · [Agent guide](AGENTS.md) · [Everything in detail](DETAILS.md) · [Working on the kit](KIT.md) · [Examples](examples) · [Roadmap](ROADMAP.md) · [Contributing](CONTRIBUTING.md)

## Make your own, alone or with a coding agent

You need no experience and no password. Tell your agent what you want to hear, or type it yourself. On an Apple silicon Mac with Apple Clang 17 or newer, or on x86_64 or arm64 Linux, run these commands.

```sh
git clone --branch v0.6.0 https://github.com/JalopyMusic/blood-orng.git && cd blood-orng
sh get.sh
python3 new.py ../mycomp "My Comp" "Your Name" com.yourname.mycomp
cd ../mycomp && sh build.sh
```

[`get.sh`](get.sh) puts Blood, and on Debian or Ubuntu also clang, into your home folder. [`build.sh`](build.sh) builds the plug-in, checks that its settings come back, then plays eight seconds of music through it. You get `build/hear/1-before.wav` and `2-after.wav`, matched by their ear-weighted average over the whole file, pauses included, a [picture](hear.sh) of what changed. [`sh next.sh`](next.sh) says how it gets into the music program on your computer. Nothing is sent anywhere and nothing opens by itself.

Knobs can speak their own units. `orng.vst3.knob(100, "Threshold", -60.0, 0.0, -18.0, "dB", 1)` shows −18 dB, and `orng.vst3.real(CONTROLS[0], p[0])` gives your sound code that same number. `knob_log` does times and frequencies.

On Windows the tools need a one-time setup, then `.\build.cmd` builds and checks. It writes the same two sounds and the picture. The list of music programs comes on Mac and Linux only. A build inside WSL makes a Linux plug-in, which Windows music programs do not load.

## Bring an older project along

To move a project made with an earlier `new.py` to this kit, make a new project in another place with this kit's `new.py`. Give it the same folder name, title, company and identifier, and the same `--maker` if you gave one: a DAW takes an Audio Unit with another maker code for another plug-in. Then replace its `starter` and `check` folders with yours. They hold your sound and both IDs, so a DAW opens old songs with the new build. Do not copy the old `pkg` folder. Packages you added yourself go along and into `members` in `workspace.blood`. If the build stops with a message about `allow_ffi`, write `Dep { name: "orng.vst3", allow_ffi: true }` in `starter/package.blood`.

## Everything in detail

[DETAILS.md](DETAILS.md) has the rest, to look things up:

- [Hear Glint on Windows 11 x64](DETAILS.md#hear-glint-on-windows-11-x64)
- [Build and reopen the VST3 on Apple silicon](DETAILS.md#build-and-reopen-the-vst3-on-apple-silicon)
- [Build and reopen the VST3 on Linux](DETAILS.md#build-and-reopen-the-vst3-on-linux)
- [Build an Audio Unit](DETAILS.md#build-an-audio-unit)
- [Build a CLAP plug-in](DETAILS.md#build-a-clap-plug-in)
- [Change the gain](DETAILS.md#change-the-gain)
- [Start your own effect](DETAILS.md#start-your-own-effect)
- [Hear two plug-ins together](DETAILS.md#hear-two-plug-ins-together)
- [Use the sound library](DETAILS.md#use-the-sound-library)
- [Drawing, MIDI, FM and tests for sound](DETAILS.md#drawing-midi-fm-and-tests-for-sound)
- [Draw your own window on Mac or Windows](DETAILS.md#draw-your-own-window-on-mac-or-windows)
- [Check the workspace](DETAILS.md#check-the-workspace)
- [Save and restore audio engine state](DETAILS.md#save-and-restore-audio-engine-state)

## Take part

[CONTRIBUTING.md](CONTRIBUTING.md) says how, step by step. [ROADMAP.md](ROADMAP.md) says what works, what does not and what we would like you to decide. [HOSTS.md](HOSTS.md) lists the DAWs people have tried.

## Licenses

ORNG and the starter are [MIT licensed](LICENSE) by Jalopy Music. Keep the notice with your copy.

The layouts in pkg/vst3/edge and tests/abi.h follow Steinberg’s [VST 3.8 pluginterfaces](https://github.com/steinbergmedia/vst3_pluginterfaces/tree/31d6eeba6daaa3e2a8bfbe3e7a90ca0b7fbfbc1c). The [Steinberg MIT notice](STEINBERG-LICENSE.txt) accompanies them. VST is a registered trademark of Steinberg Media Technologies GmbH. See [Steinberg’s usage guidelines](https://github.com/steinbergmedia/vst3sdk#license--usage-guidelines).

The bundle includes both notices and the Blood release’s MIT license, Unicode license and third-party notices under `Contents/Resources/Licenses`. Retain the applicable notices when redistributing software.
