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

A no is as useful as a yes. Write what you saw.
