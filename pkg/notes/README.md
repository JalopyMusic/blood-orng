# Play one line or a keyboard

The example below uses only `orng.notes`. The [pedal and loop example](../../examples/pedalloop/main.blood) also uses `orng.instrument` for the transport clock.

Choose one owner per source lifetime and channel. Budget press records for displaced fingers as well as sounding voices. Prepare the pool before processing. Cloning it allocates.

```blood
let p = orng.notes.prepare(16, 64, 8)
let hand = orng.notes.Owner { source: 42, channel: 1 }
if p.press(hand, 7, 60, 0.8) != .Started(0) { return 1 }
if !p.express(hand, 7, .Bend(0.25)) { return 2 }
if p.off(hand, 7, 0.5) != .Ended(0) { return 3 }
```

Pair `press` with `off` by ID. Pair pitch-only `strike` with `key_up` newest first, even after Full. The two styles share pedals. Convert zero-velocity note-ons to releases before dispatch. Keep the original contact ID when remapping a pad. Use `up_at` and `choke_at` for timed pads. Sostenuto captures fingers only on its rising edge. All-off respects pedals. Use `disconnect` to release one source with its tails intact.

Use `ordered` once. Dispatch with `at` or `span` before the sample, on a monotonic frame clock. Handle rejections and keep future events. Check `history_complete` after a group. If false, recovery used final controls to choose victims. For mono call `follow` once after each entire group, apply its final edge and `step` once per sample. Join keeps the envelope running. Glide uses frames per slide or per octave.

For polyphony keep one strip per slot. Call `begin`, render your oscillator or unison stack, then `finish` before more events. Drain tails with silence. Reserve headroom for overlapping one-shots. For custom rendering keep a bridge per slot, report levels and retire only the original token. Reset the pool and strips together at a stopped boundary.

For a continuous damper configure the pedal-down release length on an idle envelope. Use `begin_damped` with that owner and normalized depth, including during release. Keep the binary sustain switch up for this style of playing. The pedal can slow a fading note until it reaches silence.
