# One list for a window

Build a slice of `orng.hands.Control` in paint order. Give each a permanent
numeric ID, role, name, value in words, rectangle in points and numeric value.
Use those same entries for painting, hit testing, host edits, accessibility and
tests. Keep the words current in your formatter when the value changes.
The product owns text, units, geometry and all drawing. A Choice has one entry
per option, with the same ID and a different integer option. It stores the
selected option as a number. All other IDs are unique and use option -1.
Group defaults to ID. Set it explicitly for arrow navigation or step painting.
Meters and disabled entries cannot be pressed.

Create one `hands()` per editor. Call `handle(mut h, mut items, event)` on
the UI thread, dispatch the returned actions in order and return unused events
to the host when `h.used` is false. The list already reflects an edit. Apply the
host's answer to it, including restoring the accepted value if refused.
Use `focused`, `held`, `hovered` with the ID, and the option of a choice. Invalidate the union of
old and new footprints for changing values, focus, holds and hover.

- Event coordinates and optional minimum target size are logical points.
  Send an exact u64 pointer ID, time in nanoseconds, modifiers (Shift bit 1),
  pressure from zero to one or -1 if unavailable. Use key None for pointers.
  Wheel steps are signed. The most recently drawn direct hit wins before
  considering an enlarged finger target.
- Up to 32 simultaneous captures. Press, Move, Release and Cancel address
  one contact each. Send CancelAll on focus loss and before tearing down the
  list. Reordering or moving entries keeps the same capture by ID and option.
  Send KeyDown and KeyUp for physical keys. Escape restores continuous edits.
- Dial, Across and Upright edit normalized values. Dial travel is 200 points,
  ten times further with Shift. Toggle and Choice send one complete host edit
  per change. A stroke across grouped toggles sets the others to the same state.
- Button and Pad send Down, optional Pressure and Up or Cancel. Pad permits
  several fingers on the same entry. Sound decides latch, velocity and timing.
  Preserve the order of these messages, including short taps between blocks.
- For Custom, use Begin, Perform and End as for a dial. On Move, map the action's
  coordinates with your own function and store the result in the entry before
  sending it to the host. Use the supplied value on keyboard actions and Escape.
  Inspect phase on End to distinguish cancellation. See hands_tests.blood.

Call `valid(items)` after defining the layout. Ambiguous targets cannot start
a pointer edit. A disabled entry blocks a direct press even beside an enlarged
touch target. A stroke visits intersected steps in travel order.

If the host refuses Begin, call `refuse(mut h, mut items, id, accepted)`
and discard the rest of that rejected edit. Cancel instead closes a real edit
and sends End. Space and Return activate controls reached by keyboard.
After a pointer press they go back to the host.

## Whole-window input

Keep `width`, `height`, `x`, `y` and `target` in points. Carry `button`,
`clicks`, `letter` and `flags` unchanged. Buttons above 1 are left for
the product or host. Preserve both wheel distances in `dx`, `dy`, right
and down positive. A Wheel action includes both, and its value in steps
is `-dy/40` when dy is supplied. Existing discrete callers may pass
`steps` directly. For a pinch pass the zoom factor, normally 1, with the
Wheel phase. The flags PRECISE, REPEAT and MOMENTUM are independent bits.
Call `leave(mut h)` when hover leaves the window. It keeps captures alive.

Use the host parameter index when returning edits to the host. Look it
up from the stable ID. A visual index can change at any time, several
choices may select one parameter, and a meter has no parameter at all.
For accessibility, identify the element by ID and option and read
`name`, `words`, `area`, `role`, `enabled`, `value` and `step` from
the current list. The focus query remains separate from activation.

## Pressure while held

Use one `ContactPressure.new()` per destination if the newest finger takes
over. Call `begin(pointer, initial)` on Down, `change(pointer, pressure)`
on Pressure and `end(pointer)` on Up or Cancel. On CancelAll replace the
whole value with `ContactPressure.new()`. Use a suitable initial force when
the input device cannot measure one. Later negative readings leave the
last measurement alone.

`value()` gives `.Some(0.0)` for a resting finger and `.None` after
release. A resting finger may press again without another Down. When a
second finger takes over, lifting the first cannot release the second.
To track simultaneous fingers on one surface use one value per contact
instead. See [a stylus light](../../examples/pressurelight/light.blood).
