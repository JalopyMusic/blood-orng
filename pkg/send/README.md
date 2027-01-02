# A stereo send with independent tails

Use this when several sources share a return but only some of them should echo. Add `orng.send` and `orng.sound` to the consuming package in a workspace. The [talkback example](../../examples/cue/main.blood) keeps the undelayed channel out of the return.

```blood
let d = orng.send.stereo(orng.sound.Rate.new(48000)?,2000.0,250.0)
let wet = d.step(1.0,0.0,0.35)
assert wet.0 == 0.0 && wet.1 == 0.0
d.time(300.0)
d.restart()
```

Prepare off the audio thread. Each side reserves an f64 ring of ceil(rate × maximum seconds) + 2 samples. Times clamp to 1–8000 ms and the prepared maximum. Only preparation allocates. Step once per frame, passing zero input for a closed send while the tail continues. Sum each dry voice once and add the returned stereo pair at your desired level. Echo bounds the input at ±32 and feedback at ±0.995. Nonfinite audio or feedback becomes zero.

A time change crossfades the two taps over 8 ms, even just after a restart. Each tap masks samples that predate the restart before they reach the feedback loop. Restart clears both lines in constant time. Use it for a transport discontinuity. To let a tail die away, keep stepping with zero input.

Run `blood test --frozen --engine native -k 'stereo send' -k 'speech cue'`. In a spare copy remove the reset of valid in Echo.restart. The restart test must report old audio after a transport change.

At a fractional delay, the first eligible frame may straddle the restart. The return keeps the first new sample's share and treats the earlier share as zero. Compare a fresh and a restarted return at 44.1 kHz with a 1 ms tap.
