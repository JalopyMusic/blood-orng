# Where ORNG stands and where it goes

No dates here. A line moves up when it works on a real machine.

## Works now

- Effects and small instruments as VST3 on Apple silicon, Intel Macs, [Windows 11 x64](WINDOWS.md) and Linux. Build [universal Mac bundles](DETAILS.md#build-for-intel-and-apple-silicon) on Apple silicon. See [HOSTS.md](HOSTS.md) for the DAWs we tried.
- Controls, automation, bypass and saved state, checked in a second process.
- Packing for other people's Macs with `sh pack.sh`: a zip for a friend, or with your own Apple certificate an installer that Apple has checked. See [SELLING.md](SELLING.md).
- A sound library, with echoes, rooms, filters, oscillators and a drive stage.
- A window of your own on Mac and Windows, with knobs and switches, and VoiceOver for them. The Audio Unit shows the host's controls.
- MIDI, FM, a sample-by-sample comparison and the arithmetic of an offline host, as libraries. No real MIDI device has been tried.

## Being built

- **Older Macs.** Both Mac slices target macOS 13. The oldest systems tested are 13.7.4 on Apple silicon, in a virtual Mac, and 26.6.2 on Intel. An older system on an Intel Mac and removing a first-call allocation on new audio threads remain open.

- **Windows desktop hosts.** Glint’s knob returned after restarting Helio. We still need playback reports and tests in other Windows DAWs.
- **Logic and GarageBand.** They load Audio Units, and `sh au.sh` now builds one, for Intel Macs too. It passes Apple's `auval` and works in REAPER. Nobody has opened it in Logic or GarageBand yet, so it stays on this list until somebody has.
- **CLAP.** `sh clap.sh` builds one on a Mac and on Linux, `.\build.cmd --clap` on Windows. clap-validator passes on a Mac and on Linux and has not run on Windows. REAPER on a Mac automated Record on one and reopened the song with the take intact. Knobs by hand and a DAW on Windows or Linux have not been tried. A window of your own is missing.
- **Instruments.** Glint plays, but it is a small example. A full voice engine with pitch bend, pressure and voice stealing is in progress.
- **Meters in a window.** In progress.
- **More of the offline host.** Presets, tempo, side-chain and latency. Written, and next to be published.
- **Linux on arm64.** It builds and passes `sh check.sh` on Ubuntu 24.04 in a virtual machine. Nobody has tried a Raspberry Pi or a DAW there yet. [Be the first](https://github.com/JalopyMusic/blood-orng/issues/7).

## Not started

- A window on Linux.
- Installers for Windows and Linux.
- AAX.

## Questions we want answered

Tell us in an [issue](https://github.com/JalopyMusic/blood-orng/issues/new/choose), best with the plug-in you have in mind.

1. **What stopped you?** If you tried the README and gave up, the line where it happened is worth more to us than anything else here.
2. **Which desktop DAW on Windows should we check next?** We have tried Helio.
3. **How should a knob get its own range?** Today every knob runs from 0 to 100 and your code turns that into milliseconds or hertz. Would you rather declare the range, the curve and the unit beside the name?
4. **What should happen to one bad automation value?** Today a value outside 0 to 1 makes the plug-in refuse the whole block. It could be clamped instead, which hides the host's mistake but keeps the sound going.
5. **How do you want to draw?** Glint paints its pixels one by one. [`orng.draw`](pkg/draw) has shapes and text to place. Is that enough, or do you want a finished set of knobs?
6. **What happens to old projects when you add a knob?** Today you write that step yourself. Should the kit fill in the new knob's default?
