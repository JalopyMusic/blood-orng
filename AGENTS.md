# Make a VST3 audio plug-in with Blood ORNG

**Somebody asked you for a plug-in ("build me a compressor")?** This is the whole road. Run it from this folder with a name of your own.

```sh
sh get.sh                                                     # Blood, and clang on Linux, into the home folder, no password
python3 new.py ../mycomp "My Comp" "Their Name" com.theirname.mycomp   # an own project beside this one
cd ../mycomp && sh build.sh                                   # build, check, play music through it, say what comes next
```

- Write the sound in `stereo` in `starter/main.blood`. One struct of up to 31 knobs and the Bypass switch is above it. `orng.vst3.knob(100, "Threshold", -60.0, 0.0, -18.0, "dB", 1)` shows real units, and `knob_log` does times and frequencies. Nothing in `pkg/vst3/edge` has to change for that.
- **They want a window they can see and touch?** Add `--look enamel`, `cream`, `print`, `poster` or `device` to the `new.py` line. The project then begins as a compressor with a finished window, and `sh look.sh` in it shows you pictures and says what does not work under a hand. [pkg/looks](pkg/looks/README.md) has the steps.
- Pick starting values that do something good at once. A plug-in that seems to do nothing gets thrown away.
- `sh build.sh` ends with two sounds (an instrument gives one), a picture (not for an instrument), lines that begin with LOOK, and the programs found on this computer that can help. It sends nothing and opens nothing.
- **On Windows** build in Windows itself with `.\build.cmd`, also in the new project. The setup in [WINDOWS.md](WINDOWS.md) installs Git, Python and Microsoft's compiler, so ask your person before it. It also writes the two sounds and the picture. `get.sh`, `hear.sh`, `next.sh` and `report.sh` are for Mac and Linux. A build inside WSL makes a Linux plug-in that no Windows music program loads.
- Your person may never have made a plug-in. Ask them about taste, never about compilers. `sh get.sh` belongs to what they asked for, so run it without a question, unless they or your own rules want one. Mention afterwards that it put about 250 MB into their home folder, on Linux up to 150 MB more, and that deleting `~/blood-0.0.28`, `~/.local/share/orng` and `~/.orng-part` undoes it. Ask, and wait for the yes, before you copy anything into a plug-in folder (also the ones in the home folder), open a program, use the screen or spend anything.

When the sound is ready, finish like this:

1. Run `sh build.sh` without `--build-only`. Look at `build/hear/picture.png` yourself, without opening a window on their screen. An instrument has none. Repair every LOOK line, or say why it is meant to be so.
2. Tell your person in plain words what they have, and give them the two sounds from `build/hear` to compare, or the one sound of an instrument. No file talk beyond that. If they have a recording of their own, a guitar or a drum loop, `sh hear.sh their-file.wav` plays that through the plug-in.
3. Say which of their music programs can load it, and what nobody has tried yet.
4. End with a question: which of the two sounds they like better, or how they like the one sound of an instrument, and what bothers them. If a music program was found, offer to put it in there. If the build also names something that can use the screen, offer to have it tried there the way a musician would. Say that this uses their screen for some minutes, that the maker of that tool sees the screen, and that it may count against their plan. Wait for the yes, and have private windows closed first.
5. Give a screen helper a person and a goal, no clicks: "You make music at home. Load it on a drum loop, make the drums better, compare it on and off, save, close, open the project again. Tell me what confused you and whether your settings came back." With two versions, do not say which is new.
6. Write what they want for the sound and what you learned into NOTES.md. No names, nothing private: it goes along when the project is shared. If the kit got in your way, `sh report.sh` writes a report without names, paths or code. Add one sentence, show it to them, and they decide about posting it.

**The rest of this page is for changing the kit itself or going deeper.** See [README.md](README.md) and `blood guide style`. Use Blood 0.0.28. Run the README workspace checks sequentially. Keep all package members under one workspace and use only the declared FFI. The lockfile needs no downloads.

