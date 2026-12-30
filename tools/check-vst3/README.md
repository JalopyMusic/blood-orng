# Check a VST3 in two hosts and two validators

Run this from the ORNG checkout, including for a plug-in built elsewhere.

Plug-ins made with JUCE or DPF do not pass our own host yet. That is our fault, not theirs.

```sh
sh check.sh --vst3 "/path/to/My Effect.vst3"
```

**Use only trusted plug-ins.** The hosts execute native code. REAPER opens real windows and uses a new profile with Dummy Audio. Allow it to finish both launches. Use a test account or VM if you need to keep your desktop free. With Xvfb installed on Linux you can use `xvfb-run -a sh check.sh --vst3 build/dualgain.vst3` for a private display.

## What you need

- An Apple silicon Mac or x86_64 Linux. ORNG itself also builds on arm64 Linux, this check does not run there yet.
- The [ORNG build prerequisites](../../README.md), including the complete Blood 0.0.28 directory on PATH, plus Python 3.9 or later. No Python packages to install.
- Steinberg’s [VST3 SDK](https://github.com/steinbergmedia/vst3sdk) validator and [pluginval 1.0.4](https://github.com/Tracktion/pluginval/releases/tag/v1.0.4). Put `validator` and `pluginval` on PATH or set `VALIDATOR` and `PLUGINVAL` to their executable paths.
- Optional [REAPER](https://www.reaper.fm/) with a working graphical session. Put `reaper` on PATH or set `REAPER` to the executable. On macOS the standard app locations under `/Applications` also work for pluginval and REAPER. For another app location, point to the executable in `Contents/MacOS`.
- A self-contained 64-bit VST3 bundle directory for this architecture. The check expects one stereo effect or instrument with a continuous automatable parameter, deterministic sound, and component state that restores the parameter. Its first eligible parameter must affect the test signal. Instruments must respond to MIDI note 69. Random modulation, long warm-up, extra buses or a need for other input can fail this particular test.

The command downloads and installs nothing. Exit 0 means every check that ran passed. Exit 1 means a failure. Missing validators fail. A missing REAPER gives `SKIP`. Use `--require-reaper` to require it or `--no-reaper` to skip it deliberately. A failed host probe also prevents the DAW test. Check the four lines before reporting a DAW pass.

Each run prints a new `build/accept-*` directory. Its `report.json` records the operating system, executable hashes, class IDs, results and rendered sample hashes when available. The directory also contains logs, state, and, for REAPER, projects, a copy of the plug-in and WAVs. Keep those local. Logs can include personal paths.

## What passes

1. The [Blood host probe](probe/main.blood) scans the factory and sets the first continuous automatable control. It processes 144,000 frames at 48 kHz using stereo pulses or a MIDI note. A new process loads the saved component state and checks the control before and after processing. Both passes need finite output above a small silence threshold.
2. `validator -e` must confirm the processor ID and report a positive test count with zero failures.
3. pluginval must find one plug-in and finish level 10 with seed 4091. GUI tests are skipped. An abnormal exit fails even if the log ends in `SUCCESS`.
4. [REAPER](reaper.lua) must load the copied bundle by path and class ID. It edits the knob while stopped and gives the host 0.8 seconds to process the change. It saves a fixed setting and a separate project with steps at 25%, 75% and 50%. It loads and renders each, plays the automation, quits, then repeats the checks in a new process. The three values must play back, the two projects must produce different samples, and all 144,000 stereo float32 frames per project must match across launches. This tests host automation playback. Drawing a lane by hand, mouse gestures, timing within a block and same-turn scripted saves are separate tests.

For updates, pin the class IDs from a previous run. Here is Dual Gain after `sh build.sh`.

```sh
sh check.sh --vst3 build/dualgain.vst3 --require-reaper \
  --expect-id 01AFFE10BA1043559BF47F5544C73580:8554742A58D1430A99E36898B8D79314
```

## See a failure

Use a fresh directory outside this checkout. The command calls [new.py](../../new.py) to give the test effect its own IDs and changes both gains to zero. Leave this broken effect out of your plug-in folders.

```sh
sh check.sh --vst3 --negative-control ../silent --no-reaper
```

The ordinary build can save and restore both knobs. The expected failure is `FAIL   ORNG  silent or nonfinite output` with exit 1. Check `save.log` for an absolute sample sum of zero. An existing directory or a failed build gives a setup error instead.

## Results on 30 December 2026

The three examples were built from the first public sound library release (`914978c`) with the Linux lifetime change described below. Build the two examples with `sh examples/listen.sh`. Their bundles are in `build/listen`. All three tests used parameter ID 100 and both class IDs on each system. Each fixed render and each automated render also matched across systems.

| Plug-in | Processor | Controller |
| --- | --- | --- |
| Dual Gain | `01AFFE10BA1043559BF47F5544C73580` | `8554742A58D1430A99E36898B8D79314` |
| Glint | `656F72E29E444C068DAE7D3CB55A1EDB` | `7E3CFA5728354D96BEC1DAB618728AAD` |
| Stairwell | `E173059B3E5E440FB6DDB48606E8F15D` | `0F6EB5BBE42943198386D8ACEE7BD8AD` |

Both systems used Blood 0.0.28 with store `b6a0044a`, the Steinberg 3.8.0 extended validator, pluginval 1.0.4 and REAPER 7.86. The [executable hashes and stereo render hashes](results.json) identify the exact runs. Hashes of locally built or signed executables can differ on another machine.

### macOS 15.7.7, Apple silicon VM

Blood `43475fb3`, Apple Clang 17.0.0 (1700.0.13.5), Python 3.9.6. Dummy Audio, 48 kHz.

| Plug-in | ORNG | Steinberg | pluginval 10 | REAPER after restart |
| --- | --- | --- | --- | --- |
| Dual Gain | Pass | 537/537 | Pass | Both renders identical |
| Glint | Pass | 537/537 | Pass | Both renders identical |
| Stairwell | Pass | 537/537 | Pass | Both renders identical |
| Silent Test | **Fail**, zero samples throughout | 537/537 | Pass | Skipped |

### Linux x86_64, Ubuntu 26.04.1 on WSL2

Kernel 6.18.58.1, Blood `de7e0ab5`, Clang 21.1.8, Python 3.14.4. Xvfb and Dummy Audio, 48 kHz.

| Plug-in | ORNG | Steinberg | pluginval 10 | REAPER after restart |
| --- | --- | --- | --- | --- |
| Dual Gain | Pass | 537/537 | Pass | Both renders identical |
| Glint | Pass | 537/537 | Pass | Both renders identical |
| Stairwell | Pass | 537/537 | Pass | Both renders identical |
| Steinberg ADelay | Pass | 547/547 | Pass | Both renders identical |
| Silent Test | **Fail**, zero samples throughout | 537/537 | Pass | Skipped |

ADelay is a separate SDK example built outside ORNG. Its 375 ms delay exceeded an early 341 ms probe. The three-second probe heard the echo. Both systems also rejected Dual Gain with a deliberately wrong expected processor ID.

### Why the loader matters

On Linux the original build printed pluginval `SUCCESS`, then exited on signal 11. A scanner without pluginval reproduced it. Blood 0.0.28 registers a pthread key with a thread-exit callback in the plug-in. Closing the library can unmap that callback before the host thread exits. Calling `blood_thread_leave()` on module exit still reproduced the crash.

The [Linux link](../../pkg/vst3/edge/bundle.sh) now keeps the image mapped through process exit. macOS kept the image mapped in our test without a linker change. Restart the host when replacing a plug-in. Closing the last instance can leave the previous build in memory.

`sh check.sh` includes a [starter-only regression test](../../tests/unload/run.py). On each system 1,000 fresh threads loaded the module, created a controller, formatted a value, released the objects, closed the handle and exited. The loader retained the code after all 1,000 closes. Removing the Linux flag in a test copy failed before thread exit. Making the Mac bundle return false on exit also failed the check.
