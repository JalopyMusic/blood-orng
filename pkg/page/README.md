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

[`examples/offcut`](../../examples/offcut) is an instrument with a page for its window: rows, a wave with cuts, captions, columns, a strip of steps, figures and a level. Build it with

```sh
mkdir -p build && sh pkg/vst3/edge/bundle.sh offcut com.example.offcut build/offcut
```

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

With `sized: true` the edges and corners of a thing can be pulled, and Option with an arrow moves its right or lower edge: `Size` brings place, `w` and `h`. With `turns: true` the wheel over a thing is `Turn` and does not scroll.

## Curves, handles and spans

```blood
let a = p.plot(240.0, [orng.page.line(0.5, "1 kHz")], [orng.page.line(0.5, "0 dB")])  // its lines and their words
p.curve(a, 0xd8d2c4, 0.5, { x => 0.5 + 0.2*(x*6.0).sin() })                           // 0 to 1, filled from 0.5 on
p.handles(a, [orng.page.handle("Low", orng.page.way(0, "Frequency", "120 Hz"), orng.page.way(1, "Gain", "+3 dB"))])
p.spans(a, [orng.page.span("Loop", orng.page.way(2, "Start", "1 s"), orng.page.way(3, "End", "2.5 s"))])
```

A handle moves both ways and writes its two numbers into `p.v` by itself, 0 to 1, as a dial does. `turn` gives the wheel a third one. A span has two edges and a middle. Fingers, arrows, Shift, Escape and screen readers work without a line of yours. `a` is an ordinary area: draw a wave into it first. [`checks/plot/window.blood`](../../checks/plot/window.blood) has both in one window.

## A sound to cut

```blood
p.wave(area, orng.page.Wave {
    name: "Break 04", words: "A01", peaks, now: .Some(p.live[0])
    span: .Some(orng.page.span("Pad 1", orng.page.way(0, "Start", "0.26 s"), orng.page.way(1, "End", "1.84 s")))
    marks: [orng.page.way(2, "Cut 1", "0.80 s"), orng.page.way(3, "Cut 2", "1.20 s")] })
```

`peaks` holds the lowest and the highest sample of each column, -1 to 1, one after the other, in any number. The part fits them to the width. Edges, middle and marks are numbers of yours in `p.v`, 0 to 1 over the whole sound. They follow mouse, fingers and arrows, Escape puts them back, and a screen reader finds each by name. A mark that stands on an edge is taken by its flag, the edge below it.

`first` and `last` say which stretch is in sight, and `peaks` are then about that stretch alone. Everything else goes on counting over the whole sound, so zooming is two numbers. `ready` below 1 shows how far the peaks have been worked out. When only `now` moves, `changed` names two thin strips.

## Rows to choose from, and text in lines

```blood
let done = p.rows(area, 0, "Project", [
    orng.page.entry("Back", ""),
    orng.page.entry("Check for updates", "No answer yet").off(),
    orng.page.entry("Export the pads", "16 files")])
if done is .Some(row) { p.v[1] = row.to_f64() }     // what your window does for it
```

`p.v[0]` is the row that is chosen, 0 for the first. A press chooses, the wheel and the arrows go to the next one, past those that are off. It answers with a row when one is to be carried out: let go on it, Return, or Space when the ring is there. The words at the right end are for what became of it, and a screen reader says them too. More rows than there is room for stand on pages.

`p.paragraph(area, words)` breaks text by its real width, words whole, and says when it does not fit. The same without a page: `orng.draw.lines` and `Canvas.paragraph`.

## What comes one after the other

```blood
let song = [orng.page.entry("P1", "4 bars"), orng.page.entry("P1", "4 bars"), orng.page.entry("P3", "8 bars")]
if p.strip(p.rest.inset(12.0), 0, "Song", song[..], .Some(p.live[0]*3.0), .Some(2)) is .Some(place) {
    p.v[1] = place.to_f64()
}
```

The launches of a song, the scenes of a set. The same name may stand there many times: what counts is the place, 0 for the first. The chosen one is in `p.v[0]`, and `place` is one that somebody carried out with a click, Return or Space. The next argument says where it plays, 2.25 is a quarter through the third, and the last one what comes next. A long one stands on pages, with a line below that shows all of it.

## The small display of a device

```blood
let all = p.rest.inset(4.0)
let (keys, all) = all.top(20.0, 4.0)
let (values, all) = all.bottom(40.0, 2.0)
p.captions(keys, ["CHOP", "ZOOM", "NAME"], .Some(0))
p.lights(all, [orng.page.level("L", -4.0, -2.0), orng.page.level("R", -9.0, -7.0)], 19)
p.columns(values, [
    orng.page.figure("START", "0.26", "s").room("0.88", "s").moves(0, 100, 2.0),
    orng.page.figure("PITCH", "+0", "st")], .None)
```

