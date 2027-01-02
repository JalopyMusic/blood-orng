# Keep the input before a trigger

Feed interleaved PCM from any source. Positions count complete frames.
Allocate a `capture` and reusable `batch` buffers before input begins.
Give each take its own nonzero ID. Capacity must exceed the history
length, with enough extra room for the longest expected writer stall.

With a threshold, any channel can start recording. With `.None`, call
`punch` just before the first wanted frame. Either way, `seal` finishes
a triggered take. To keep only the rolling history after an unexpected
performance, call `recover` before triggering. It needs no later sample.
The trigger stays absent. To keep listening, switch to another buffer.

The capture has one owner. Copy from `cursor() - pending()` with
`copy_at`. Give the batch to a worker and call `ack` on the owner in
receipt order after successful processing. Never reuse a batch while
another thread holds it. A short `feed` means the queue filled. Retry
the suffix from `cursor()` after draining or report an overrun if the
live source cannot retry. No device, file or scheduler is required.

## When a device cannot retry

Prepare a stereo capture and batch off the audio thread. For a manual
start call `c.punch()?` before the first frame. The owner handles a block
as follows. Here `live` means that the next block will advance even if
the queue fills. An offline source should instead drain and retry.

```blood
let accepted = c.feed(first, input)?
if live && accepted < input.len() / 2 {
    let missing = c.seal_prefix()?
    // Report missing frames. The exclusive file end is c.cursor().
} else if last && accepted == input.len() / 2 {
    c.seal()?
}
if c.pending() > 0 && worker_free {
    c.copy_at(c.cursor() - c.pending(), mut batch)?
    // Hand off the batch. Do not touch it until the worker returns it.
}
```

On the owner, after the worker succeeds, call `c.ack(returned.receipt()?)?`.
With one batch in flight, repeat the copy and acknowledgement until
`c.drained()`. With several, keep an independent send cursor and acknowledge
in order. After a live overrun, start another take with a fresh ID for
subsequent audio. Never join across the gap. `seal` remains strict.

A nonfinite sample such as NaN refuses the entire input block. No frame
in that block counts as offered. Clean and retry at the original position
or report that block separately, seal any triggered recording through the
previous block and start a new take. Skipping ahead returns an order error.

## Listen again without allocating

Once a sealed or recovered take has drained, give the buffer a strictly
larger take ID and the first frame of the next input. Keep IDs unique
across buffers too. The threshold, channels and pre-roll stay the same.
A delayed receipt from the previous take cannot discard any new frames.
Use two buffers to keep listening while the first drains.

```blood
let c = orng.capture.capture(1, 1, 2, 4, 0, .None)?
let _ = c.feed(0, [0.1, 0.2, 0.3])?
c.recover()?
let pair = [0.0f64; 2]
let receipt = c.peek(mut pair)?
// Here the consumer accepted both samples.
c.ack(receipt)?
c.rearm(2, 3)?
let _ = c.feed(3, [0.4])?
```

See the [stereo alignment check](../../examples/aligncue/main.blood).
From the workspace run `blood test --frozen --engine native -k "stereo alignment"`.
