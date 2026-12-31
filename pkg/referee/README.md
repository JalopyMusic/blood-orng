# A referee for windows

Give `orng.referee` your window: a function that lists the controls and a
function that draws them. It uses the window like a hand and answers in
sentences.

```blood
pub fn window() -> orng.window.Window {
    orng.window.Window { width: 760.0, height: 460.0, values: [0.7f64, 0.5], items, paint }
}
test "my window holds up in a hand" { assert orng.referee.verdict(window()) == "" }
```

    "at 480 x 260 controls 0 and 1 overlap"
    "with choice 1 of value 3 the hands change value 8, but the picture does not show it"

`items(w, h, values)` returns the list of `orng.hands` for that size and those
values. `paint(mut canvas, list, hands, live)` draws it. Take every place, name
and value from the list, and never write a position twice. A control's ID is
its place in `values`. A pad or button that the host should
not know has an ID past the end. A window
without a meter or playhead says `sound: false`.

## What it checks

At the normal, a small and a large size: controls inside and apart, names and
values in words that follow the value, no word that runs out of its place
or the window or lies half under something,
room for a finger. Every control by
press, drag and release, two fingers, a quick stroke over steps, Escape. The
keyboard reaches each control, and the mark is drawn where the keys go. A
changed value and the sound show in the picture, at the control itself. The
window fills its case, and a part painted alone matches the whole.

## What it does not see

It reads your list and compares pixels. It does not know what a picture means.
These pass, so look for them yourself:

- a dial drawn upside down, or a scale with the wrong numbers
- a control almost covered by something else
- a control that is switched off and should not be
- controls after the first 40, for the test that a change shows
- scrolling, zooming, time, a real mouse, a screen reader and your host
- whether it is beautiful, or easy to understand

`picture(window, moment, scale)` returns a PNG file. **Look at it.** Name the one
worst fault, mend it, compare, keep the better one. Stop after two repairs
without gain, and let somebody else judge.
