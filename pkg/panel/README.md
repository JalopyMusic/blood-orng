# Draw a hardware panel

`orng.panel` paints the parts of a physical instrument into a pixel buffer you already have: moulded plastic, rubber pads, knobs, keys with lit lettering, a fader, lamps, printed legends and a small display with its own pixels. You give sizes in millimetres and one lamp. It is sharp at every pixel density because every part is computed per pixel, with no pictures to scale.

"A rubber pad, 14 mm, lit orange":

```blood
let view = orng.panel.View { w: 640, h: 480, scale: 8.0, left: 0.0, top: 0.0 }
let light = orng.panel.Light.studio()
let pad = orng.panel.Pad.square(10.0, 10.0, 14.0).lit(orng.draw.ink(0xff7a1a), 1.0)
pad.paint(mut pixels, view, view.whole(), light)
```

Windows are measured in points, parts in millimetres. `View.window(width, height, pixels_per_point, 4.0)` makes a millimetre four points, close to life size on a desk screen. `View.fit(width, height, mm_w, mm_h, margin)` shows a whole panel centred at whatever size the window has. `view.place(px, py)` turns a click into millimetres.

Inside a paint call that already has a canvas of `orng.draw`, paint a part into it with `View.on(c, 4.0)` and `Rect.of(c)`:

```blood
pad.paint(mut c.px, orng.panel.View.on(c, 4.0), orng.panel.Rect.of(c), light)
```

Colours are `orng.draw.ink(0xRRGGBB)`. Flat ink and lettering go through `orng.draw`, so they look and cost the same as in every other look.

`pixels` is `width × height` words of `0x00RRGGBB`, top row first. `scale` is pixels per millimetre. `left` and `top` say which millimetre lands on the first pixel. The third argument is the rectangle to paint, in pixels. A part never touches a pixel outside it.

## Seen like a photograph

A drawing shows a panel from straight above. A photograph is taken a little from the front, and that is most of what makes a panel look like a thing: tall parts show their near side, in shade, and sunk ones their far wall.

```
let v = orng.panel.View.window(width, height, pixels_per_point, 4.0).seen(0.0, -0.3)
```

`seen(ex, ey)` says how far a point 1 mm above the panel appears moved: `0.0, -0.3` is an eye toward the front edge, about 17 degrees from straight above. Knobs, wheels, pads, keys and the fader's cap follow by themselves. Feet, outlines, shadows and `bounds()` stay, so the places you give to `orng.hands` do not change. A `Relief` shows a straight side under its shoulder when you give it `wall` in mm, a `Key` when you give it `side`.

## The parts

| Part | You say | It draws |
|---|---|---|
| `Relief` | a `Shape`, `rise` above or below zero, a `Material` | anything raised or sunk: a body, a well, a socket, a hole. Shoulder, shadow and contact shade follow the lamp |
| `Pad` | place, size, rubber, `lit(colour, level)`, `pressed(0..1)` | a rubber pad. Its lamp shines through the rubber from the middle and spills a little round the edge. Pressed, it sinks and its shadow shortens. A thick pad stays grey and shows its lamp at the edge: `through: 0.06` lets little light through the face, `skirt` (mm) is the clear rim where the lamp shows as a line, wider on the side the eye looks at. `crown` bulges the face for a soft light, `mottle: 0.035` gives the rubber its soft clouds, `shade` darkens the shoulder |
| `Key` | place, size, cap material, glow, `level`, `press`, a word | a hard key in a socket. The lettering is dark at 0, readable at 0.35, bright with a halo at 1. `"REC\|HITS"` gives two lines, `bar` a lamp across the foot in `bar_glow`, `gap` is the dark slit round the cap (0.35 for a tight moulded key), `side` its straight side in mm, seen under the cap when the eye is off. `sign` puts a mark in place of the word, lit and sized as the word would be: `Sign.Stop`, `.Play`, `.Record`, `.Minus`, `.Plus`. `printed: true` lettering in paint that stays readable on a bright cap, in the colour `print` (near black, or near white on a strong colour). `letter` is the capital height in mm: give a whole row the same one, the size its longest word allows; 0 fits each key's own word |
| `Knob` | centre, foot radius, height, body, cap, bar, `ribs`, `turn` 0..1 | a cone with ribs, a cap and a raised bar. The body stays lit from the same side while bar and ribs turn. `pointer: false` gives an endless wheel, and `dent` (part of the radius, 0.17 is a fingertip) a finger dent in its top that goes round with it, so the eye sees it turn. `grip` is how deep the ribs are cut (0.25 for fine moulded lines). When only `turn` changes, have `turning()` painted again instead of `bounds()`: the shadow does not turn, and less than half the pixels are painted again |
| `Fader` | top of travel, travel, cap size, `value` 0..1 | slot, cap with a ridge, long shadow |
| `Lamp` | box, glow, `level` | a meter segment or status light with a soft spill |
| `Display` | lit area in mm, `cols`, `rows`, a frame of `cols × rows` colours | a display behind glass: your pixels, the grid between them when close, the frame's shade, a soft reflection |
| `legend`, `print` | text, place, capital height, alignment, colour, weight | lettering printed on the case, in Inter from `orng.draw`: bold from weight 0.09, as the names on a device are. Capitals, small letters, digits. `measure` gives the width in bold. Small sizes stand on whole pixel rows |
| `stroke`, `fill`, `arc` | millimetres and a colour | a line, a flat patch, a scale round a knob with a dot at each end |
| `outline` | a part's `shape()`, how far outside, a colour | a ring that follows the part: keyboard focus, hover. 0.45 mm outside and 0.15 mm thick stays inside every part's bounds |
| `dots`, `block` | display pixels | lettering and boxes inside a `Display` frame. `dots_width` gives the width of a word before you place it |

