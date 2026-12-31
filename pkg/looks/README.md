# Finished windows to start from

Five complete sets of controls. Each has a compressor, a drum machine and a
window with every part in it. The copy belongs to you.

| Look | What it is |
| --- | --- |
| `enamel` | lacquered metal, turned knobs, a needle on lit paper |
| `cream` | soft keycaps and white knobs on warm plastic |
| `print` | type and hairlines only, the numbers are the picture |
| `poster` | three inks, large type, no shadows |
| `device` | a hardware box: moulded case, rubber pads, turned knobs, lamps and a display behind glass, under one lamp. Made of [orng.panel](../panel/README.md) |

## From nothing to your own plug-in with a window

    python3 new.py ../mysqueeze "My Squeeze" "Your Name" com.yourname.mysqueeze --look enamel
    cd ../mysqueeze
    sh build.sh     # the VST3, tried without a music program
    sh look.sh      # uses the window like a hand, and writes pictures of it

That is a complete compressor. With `--from pads --look enamel` it is a drum instrument instead: eight pads
you play in the window, four knobs and a display that draws the drum as it will sound. `starter/window.blood` is its window, and
`sh look.sh` plays every pad. `sh look.sh` says in plain sentences what does
not work in the window. On a Mac it also opens the built plug-in, without
showing it, and prints what a music program would hear:

    Threshold      parameter 100: drag 0.40 to 0.50, wheel, VoiceOver: begin change end, seen. Automation seen. Says "−18.0 dB".
    tone 440 Hz: peak in 0.70, out 0.67 left, 0.67 right, the meter moves

Now make it yours, and run `sh look.sh` after each step:

1. `look/theme.blood`: colors and text sizes. Choose the color of the body first. With `--look device`, `new.py`
   picks one of seven bodies from your identifier, and `--body olive` (or `bone`, `graphite`, `night`, `oxide`, `petrol`, `signal`) is your own choice.
2. `look/compressor.blood`: `items` says which control is where, `paint` draws
   it, `real` says what a value means in dB or ms.
3. `starter/main.blood`: the sound, and `CONTROLS`, the host's parameters.
4. `starter/editor.blood` says which window opens.

**How a knob reaches the host.** The ID of an entry in `items` is its place in
`CONTROLS`. Threshold is entry 0 and parameter 0. A drag becomes begin, change
and end in the music program, and automation turns the knob. To add a knob: its
name in `NAMES`, its value in `window()`, its words in `real` and `words`, and a
line in `CONTROLS` before Bypass, which stays last. A pad that is a parameter is
above 0 while it is down. An entry with an ID beyond the parameters stays inside
the window. The meter gets what `orng_meters` writes, as `live[0]`.

**Every mark says something true.** `knob(…, marks)` puts numbers on its scale, in a small place it leaves them out, the
same for all knobs of one size (`print` leaves out only those that would touch),
and `sh look.sh` names the knobs. `scope` draws a sound over its time.
A display that says Ready, ticks without numbers and one wave on every pad are the first things people take for a
machine's filling. Leave them out.

**What a window can do.** Dials, faders, switches, choices, pads and buttons,
with mouse, keys, wheel and VoiceOver. The user can resize it. Only what changed
is painted again.

**What nobody has tried yet.** A person with a screen reader, and a music
program on Windows. On Linux the plug-in builds, and the host shows its own
controls.

## The parts

All looks have the same names: `case plate knob slider fader button switch step
pad reduction level wave`, `fixed` for numbers, and `THEME`.

    enamel.knob(mut c, item, hands, t)      item is the entry of your list

Name, value, words and place come from the entry. Whether it is held, focused or
under the pointer comes from the hands. Below them lie
[orng.draw](../draw/README.md), [orng.hands](../hands/README.md),
[orng.window](../window/window.blood) and the
[referee](../referee/README.md). The plug-in that `--look` copies is
[Holdfast](../../examples/holdfast/main.blood).
