# Drawing for a window

`orng.draw` paints boxes, rings, lines and letters into the pixels a paint call
hands you, in points, smooth at every scale. No window, no state, no copy.
Sizes below zero and numbers that are none draw nothing.

```blood
pub fn paint(mut rgb: [u32], width: u32, height: u32, scale: f64, left: u32, top: u32, right: u32, bottom: u32) {
    let c = orng.draw.canvas(mut rgb, width, height, scale, left, top, right, bottom)
    c.fade(c.area(), 0.0, 0x303840, 0x101418, 1.0)
    knob(mut c, orng.hands.area(20.0, 20.0, 90.0, 120.0), 0.7, "Threshold")
}

fn knob(mut c: orng.draw.Canvas, a: orng.hands.Area, value: f64, name: str) {
    let x = a.x + a.w*0.5
    c.arc(x, a.y + 45.0, 36.0, 5.0, -0.375, 0.375, 0x0a0c0e, 1.0)
    c.arc(x, a.y + 45.0, 36.0, 5.0, -0.375, -0.375 + 0.75*value, 0xf09040, 1.0)
    c.text(name, orng.hands.area(a.x, a.y + 90.0, a.w, 18.0), 12.0, .Regular, .Center, 0xe8e4d8)
}
```

- `canvas` takes the numbers of the paint call as they come. Everything stays
  inside the rectangle: painting a part again gives the pixels of the whole
  picture. Drawing takes no memory from the heap. `only(area)` narrows it further. `damage()` and `px` are for
  painters that write pixels themselves.
- Your own painters are plain functions that take `mut c: orng.draw.Canvas`.
  Methods can only be added inside this package.
- Shapes: `fill fade border glow disc circle arc line tip`, and `shape` for one
  of your own by its distance. `shape` measures every pixel of its area, the
  others only those near an edge.
- Letters: `.Regular` and `.Bold` (Inter) for names and values, `.Black` (Archivo
  Black) for the name of the instrument, `.Mono` (Share Tech Mono) for displays,
  scales and numbers. `.Light` (Inter) for large numbers: thin figures, all equally wide.
  `write(..., 1.0, 0.5)` puts half a point of air after every letter, for small names. `text` shrinks to 70 % to fit, then runs over
  rather than cut. `words` draws all or nothing and says which. `best` takes the first
  wording that fits. `width` is the same at every scale. Below 16 pixels the
  foot, the x and the capital stand on whole pixels.
  `write` stands on a line you name and takes an alpha for thin print.
  In a test, `c.listed = true` before the paint and `c.crossed()` after it name
  words that stand on other words. To paint inside a smaller area use `narrow`
  and `defer c.widen(...)` there: a canvas from `only` keeps its words to itself.
  Characters: ASCII, ° · – × ∞ −. Any other shows as a question mark.
- Colors are 0xRRGGBB. `mix` blends as a web page does. `Ink` adds up as light
  does: use it for lamps and materials, where a plain blend looks dull.
  `contrast` and `readable` tell whether words can be read (4.5 or more).

The letters are under the SIL Open Font License, see OFL-Inter.txt,
OFL-ArchivoBlack.txt and OFL-ShareTechMono.txt.