1. On Windows 11 x64 read [WINDOWS.md](WINDOWS.md). Use `.\build.cmd` for the starter, `--test` for samples, `--listen` for Glint and `--check` for the whole workspace. Run the Windows editor check separately. On an Apple silicon Mac with macOS 15 or later or on Linux (x86_64 or arm64), run `sh build.sh` from the root. Require exit 0, the save and reopen messages and `build/dualgain.vst3`. On Mac also verify with `codesign --verify --strict --verbose=2 build/dualgain.vst3`. A failed build may leave an older bundle.
2. For a new product run `python3 new.py ../mylevel "My Level" "Example Audio" com.example.mylevel` with the developer’s names. For an effect with one control add `--from one-knob`. On Windows replace `python3` with `py -3` or `python`. Work in the new folder. Its output is `build/mylevel.vst3`. For updates, preserve both class IDs, the bundle identifier, parameter IDs and state format.
3. Edit `stereo` in `starter/main.blood` in Blood. Keep the exports aligned with `starter/package.blood`. See `blood map --sig pkg/vst3/exporter`. Avoid allocation, locks and I/O in the callback. Keep at least one editable continuous control and a Bypass switch.
4. Rebuild with the starter command for your platform from step 1. Check that the saved controls survive a fresh process at 96 kHz. The first knob is set to 25% and the second, when present, to 75%. This comparison is independent of the gain curve. Report a recall failure separately from a change in expected sound. While you try things, `--build-only` builds to `build/preview` without this check. Never hand that one over.
5. For a DSP test run `.\build.cmd --test` on Windows or `sh build.sh --test` on Mac or Linux. It checks the samples in `check/sound.blood` after the build. Set the expected values from the intended DSP. For a negative control in a spare copy of Dual Gain, route Right through `p[0]`. The regular build should pass and the optional test should flag the first Left edit. Repeat with the correct mapping.

6. For memory beyond 256 numbers follow `examples/stairwell/main.blood`: allocate in `orng_open`, never in the callback. For a window follow `examples/glint`, with several knobs `examples/duet`. After editing `pkg/vst3/edge` or either example, run the listen and editor checks in [WINDOWS.md](WINDOWS.md#check-a-change) on Windows. On Mac or Linux run `sh examples/listen.sh`. On Mac also run `sh tests/window/run.sh` with an absolute path to a new folder.

7. For an Audio Unit on a Mac run `sh au.sh`, outside your sandbox if you have one, with the permission your tool needs. Require exit 0, the line `Same samples and the same saved bytes as the VST3.` and `build/dualgain.component`. Exit 3 and `NOT TESTED` mean that your sandbox keeps macOS from loading any Audio Unit: run the printed command outside it, and until then call the unit untested. After editing `pkg/au` or `tests/au`, run `sh tests/au/run.sh` with an absolute path to a new folder. Do not run `auval` or install the bundle unless the developer asks: say that Logic Pro and GarageBand were not tried.

8. If you had to change a file under `pkg/` to get a plug-in right, the kit was wrong and the next person will meet it too. Tell your person in one sentence and offer to give the repair back. If they want that, work in a clone of this repository:
   - Choose one number that shows the fault. `python3 give.py --new NAME` (`py -3` on Windows) starts a program in `checks/NAME` that prints it. Run it before you repair anything. It must exit 1.
   - Repair, commit both, and say in the commit message what was wrong and how a person notices it.
   - `python3 give.py NAME --with "your name and version"` measures without and with the change, runs the full checks for your platform and writes the report. If it stops, it says what to do. Do not weaken the measurement to get past it.
   - Show your person the whole output. It is public for ever, with the author line of the commit. Send it only after their yes. Without a patch, offer to file [the idea](https://github.com/JalopyMusic/blood-orng/issues/new?template=idea.yml) in their words.
   - [CONTRIBUTING.md](CONTRIBUTING.md) has the rest.

Only run trusted bundles. Offline tests cover no DAW project or visible editor. Report which platforms and hosts you actually checked. Review every public change for contributor credit, notices and unintended personal paths, logs or generated files. Use synthetic inputs in reports.
