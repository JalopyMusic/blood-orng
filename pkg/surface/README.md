# Retain a picture

Use one `orng.surface` per drawing thread and view. Create it with `surface()`. Call `resize(mut s, width, height)` in backing pixels before drawing. A changed size queues a full repaint. Zero sizes and buffers above 256 MiB are refused and leave the old image intact.

Call `dirty(mut s, rect(left, top, right, bottom))` for both old and new footprints, including labels, shadows and focus. Use `invalidate(mut s)` when the changed area is unknown. Overlaps merge. More than 32 separate rectangles fall back to a full repaint.

Pass one monotonic nanosecond reading to `frame(mut s, now_ns, paint, upload)` per frame. Bind your own state in the callbacks. Both run synchronously.

* `paint(mut pixels, width, height, left, top, right, bottom, now_ns)` writes 0x00RRGGBB words into the whole retained buffer, only inside the given rectangle. Rebuild the background too. Coordinates are absolute backing pixels, from the top left, excluding right and bottom. Return 1 for success.
* `upload(pixels, stride, area)` copies only the indicated rows and columns from the same buffer. Stride is the full width in words. Return true for success.

A clean frame calls neither function and returns 0. Success returns the number of rectangles. A refused paint or upload retries the full picture once. A full failure returns -1 and leaves a full repaint queued. Present only a successful frame. See [the tests](surface_tests.blood) for a caller.

## Using the shared drawing package

Use `canvas_frame(mut s, now_ns, scale, paint, upload)` to draw in points.
The scale is backing pixels per point. A zero or nonfinite scale leaves damage
pending. The painter borrows the retained buffer during the call. No temporary
picture is required. The upload callback is the same as for `frame`.

```blood
fn paint(mut c: orng.draw.Canvas, _now_ns: u64) -> i32 {
    c.fill(c.area(), 0.0, 0x18191c, 1.0)
    c.text("Ready", c.area(), 14.0, .Regular, .Center, 0xf0f0f0)
    1
}
```

Prefer canvas methods for normal shapes and text. A custom pixel loop uses
`c.damage()` and indexes `c.px` with the full stride `c.w`.
