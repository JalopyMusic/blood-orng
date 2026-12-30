# Small programs that check the libraries

Each folder is one short program that uses a library the way your plug-in would and exits with 0 when the numbers are right. They open no audio device. They are also the shortest examples of each part.

```sh
sh checks/run.sh
```

runs all of them. To run one:

```sh
blood build firstbounce.main --release --offline --frozen -o build/firstbounce && build/firstbounce; echo $?
```

## Sound (`orng.sound`)

| Program | What must be true |
| --- | --- |
| bandreturn | Drive on one band leaves the dry sound exact before it starts and after it is mixed out |
| chamber | A room's tail spreads, dies away and is empty after a change of sample rate |
| clockcycle | An oscillator wraps exactly and can run backwards |
| crossbus | Two halves of a split add up to the input, also when the split point moves |
| drive, harddrive, edgeguard | A driven tone grows harmonics without folding them back into the audible range |
| dubclock | Two echoes locked to the tempo land on the exact sample |
| echoes, tapedit | An echo lands on time and can change its time without a click |
| fader, glide | A control follows its target at the right speed, in octaves or straight |
| firstbounce | A wall sends its reflection back at the right moment and strength |
| foldmap | How much a drive stage folds back, measured for one tone at a time |
| gate | An envelope that is pressed again in its release goes on from where it is |
| hotdrive | How long the drive stage takes, and what it leaves behind |
| loopgate | A looping envelope follows the tempo and stops when released |
| pairbus, phasepair, phasegrid | Many phase-modulated pairs match a slow, exact calculation |
| partials, tablevoice | High notes contain only partials that fit under half the sample rate |
| phaser | A notch moves and survives a change of sample rate |
| soundday | A whole chain keeps its clock and stays finite. Two seconds here, a day with `soundday 86400` |
| soundsoak | Random settings, always finite numbers. Give it another number for other settings |
| soundvoices | 32 voices with their own filters and envelopes |
| sweep | A filter is 3 dB down at its corner and stable when the corner jumps |
| syncbank, syncvoice | Hard sync matches an exact calculation |

## MIDI, FM and the rest

| Program | What must be true |
| --- | --- |
| fmcarry | 32 FM voices drawn together match seven drawn one by one. `late` plants a wrong note end and must fail |
| host | Prints the last block of a render with latency, from `orng.hosting` |
| midicable | A clock byte in the middle of a note, then a question from a device |
| midiout | A blocked and replugged MIDI output loses and repeats nothing |
| midistage | A held pedal survives a change of controller |
| limits, nulltest, replace, stream | Compare two sounds with your own idea of "the same", from `orng.judge` |
| reload, undo, wrongbuild | Saved state opens, goes back and forth, and is refused by another version |
