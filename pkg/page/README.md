# orng.page

A window as one function. The same calls paint a part, list it for screen readers and tests, and take its events. What you call works, what you do not call is not there.

```blood
fn window(mut p: orng.page.Page) {
    p.head(orng.page.Head { name: "Cues", tools: [orng.page.slider(1, "Zoom", "20 s"), orng.page.button(40, "Remove", true)] })
    let deeds = p.sheet(orng.page.Sheet { rows, total: 240.0, clock: true, unit: 10.0, zoom: .Some(1), chosen }, blocks[..])
    for d in deeds { ... }          // change your numbers
    if p.clicked(40) { ... }
}
```

Your window's numbers are `p.v`, and the ID of a control is the place of its number in there. Nothing else is kept: the memory between two events is `orng.page.MEMORY` plain numbers that you hold, 0 at first. Two windows side by side know nothing of each other.

What the window's owner calls, each with `{ (mut p: orng.page.Page) -> () => window(mut p) }`:

| | |
|---|---|
| `paint` | the whole picture |
| `input` | one event; true when it was used |
| `controls` | everything that can be touched, with name, words and place |
| `focused`, `focus`, `adjust` | what a screen reader asks for, by ID |
| `changed`, `paint_part` | while the engine runs: the areas to paint again, and painting one |
| `tick` | on every frame while a pointer is down: a block held at an edge brings the sheet along |

`window` runs twice for an event, first to find out what stands where, then to act. So let it depend on `p.v` and `p.live` alone, and change `p.v` only as an answer to a deed or a click.

**What it costs.** The note editor with 400 notes, 1200 x 720 points at two pixels a point, playhead running, processor time on an M chip: 2.7 ms for a whole picture, 0.6 ms with `changed` and `paint_part`.

## Things that lie freely

`p.board(b, things[..], wires[..])` is a board of `wide` by `high` units with things on it, on a grid (`step: 1.0`) or anywhere (`0.0`), and cables between their sockets if you want them. It answers with deeds: `Choose`, `Clear`, `Begin`, `Place`, `End`, `Add`, `Remove`, `Join`, `Cut`. What you do not carry out does not happen, and the board shows it as it was. `board_by` takes a painter for the face of each thing.

By itself: drag with mouse or finger, a drop on another thing or outside goes back, wheel, Shift and wheel sideways, Ctrl or Cmd and wheel around the pointer, middle button, pinch, arrows, Home, End, Enter, Delete, Escape, scrolling while something is held at an edge.

## Wheel and menu

One notch over a slider or dial is a hundredth, with Shift a thousandth; a choice, a switch or a closed menu goes one on. `orng.page.menu(id, name, options)` is a tool, `p.menu_on(id, name, options, area)` the same with a closed form that you paint.

## Controls painted by you

`p.part(control)` takes what `orng.hands.dial`, `upright`, `across`, `toggle`, `choice` and `control` make, lists it and makes it work. `p.hands()` tells the painter what is held, under the pointer and under the keys. `p.clicked(id)` is a button let go, `p.struck(id)` a pad that went down.

**Not there yet.** One sheet or one board for each window. With the keys alone a cable starts only at a thing's first output. After an event the whole window is painted. If your own drawing goes with `p.live`, say so with `p.moves(area)`, on a board with `sound: true`.
