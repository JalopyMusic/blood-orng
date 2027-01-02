# Record a bounded stereo source without waiting for disk

A recorder reserves eight bytes per stereo frame. It retains the entire
pass through the last sync, even if the disk stalls. Use it for short
takes from a live callback. For longer recordings drain batches from `orng.capture` into a file writer.

1. On a control thread call `open(prefix, rate, frames)` with a new prefix
   under an existing directory. Zero means setup failed. A nonzero handle
   owns one worker. Limit 16,777,216 frames. Give one owner the handle.
2. During recording call `append(id, first, stereo)` with consecutive blocks,
   starting at zero. Interleave left and right. A false return refuses the
   block in full. Stop and check state. A write failure is terminal.
3. Call `seal(id, frames)` with the exact accepted count, above zero. Wait
   for `state(id)` to show Ready before reusing audio or starting the next
   file. Poll between blocks. Saving can take longer than a block. Failed
   means the file cannot be relied on. Keep the original available.
4. On a control thread after the last callback call `close(id)` once and
   check its return. It waits for outstanding writes, including an unsealed
   prefix. No other owner may touch the handle during or after close.

## One owner, including status

Keep `append`, `seal` and `state` on the **same thread**. They all borrow
the same exclusive handle. Overlapping calls can refuse audio or return
Failed even if two callers only wanted status. The writer has a separate
reference and never touches this handle. To give ownership to another
thread, stop the old caller first. For example, after deactivation the
control thread can poll for a final receipt and then close.

For a meter, publish a copy through the host's normal meter exchange.
Call this on the producer after the block, and have the window read only
the published number. A window must never query the recorder directly.

```blood
let light = match orng.recorder.state(id) {
    .Ready => 0.0, .Recording => 1.0, .Saving => 2.0, .Failed => 3.0,
}
```

Files are exclusive float WAVs named PREFIX-1.wav, PREFIX-2.wav and so on.
An existing file fails the writer. Choose a fresh prefix per instance.
A checkpoint follows each second of audio. After abrupt termination use
`orng.sampler.recover_take` to a fresh file. Samples still in memory at
a crash can be lost. An empty pass creates no file.

Grant Fs, Clock, Scheduler and Env. The tests write synthetic audio in a temporary folder.

See the [stereo alignment check](../../examples/aligncue/main.blood).
From the workspace run `blood test --frozen --engine native -k "stereo alignment"`.
