# A window onto something large

Songs, waves, step grids, piano rolls: `orng.field` says what is where and which
part can be seen, and moves things with mouse, fingers and keys. It paints
nothing and never changes your data. `orng.song` has finished painters for it.

```blood
// 256 bars across, 40 tracks down. Units are yours: bars, beats, ticks, frames.
let x = orng.field.axis(left, width, 256.0, points_per_bar, first_bar)
let y = orng.field.axis(top, height, 40.0, orng.field.even(height, 36.0), first_track)
let f = orng.field.field(x, y)
let n = orng.field.index(clips[..], 40)          // again after every edit
let seen = n.seen(clips[..], f)                  // places in clips, nothing else is visited
```

- **Scroll and zoom.** `scrolled`, `zoomed(per, keep)` which holds the unit under
  the pointer, `reveal`, `at_part` for 0 to 1, `thumb` for a scroll handle,
  `per_zoom` and `zoom_of` for a zoom control. All stop at the ends.
- **Drag.** Keep one `touch()` per view. Give `handle` every event that begins in
  the field, before `orng.hands.handle`, and everything until that pointer is up.
  Show the field it returns. Apply its deeds in order: Choose, Clear, Begin,
  Place, End. One Begin and one End enclose every edit, also after Escape or a
  lost pointer, so they make one undo step. Call `tick` on every frame while a
  clip is held, and the song comes along at the edges. `holds(pointer)` and `busy()`
  say whose moves and end `handle` still needs: with two fingers that is both. When an undo or another hand
  replaces your clips, `carry` keeps the held one in the hand if it is unchanged.
- **Fingers.** With `target` of 16 points or more an event is a finger: a tap chooses, a drag on
  the chosen clip moves it, any other drag scrolls, two fingers zoom.
  The wheel scrolls both ways; a trackpad pinch, or the wheel with Control or
  Command, zooms where the pointer is. Right and middle button are left to you.
- **The one list.** `lend` adds an `orng.hands.Control` for each clip in view and
  for the chosen one, wherever it is, with IDs that never change. Screen readers
  and tests find them there. Their role is Custom.
- **Step grids.** `lend_steps` adds a Toggle for each step in view, with an ID that
  stays when the grid scrolls; `step_of` turns it back into row and column. A stroke
  and the arrow keys then work through `orng.hands`. A fast
  finger skips no step.
- **Paint less.** `moved` gives the narrow strips a playhead dirties. Have only them
  painted again.
- **Waves.** Build `peaks` once on a worker. `Peaks.over` answers any stretch at any
  zoom and never misses a loud frame.

A time is an f64: whole ticks and frames stay exact up to 2^53.
