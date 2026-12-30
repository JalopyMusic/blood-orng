# Hosts we have tried

One row is one person, one host and one system. Add yours with a pull request or the [host report](https://github.com/JalopyMusic/blood-orng/issues/new?template=host.yml).

Build Dual Gain, put it on a stereo track, set Left to 25%, save the project, quit the DAW, open the project again. Then fill in the row.

| Host | System | Finds it | Plays | Knob returns after reopening | Tried with |
| --- | --- | --- | --- | --- | --- |
| REAPER 7.86 | macOS 15.7 arm64 | yes, after "Clear cache and re-scan all" | yes | yes | Dual Gain, e55c0b1 |
| REAPER 7.86 | Linux x86_64 | yes | yes | yes | Dual Gain, e55c0b1 |
| REAPER 7.86 | macOS 15.7.7 arm64 | yes | yes | yes, both | Glint (own window) and Stairwell (host controls), 914978c |
| REAPER 7.86 | Linux x86_64 (WSL2) | yes | yes | yes, both | Glint and Stairwell (host controls), 914978c |

For the two examples we dragged the first control, saved, quit and reopened. Each example also played a three-point automation envelope. The stereo samples matched before and after restarting REAPER for both the fixed setting and the automated pass.

A separate instrument check used Glint in REAPER 7.86 on Intel macOS 26.6.2. REAPER found the universal VST3, opened its editor and restored Brightness at 62.5% after quitting and reopening. The two three-second offline renders were identical sample for sample. Audio output used REAPER’s dummy device.

## Windows 11 x64 desktop

[Helio 3.18 portable](https://helio.fm/) found Glint in a custom scan folder. We assigned it to Track 1, dragged Brightness, saved and quit. After restarting Helio and opening the track’s editor with F4, Brightness returned to 65% at 100% display scale. We repeated the walk at 150% and got 45% back.

Helio displayed the editor at 320 × 344 and 480 × 516 pixels. At 150% the floating editor still reported 96 DPI while the main window reported 144 DPI. The enlarged image was softer than the direct render. We checked the screen in the same Helio workspace. Playback and moving a project to a different computer remain untested in Helio.

## Windows 11 x64 offline hosts

- DawDreamer 0.9.0 opened the bundles, automated Glint and Dual Gain and rendered identical audio in new processes using saved parameter patches (`get_patch` and `set_patch`). Removing the automation changed the audio at sample 48000 in each case. Its separate `load_state` call crashed on both plug-ins and on Steinberg ADelay.
- Pedalboard 0.9.26 restored both plug-ins from binary `raw_state` in new processes with identical audio. It needed the module inside `Contents/x86_64-win`. Opening the outer Dual Gain directory failed there.
- Steinberg's validator passed Glint, Stairwell and Dual Gain. The [Windows editor check](WINDOWS.md#check-a-change) uses a hidden host.

A no is as useful as a yes. Write what you saw.
