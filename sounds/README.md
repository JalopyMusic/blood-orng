# Small programs you can listen to

Each folder is one short program that plays a sound library part into a WAV file, measures it and exits with 0 when the numbers are right. No audio device is used.

```sh
python3 sounds/run.py dubtest
python3 sounds/run.py
```

The first line builds and runs one program, the second all of them. On Windows write `py -3` or `python` instead of `python3`. The WAVs and what each program measured are then in `build/sounds`.

These programs use Blood's own `audio` package for the plucked string and for writing WAV files. The first run downloads it once. The rest of the kit builds without a download.

## Start here

| Program | What you hear |
| --- | --- |
| wire | A plucked string on a low and on a high fret. The terminal draws its first moment |
| dubtest | The same string through a tempo echo, first plain, then with an echo that steps back while the string plays |
| spacebench | Four seconds each of the dry string, two echoes and a room |
| motiontest | A filter that moves in time with 90, 150 and 120 beats per minute |
| splitbench | A pulse tone, first without and then with a filter that opens and closes |
| rack | A tiny host with two effects that saves its setting to a file and opens it again |
| files | Whether two WAV files hold the same sound, and otherwise where they part |

## One property at a time

Each of these plays two or more ways to do the same thing one after the other. Some of them put Blood's `audio` package next to ours. They measure one property each, and do not say which is better for your sound.

| Program | What it compares |
| --- | --- |
| bandbench | Drive on the whole sound and on its low band only |
| bankbench | A slow change from one table to another. Three ways to make a saw tone are measured, not played |
| crossbench | Two ways to split a sound in two bands, also while the split moves |
| drivebench, edgebench, hotbench | How much a driven high tone folds back into the audible range |
| earlybench | The first reflections from a reverb, then from two rooms of different width |
| pairbench | Phase modulation, first with Blood's voice, then with ours. Only ours is measured against a slow, exact calculation |
| phasebench | A moving notch, then a phaser with four stages |
| polybench | One synced saw made in two ways, then 32 detuned voices, then 32 others made of two sines each with a slow modulation |
| sawtest, syncbench | A saw tone that climbs high, and a synced one |
| slewbench | Three ways for a control to follow a moving target |
| spill, tailbridge | An echo and a room that ring on while the sample rate changes |
