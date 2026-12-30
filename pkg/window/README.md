# A whole window for a plug-in

`orng.window` joins two functions of yours to the music program: `items` lists
the controls, `paint` draws them. Mouse, fingers, keys, wheel, VoiceOver,
automation and meters are done for you, and only what changed is painted again.

Start with a finished one and change it:

    python3 new.py ../mysqueeze "My Squeeze" "Your Name" com.yourname.mysqueeze --look cream

[Four looks](../looks/README.md) shows what you get.

## The window

```blood
pub fn window() -> orng.window.Window {
    orng.window.Window { width: 760.0, height: 460.0, values: [0.7f64, 0.5], items, paint, local: true }
}
```

- `items(w, h, values)` returns the list of [`orng.hands`](../hands/README.md)
  controls for this size and these values.
- `paint(mut canvas, list, hands, live)` draws it with
  [`orng.draw`](../draw/README.md). `live` is what `orng_meters` wrote.
- `values` are the starting values. The control with ID 0 is the host's first
  parameter, ID 1 the second. Whatever has an ID beyond them stays inside.
- `local: true` promises that a value shows only at the controls whose value,
  name or words it changes. Then only these are painted again. The
  [referee](../referee/README.md) checks the promise.
- `sound: false` says that the window has no meter.

[`examples/holdfast/editor.blood`](../../examples/holdfast/editor.blood) has the
eight exports, one line each. Copy them as they are.

## What the host hears

| Hand | Host |
| --- | --- |
| drag a dial or fader | begin, values, end |
| one notch of the wheel | a hundredth, with Shift a thousandth, as one edit |
| switch or choice | one whole edit |
| pad or button that is a parameter | above 0 while it is down, then 0 |
| pad with the ID `notes` + 36, when the window has `notes: 1000` | nothing. The sound of your instrument plays note 36 as long as it is down |
| arrow keys | one step, with Shift a tenth of it |
| Command, Control or Option with a key | nothing: that is a shortcut of the music program |

When the host refuses, the control shows the host's value. When the window
closes, everything that is held ends, and pads come up.

VoiceOver finds each control by its name, and a choice by name and option:
"Shape, Sine".

## Try it

`sh look.sh` in a project uses the window like a hand, writes pictures, and on a
Mac tries the built plug-in without showing it. `blood test pkg/window` runs the
tests of this package.

Not tried yet: a person with a screen reader, and a music program on Windows.
On Linux the plug-in builds, and the host shows its own controls.
