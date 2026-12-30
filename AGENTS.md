# Make a VST3 audio plug-in with Blood ORNG

Read [README.md](README.md) and `blood guide style`. Use the whole Blood 0.0.28 release directory on PATH. Run the README workspace checks sequentially. Keep all package members under one workspace and use only the declared FFI. The lockfile needs no downloads.

1. On an Apple silicon Mac with macOS 15 or later or on Linux (x86_64 or arm64), run `sh build.sh` from the root. Require exit 0, the save and reopen messages and `build/dualgain.vst3`. On Mac also verify with `codesign --verify --strict --verbose=2 build/dualgain.vst3`. A failed build may leave an older bundle.
2. For a new product run `python3 new.py ../mylevel "My Level" "Example Audio" com.example.mylevel` with the developer’s names. Work in the new folder. Its output is `build/mylevel.vst3`. For updates, preserve both class IDs, the bundle identifier, parameter IDs and state format.
3. Edit `stereo` in `starter/main.blood` in Blood. Keep the exports aligned with `starter/package.blood`. See `blood map --sig pkg/vst3/exporter`. Avoid allocation, locks and I/O in the callback. Keep at least one editable continuous control and a Bypass switch.
4. Rebuild with `sh build.sh`. Check that the saved controls survive a fresh process at 96 kHz. The first knob is set to 25% and the second, when present, to 75%. This comparison is independent of the gain curve. Report a recall failure separately from a change in expected sound.
5. For a DSP test run `sh build.sh --test`. It checks the samples in `check/sound.blood` after the build. Set the expected values from the intended DSP. For a negative control in a spare copy of Dual Gain, route Right through `p[0]`. The regular build should pass and the optional test should flag the first Left edit. Repeat with the correct mapping.

6. For memory beyond 256 numbers follow `examples/stairwell/main.blood`: allocate in `orng_open`, never in the callback. For a window follow `examples/glint`. After editing `pkg/vst3/edge` or either example, run `sh examples/listen.sh` and, on a Mac, `sh tests/window/run.sh` with an absolute path to a new folder.

7. For a change to this repository read [CONTRIBUTING.md](CONTRIBUTING.md) and run `sh check.sh`. Put its real output in the pull request. Say what you did not run.

Only run trusted bundles. Offline tests cover no DAW project or visible editor. Report which platforms and hosts you actually checked. Review every public change for contributor credit, notices and unintended personal paths, logs or generated files. Use synthetic inputs in reports.
