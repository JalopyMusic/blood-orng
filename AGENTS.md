# Make a plug-in with Blood ORNG

This page is enough for a normal effect or instrument. Do not read DETAILS.md or the sources first: `python3 show.py` lists the building blocks, and `python3 show.py Split` shows one with an example. On Windows write `py -3` for `python3`.

## Begin

Ask your person what it is called and whose name goes on it: both stand in every music program. If nobody can answer now, use a plain word for what it does ("Compressor"), leave a maker's name out of the window, and ask at the end.

```sh
sh get.sh                 # once: Blood, and clang on Linux, into the home folder, no password
python3 new.py ../mycomp "My Comp" "Their Name" com.theirname.mycomp
cd ../mycomp && sh build.sh
```

The folder's name is the package's name: 2 to 31 lowercase letters and digits, a letter first. Add to the `new.py` line what fits: `--from pads` for an instrument with eight pads, `--from keys` for a synth to play with keys (a VST3 only for now), `--from stairwell` for a sound with delays or a room, `--from patchbay` for boxes and cables, `--from one-knob`. `--look enamel`, `cream`, `print`, `poster` or `device` gives a finished window, alone as a compressor, or with `--from pads` or `--from keys`. [pkg/looks](pkg/looks/README.md) has the steps.

`get.sh` belongs to what they asked for: run it without a question, unless they or your own rules want one. Tell them afterwards that Blood takes about 250 MB in their home folder, that Linux may also download compiler packages, and that deleting `~/blood-0.0.30`, `~/.local/share/orng/clang-16` (arm64 uses `clang-18`) and `~/.orng-part` undoes it. On Windows read [WINDOWS.md](WINDOWS.md) first, and ask your person before its setup: it installs Git, Python and Microsoft's compiler. To change the kit itself read [KIT.md](KIT.md).

The new project has the rest of this page as its own AGENTS.md. You need not read it twice, except after `--from` or `--look`: there "The sound" names another function and which of its numbers are taken.

## The sound

It is `stereo` in `starter/main.blood`, called once for each sample.

- `f.left`, `f.right` and `f.rate`. `p[0]` is the first of `CONTROLS`, from 0 to 1, and `orng.vst3.real(CONTROLS[0], p[0])` is what the person reads. Up to 31 knobs and switches, then Bypass, always last.
- `own` is 256 numbers that stay from sample to sample and begin at 0. It is written `_own` as long as nothing uses it. For more, or to keep blocks from `orng.sound`, see `show.py memory`.
- A hand's turn can arrive in steps. Where a sound multiplies by a knob write `orng.vst3.eased(mut own, 0, p[0], f.rate)`, or it can crackle. Each one keeps two numbers of `own`: 0 for the first, then 2, then 4.
- An instrument says `.Instrument` in place of `.Effect` and reads `notes`, see `show.py notes`.
- Long data, such as a recording, stands outside the sound: `const PCM: [u8; 3] = b"..."`, with the length matched to the bytes. Written straight into the sound it can land on the stack and crash the host.
- No memory requests, no locks, no files in here. Start with knobs that do something good at once.
- Never change the two class IDs, the control IDs or the bundle identifier: saved songs find the plug-in by them.

Blood in short, `blood guide style` has more (`export PATH="$HOME/blood-0.0.30:$PATH"`):

```blood
fn soft(x: f64, mut last: [f64]) -> f64 {        // there is no `use` and no import: write orng.vst3.Stereo in full
    let y = (x*2.0).tanh()                       // `let` may change later: y = y*0.5. Numbers are 2.0, never 2
    if y.abs() > 0.9 { return 0.9 }
    let low: [f64; 3] = [0.1, 0.2, 0.3]          // a fixed array has its length in the type, as a number, not as a name
    for i in 0..2 { last[i] = y*low[i] + i.to_f64() }  // u64 to f64 only by to_f64(), back by to_u64()
    let gain = 10.0f64.pow(-6.0/20.0)            // sin cos exp exp2 pow sqrt log10 min max clamp floor, std.f64.TAU
    if y > 0.0 { y*gain } else { y }             // the last line is the answer. `mut` stands at the call too: soft(x, mut room)
}
```

## Build

The scripts need no reading. `sh build.sh` is also how you build again. The plug-in is `build/NAME.vst3`, and git leaves `build` alone. `BLOOD_JOBS=4 sh build.sh` keeps Blood to four jobs.

- `sh build.sh --build-only` while you try things: seconds, into `build/preview`. Never hand that one over.
- `sh build.sh` builds, checks that the settings come back, plays music through it and says what a person will notice. It opens nothing and sends nothing. Lines that begin with LOOK need a repair or a reason. It shows little when all is well and everything when not.
- `sh build.sh --test` compares with `check/sound.blood`: write the samples your design should give, worked out apart from the code.
- On Windows it is `.\build.cmd` with the same words, in Windows itself: a build in WSL makes a Linux plug-in. `sh au.sh` makes an Audio Unit on a Mac, outside your sandbox. `sh clap.sh` makes a CLAP plug-in on a Mac or Linux, `.\build.cmd --clap` on Windows.

## Finish

1. `sh build.sh` once more, and look at `build/hear/picture.png` yourself. An instrument has none.
2. Tell your person in plain words what they have, give them the sounds in `build/hear`, and name the music programs you tried this build in, or say that nobody has tried it in one. On a Mac or Linux `sh next.sh` lists the ones that are here.
3. Ask which sound they like better and what bothers them. Ask, and wait for the yes, before you copy anything into a plug-in folder (also the ones in the home folder), open a program, use the screen or spend anything.
4. Write what they want and what you learned into NOTES.md. No names, nothing private: it goes along when the project is shared.

[FINISH.md](FINISH.md) has more: their own recordings, a test by a screen helper, passing it on or selling it.
