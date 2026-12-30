# Hosts we have tried

One row is one person, one host and one system. Add yours with a pull request or the [host report](https://github.com/JalopyMusic/blood-orng/issues/new?template=host.yml).

Build Dual Gain, put it on a stereo track, set Left to 25%, save the project, quit the DAW, open the project again. Then fill in the row.

| Host | System | Finds it | Plays | Knob returns after reopening | Tried with |
| --- | --- | --- | --- | --- | --- |
| REAPER 7.86 | macOS 15.7 arm64 | yes, after "Clear cache and re-scan all" | yes | yes | Dual Gain, e55c0b1 |
| REAPER 7.86 | Linux x86_64 | yes | yes | yes | Dual Gain, e55c0b1 |
| REAPER 7.86 | macOS 15.7.7 arm64 | yes | yes | yes, both | Glint (own window) and Stairwell (host controls), 914978c |
| REAPER 7.86 | Linux x86_64 (WSL2) | yes | yes | yes, both | Glint and Stairwell (host controls), 914978c |
| REAPER 7.86 | macOS 15.7.7 arm64 | yes | yes | yes, all four | The drums, `new.py --from pads` (own window; eight pads, on-screen keyboard and MIDI item), worked by a script, built before 0.3.0 from the same files |
| REAPER 7.86 | macOS 15.7.7 arm64 | yes | yes | yes, all five | The compressor in the look cream, `new.py --look cream` (own window), worked by a script, built before 0.3.0 from the same files |
| REAPER 7.86 | macOS 15.7.7 arm64 | yes | yes | yes, all 19 numbers of boxes, cables and knobs | The patch page, `new.py --from patchbay` (own window), worked by a script, built before 0.3.0 from the same files |
| REAPER 7.86, as Audio Units | macOS 15.7 arm64 | yes | yes, the same samples as the VST3 for Glint and Stairwell | yes | Dual Gain, Glint and Stairwell from `sh pkg/au/edge/component.sh`, the commit that added `au.sh` |

For the two examples we dragged the first control, saved, quit and reopened. Each example also played a three-point automation envelope. The stereo samples matched before and after restarting REAPER for both the fixed setting and the automated pass.

A separate instrument check used Glint in REAPER 7.86 on Intel macOS 26.6.2. REAPER found the universal VST3, opened its editor and restored Brightness at 62.5% after quitting and reopening. The two three-second offline renders were identical sample for sample. Audio output used REAPER’s dummy device.

Apple's `auval -strict` passes for the same three Audio Units on macOS 15.7. Logic Pro and GarageBand have not been tried. In REAPER a drawn automation line reaches an Audio Unit once per block of 512 frames, and the VST3 on every frame. A knob in dB shows the same number in both formats there; a knob in Hz with `knob_log` moves evenly in hertz as an Audio Unit and evenly in octaves as a VST3.

## Windows 11 x64 desktop

[Helio 3.18 portable](https://helio.fm/) found Glint in a custom scan folder. We assigned it to Track 1, dragged Brightness, saved and quit. After restarting Helio and opening the track’s editor with F4, Brightness returned to 65% at 100% display scale. We repeated the walk at 150% and got 45% back.

Helio displayed the editor at 320 × 344 and 480 × 516 pixels. At 150% the floating editor still reported 96 DPI while the main window reported 144 DPI. The enlarged image was softer than the direct render. We checked the screen in the same Helio workspace. Playback and moving a project to a different computer remain untested in Helio.

## Windows 11 x64 offline hosts

- DawDreamer 0.9.0 opened the bundles, automated Glint and Dual Gain and rendered identical audio in new processes using saved parameter patches (`get_patch` and `set_patch`). Removing the automation changed the audio at sample 48000 in each case. Its separate `load_state` call crashed on both plug-ins and on Steinberg ADelay.
- Pedalboard 0.9.26 restored both plug-ins from binary `raw_state` in new processes with identical audio. It needed the module inside `Contents/x86_64-win`. Opening the outer Dual Gain directory failed there.
- Steinberg's validator passed Glint, Stairwell and Dual Gain. The [Windows editor check](WINDOWS.md#check-a-change) uses a hidden host.

A no is as useful as a yes. Write what you saw.

## What a DAW does with a knob in your window

We put a plug-in that logs every call into REAPER 7.86 on an Intel Mac (macOS 26.6.2), with a script doing the undo and the playback.

| You do | REAPER does |
| --- | --- |
| Drag a knob, or press an arrow key | Takes begin, the values and end. It never sends a value back |
| Undo or redo | Restores the whole state, 28 to 58 ms later |
| Load a preset | The same, 47 to 58 ms later |
| Undo while the hand still holds the knob | Restores the state in the middle of the drag. The hand goes on, and its last value stays |
| Play automation | Sets the value about every 17 ms, in single precision |
| Drag while automation plays | Sends one more value right after begin, then none until the end. The next one came 37 to 56 ms after it |

Other hosts may send every value back, late or rounded. The window copes with both. `tests/window/caller.c` plays the sequence above as `E-reaper` and the other kinds of answers beside it.

A project saved right after a knob has moved holds the new value, also from a script that sets and saves in one turn, stopped or playing.
