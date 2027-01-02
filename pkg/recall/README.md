# Remember input before an event

Add `Dep { name: "orng.recall" }` to a workspace package. Prepare once off the audio thread. A single owner can then freeze the most recent readings and drain them in small pieces without stopping the incoming feed. The [limiter log](../../examples/triggerlog/main.blood) uses one channel of gain readings.

```blood
namespace tryit

pub fn main() -> u8 fails { orng.recall.Error } {
    let h = orng.recall.prepare(2,48000)?
    if !h.listen([0.1,0.3,0.2,0.4]) || !h.freeze() { return 1 }
    if !h.listen([0.3,0.5]) { return 2 }
    let pair = [0.0f64; 2]
    if h.read(mut pair) != 1 { return 3 }
    if pair[0] != 0.1 || pair[1] != 0.3 { return 4 }
    if h.pending() == 1 && h.available() == 1 { 0 } else { 5 }
}
```

Counts are frames, with 1 to 64 interleaved channels. Two f64 rings cost 16 bytes per frame per channel, at most 16,777,216 values per ring. An invalid shape fails preparation. A partial input frame rejects the whole block. Listening retains the newest frames. Freezing an empty interval or freezing while a reader still has frames returns false without changing either interval.

Read consumes the oldest frozen frames first and returns the number copied. It never touches a partial output frame or an unused suffix. Limit the output slice for bounded drain work. Discard abandons the frozen remainder. Forget excludes live input before a transport change, leaving the frozen history alone. Neither operation wipes memory. Freeze, discard and forget take constant time. Listening and reading run in proportion to the number of frames copied, without allocating, locking or doing file I/O. Pass copied frames through your own queue if a different thread needs them.

Run `blood test --frozen --engine native pkg/recall examples/triggerlog`. As a check, offset the frozen start by one frame in a spare copy. The wrapped stereo test should report 3 where it expected 2.
