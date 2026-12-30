# Plan a render in blocks

`orng.hosting` does the arithmetic of a host: how long the next block is, where an event falls inside it, and which samples to keep when a plug-in adds latency. It loads no plug-in and has no dependencies.

```blood
namespace planrender

pub fn main() -> u8 {
    // 1000 frames through a plug-in that is 64 frames late, in blocks of 128.
    let length = 1000u64
    let latency = 64u64
    let cursor = 0u64
    let kept = 0u64
    while cursor < length + latency {
        let block = orng.hosting.block(48000, 128, length + latency, cursor)
        if orng.hosting.compensated(block, latency, length) is .Some(span) { kept += span.frames.to_u64() }
        cursor += block.frames.to_u64()
    }
    if kept == length { 0 } else { 1 }
}
```

- Process a block only when it is Ready. End means you are done. Invalid means a sample rate or block size of zero, or a cursor past the end.
- Feed silence after your input ends, until length plus latency. Count the tail you want to hear in length.
- `offset(block, frame)` gives an event's place in the block. The block's last edge belongs to the next one.
- If the latency changes, stop and plan again.

## Controls while nothing plays

A knob turned while playback is stopped still has to reach the plug-in before you save. `controls(pending, audio)` says how: Process sends it with the next block, Flush sends it now without sound, Busy means the plug-in is in use, so ask again. Keep the change until it has arrived.