Sizes that belong to a part follow it: `Pad.square` sets shoulder, rise and spill from the pad's size, a `Key` shrinks its socket with its shorter side, a `Knob` is all shares of its radius. A 5 mm step pad and a 20 mm drum pad both look right.

Materials: `plastic`, `rubber`, `metal`, `satin`, `glass`, each from one hex colour. A flat surface comes back as exactly that colour, so a palette stays a palette. Change `gloss`, `tight`, `grain` or `mirror` on the returned value for your own surface. Nothing in this package knows a brand colour, a font file or a layout: two panels made with it share no look unless you give them one.

`Light.studio()` is a soft lamp above the upper left. `Light.from(x, y, z, ambient)` puts it anywhere. `.around(cx, cy)` makes the panel a little brighter toward the lamp, measured from the panel's middle. `.falling(cx, cy, 0.0017)` is a lamp close by: the light falls slowly across the whole case, which is what makes a drawn panel look photographed. Use one light for every part.

## Repaint only what changed

Every part answers `bounds()`: the millimetre box that holds everything it can change, its shadow and spilled light included. When a part changes, repaint that box and nothing else:

```blood
let area = view.touch(pad.bounds(), view.whole())
```

Ask for `area` to be painted again, in a plug-in with `WindowReply.damage`, and paint inside the rectangle you get back. Painting piece by piece gives the same pixels as painting once. Inside a rectangle, rebuild the background first, then every part whose bounds touch it.

A panel is quickest when it keeps two pictures per size: one with everything that never moves, and one that adds pads and keys at rest. A change of light then costs only `Pad.shine` or `Key.letters` over a copied rectangle. `Pad.body` and `Key.seat` paint the resting part. A part that is down is painted afresh over the first picture: put the bare picture back in its rectangle, then lay every resting part that reaches into it again in the order the second picture was made, with the part down. So its neighbours' shadows come back, and a pixel gets the same layers in the same order whichever rectangle is being painted. Where two shadows meet, another order is one step of colour off.

## What it does not do yet

- A display's own lettering (`dots`) is one stroke face in capitals, digits and `- + / . : < >`. Printed lettering has what Inter in `orng.draw` has: ASCII and a few marks, no accents.
- Shapes are boxes with round corners and circles. No free outlines.
- A full first paint is slow and happens once per size: a panel with sixteen pads, three knobs, a wheel, a fader, 23 keys and a display, 1616 × 1652 pixels, took 160 ms on an Intel MacBook and 70 to 90 ms on an M-series Mac. Changes after that are quick: on the Intel MacBook one pad 2.2 ms, all sixteen at once 15.7 ms, and four seconds of playing at 60 pictures a second (a pad hit every eighth picture, its light fading, wheel and knob turning, a playhead running) 10 ms a picture, the slowest 11.6. At half that density 2.6 ms a picture.
- No hit testing here. Give each part's place to `orng.hands` as a control in the one list, from the same numbers it is drawn from.
- A `Display` shown smaller than its own pixels averages them, so thin lines dim instead of vanishing. Letters in it need 2 display pixels of stroke to stay readable there.
- Painting is on the processor. Nothing here opens a window or a device.

## Paint a meter surround

Draw a base surface first, then call `uneven` with the same view and damage rectangle on every pass. The texture is fixed in panel coordinates, so repainting a strip after a meter changes matches repainting the whole face. Keep this work on the drawing thread. It uses temporary rows. Cell size is in millimeters. Strength ranges from zero to one. Grain below pixel size fades away.

```blood
let view = orng.panel.View.window(200,120,1.0,8.0)
let surround = orng.panel.boxed(3.0,2.0,18.0,10.0,2.0)
let pixels = [0x59636au32; 24000]
orng.panel.uneven(mut pixels[..],view,view.whole(),surround,0.6,0.14)
```

A positive `Knob.shadow` sets the cast length in millimeters. Zero keeps the automatic length. Invalidate the old and new bounds when it changes. The turning area stays the same.
