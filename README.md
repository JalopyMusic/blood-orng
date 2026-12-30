# ORNG • Make a VST3 audio plug-in on Mac or Linux

Build **Dual Gain**, a stereo VST3 effect in [Blood](https://github.com/anomalyco/blood). It has one knob for each channel’s gain and a Bypass switch. The host draws the controls. The [starter](starter/main.blood) and libraries are [MIT licensed](LICENSE).

[Build script](build.sh) · [Workspace](workspace.blood) · [Lockfile](package.lock) · [Offline host](check/main.blood) · [Agent guide](AGENTS.md)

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

This checks offline recall. A DAW project, automation recording and a custom editor need separate tests. The signature is for local use. Distribution signing and notarization are outside this build. Windows and Intel Mac plug-in builds are unsupported here.

## Build and reopen the VST3 on x86_64 Linux

Use Git, Clang 16 or newer, LLD and the standard C development files. Extract the whole [Blood 0.0.28 Linux x86_64 archive](https://github.com/anomalyco/blood/releases/download/v0.0.28/blood-0.0.28-linux-x86_64.tar.gz) and put its directory first on your PATH. Run the same clone command above, or `sh build.sh` in an existing checkout.

The same two processes check recall. The bundle contains `Contents/x86_64-linux/dualgain.so`. To use it in a DAW, copy the whole `build/dualgain.vst3` directory to `~/.vst3/` and rescan.

**Troubleshooting REAPER scripts** — If a project reopens with the previous knob value, let REAPER process the edit before saving. Setting a parameter and saving in the same script turn can miss the change while playback is stopped.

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

- Edit `stereo` in `starter/main.blood` for DSP. The two normalized gains are `p[0]` and `p[1]`.
- Set `DISPLAY` in `starter/main.blood` for the unit label and decimal places (0–6) on the 0–100 scale. The host shows whole numbers without a fraction. Rounding affects only the text.
- Edit `CONTROLS` there for host labels. Left, Right and Bypass have IDs 100, 101 and 102. Adding or removing parameters needs a state migration.
- The offline check edits every writable continuous control, skipping switches. Keep at least one knob and a Bypass switch. The [sound test](check/sound.blood) belongs to your effect. Adapt its edits and expected samples to your design.
- [Exporter](pkg/vst3/exporter) handles controls, automation, bypass and state. The [native factory](pkg/vst3/edge/export.c) links to the Blood exports. Its `view` returns NULL so the host can provide controls. A custom editor would connect through `handler` and `view`.
- The [offline host library](pkg/vst3/host) uses explicit FFI with CoreFoundation on Mac and `dlopen` on Linux. The [ABI declarations](pkg/vst3/host/abi.h) are shared by the host and factory. No separate VST SDK download is needed. If you already have [Steinberg’s validator](https://github.com/steinbergmedia/vst3sdk), run `validator -e "$PWD/build/dualgain.vst3"` from the original checkout.

### Make a one-knob gain effect

In a fresh copy, change the length of `CONTROLS` from 3 to 2. Remove the Right control, rename Left to Gain in the control list and `describe`, and use `p[0]` for both channels in `stereo`. Keep Bypass. Run `sh build.sh`. The host now saves one control at 25% and checks it after reopening. If you use `--test`, adapt the two-channel test to your single knob first.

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

## Contributing

Reproduce the behavior with a small caller and include the Blood version and operating system. Use synthetic input. Keep private projects, recordings, personal paths and account details out of public reports and commits.

## Licenses

ORNG and the starter are [MIT licensed](LICENSE) by Jalopy Music. Keep the notice with your copy.

The local C declarations follow Steinberg’s [VST 3.8 pluginterfaces](https://github.com/steinbergmedia/vst3_pluginterfaces/tree/31d6eeba6daaa3e2a8bfbe3e7a90ca0b7fbfbc1c). The [Steinberg MIT notice](STEINBERG-LICENSE.txt) accompanies them. VST is a registered trademark of Steinberg Media Technologies GmbH. See [Steinberg’s usage guidelines](https://github.com/steinbergmedia/vst3sdk#license--usage-guidelines).

The bundle includes both notices and the Blood release’s MIT license, Unicode license and third-party notices under `Contents/Resources/Licenses`. Retain the applicable notices when redistributing software.