A page needs no window. For the small display of a device, call `orng.page.paint` on its picture, 320 by 240 for example, and send `orng.page.input` the places on the glass. `p.wave` and `p.rows` fit in there too.

`p.captions` puts words over or under keys, `p.columns` names with their values, each row of them in one size that fits all, so that nothing runs into its neighbour. `p.lights` shows levels in whole steps: one that moves within its step changes nothing, and `changed` then names nothing.

## Values, meters, cells and one strong button

Each of these takes an area and stays inside it. Cut the window into places first, then put one part into each.

```blood
let all = p.rest.inset(16.0)
let (foot, all) = all.bottom(48.0, 14.0)      // 48 points at the bottom, 14 of air above them
let (notes, all) = all.bottom(64.0, 14.0)
let (values, all) = all.bottom(100.0, 14.0)
p.scale(all, orng.page.pointer(.Some(p.live[0]), -50.0, 50.0).good(-5.0, 5.0))
p.figures(values, [orng.page.figure("Tempo", "120", "BPM").room("280", "").moves(0, 250, 4.0).ends("30", "280")])
p.choices(notes, orng.page.choice(1, "Way", ["Up", "Down", "Both", "Random", "As played"]))
p.tool_in(foot, orng.page.button(40, "Strum", true).main().space())
```

| | |
|---|---|
| `p.figures` | values in large figures of one size. `moves(id, steps, points)` lets a hand change them, up or to the right, with a line that shows where they stand; `room` keeps the longest value's place |
| `p.figures_at` | the same with an area for each, for cards that stand apart. One call for all of them gives them one size; a call for each does not |
| `p.scale` | a scale with a pointer and a good stretch: a tuner, a balance, a gain reduction |
| `p.surface` | one marker that goes both ways and comes to where it is pressed; `p.ruled` paints the ground under it |
| `p.meters` | level bars in decibels, 0 is full, with scale and peak |
| `p.choices` | all options of a choice in sight, in even rows |
| `p.cells` | a row of switches, for steps or beats, with the one that sounds |
| `p.play` | start and stop. Space does it from everywhere |
| `p.tool_in` | any tool in a place of its own |

A choice and a menu count 0, 1, 2 in `p.v`. When a value of yours runs from 0 to 1 over its options, say what one of them is worth: `.by(1.0/11.0)` for twelve. A button takes Space only after Tab has gone to it, with `.space()` from everywhere.

## The look

Colors, sizes and light are in `p.look`. Set it first in `window`: `p.look = orng.song.CREAM`. There are `NIGHT`, `PAPER`, `POSTER`, `PRINT`, `ENAMEL` and `CREAM`, and with `orng.song.Look { panel: 0x3a2416, head: 0xf0a040, ..orng.song.ENAMEL }` your own. `panel` is the case, `lane` the field where the picture is, `ink` and `quiet` the words on the case, `head` the strong color. `depth` is the light: 1 for raised keys and sunken fields, 0 for flat ink. What you draw on the field yourself reads best in `orng.draw.readable(p.look.lane, p.look.ink, p.look.bright)`.

## Wheel and menu

One notch over a slider or dial is a hundredth, with Shift a thousandth; a choice, a switch or a closed menu goes one on. `orng.page.menu(id, name, options)` is a tool, `p.menu_on(id, name, options, area)` the same with a closed form that you paint.

## Controls painted by you

`p.part(control)` takes what `orng.hands.dial`, `upright`, `across`, `toggle`, `choice` and `control` make, lists it and makes it work. `p.hands()` tells the painter what is held, under the pointer and under the keys. `p.clicked(id)` is a button let go, `p.struck(id)` a pad that went down.

`p.drag(id, name, words, area)` makes something of yours draggable: it answers `Began`, `Moved`, `Ended` or `Back` with where the hand is and where it took hold. `p.event()` is the event itself, with pointer, wheel and keys. Set `p.used = true` if you did something with it.

**Not there yet.** One sheet or one board for each window. With the keys alone a cable starts only at a thing's first output. After an event the whole window is painted. If your own drawing goes with `p.live`, say so with `p.moves(area)`, on a board with `sound: true`.

## A test for your window

```blood
test "every parameter can be reached" {
    let v = Vec.filled(VALUES, 0.0f64)
    start(mut v[..])
    assert orng.page.missing(WIDTH.to_f64(), HEIGHT.to_f64(), v[..], [], [], [0, 1], { (mut p: orng.page.Page) -> () => window(mut p) }) == []
}
```

`missing` names those of your numbers, here 0 and 1, that no control in sight carries. Ask it once for each page and for the smallest size of the window. `orng.page.spilled` names a word that has no room, in the same way, and two words that stand on each other: "Depth stand on Rate".
