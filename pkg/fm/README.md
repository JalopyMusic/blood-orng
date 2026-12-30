# FM synthesis

`orng.fm` is a six-operator FM voice. `Voice` is one note with its own output. `Bank` plays up to 32 notes of one patch into one mono output and is faster. The library has no dependencies. Your plug-in decides about tuning, which note gets which slot, pedals, level and mix.

## Try a change in your own folder

In a new directory, set `sdk` to the path of the checkout. Both editable packages must be members of the same writable workspace. Give the compiler a writable cache outside that workspace.

```sh
blood new playnote
cp -R "$sdk/pkg/fm" fm
printf 'Workspace { members: ["playnote", "fm"] }\n' > workspace.blood
(cd playnote && blood pkg add ../fm --offline)
```

Replace `playnote/main.blood` with this caller. Double the 1.4 for a brighter attack, or change 3.0 to 3.014 to let the upper partials drift.

```blood
namespace playnote

pub fn main() -> u8 fails { orng.fm.InvalidRate } {
    let p = orng.fm.Patch.pair(1.0, 3.0, 1.4)
    p.ops[0].velocity = 0.8
    p.ops[0].env = orng.fm.Envelope { attack: 1.0, decay: 310.0, sustain: 0.1, release: 70.0 }
    p.ops[1].env.attack = 3.0
    let v = orng.fm.Voice.new(48000, p)?
    v.on(220.0, 0.85)
    let energy = 0.0
    for frame in 0..48000 {
        if frame == 8000 { v.perform(0.65, 0.7, 30.0) }
        if frame == 16000 { v.pitch_to(246.942, 50.0) }
        if frame == 32000 { v.off() }
        let x = v.step()
        energy += x * x
    }
    if energy > 100.0 && !v.active() { 0 } else { 1 }
}
```

```sh
blood check --frozen
blood test --engine native --frozen
blood build playnote.main --release --frozen -o play
./play
```

This smoke test returns zero on nonzero output and a complete release.

## Play up to 32 slots into one mono output

Use `Bank` for notes on the same patch. Build it once outside the callback.
The host owns note allocation, sustain and gain. Send a pedal-held note's
`off` when the pedal lifts. Split the destination at each event offset.

```blood
let bank = orng.fm.Bank.new(96000, p)?
let out = [0.0f64; 128]
bank.on(7, 220.0, 0.85)
bank.on(12, 330.0, 0.71)
bank.render(mut out[0..37])
bank.perform(7, 0.74, 1.3, 6.0)
bank.pitch_to(12, 349.23, 40.0)
bank.render(mut out[37..97])
bank.off(7)
bank.render(mut out[97..128])
```

`on`, `off`, `pitch_to`, `perform` and `active` take the slot number first
(0 through 31). Other indices ignore events and report inactive. Controls
persist as on `Voice`. A slot remains active through release and drain.
Continue rendering until every slot is inactive. A zero-length slice does
nothing. Muting the output while notes play still requires advancing time.

`render` overwrites the slice with the unscaled sum. Reserve headroom. Each
full group uses four lanes of f64 arithmetic. A three-note remainder
uses a padded vector and mixes only three lanes. One or two remaining
notes and control or envelope edges use the scalar
path. A shared linear decimator after summation keeps the same impulse
centre at 44 frames. Summing in a different order can change rounding.
For individual outputs, panning or independent patches use separate voices.

The bank keeps packed state across calls. [`checks/fmcarry`](../../checks/fmcarry) prints the actual
Bank and Voice storage sizes for the target. Rendering uses a fixed 512-value
mix buffer on the stack plus local state. No worker thread or lookahead is
required. Measure in the intended host with its actual block size and event
density. Short segments and many envelope transitions cost more per frame.

## Public signatures

Run `blood map --sig pkg/fm` and `blood show --sig --docs orng.fm.Operator orng.fm.Envelope`. The names below belong to `orng.fm`.

```blood
pub const LATENCY: u64
pub struct InvalidRate { pub hz: u32 }
pub struct Envelope { pub attack: f64, pub decay: f64, pub sustain: f64, pub release: f64 }
pub struct Operator {
    pub ratio: f64
    pub offset_hz: f64
    pub amount: f64
    pub velocity: f64
    pub tracking: f64
    pub feedback: f64
    pub inputs: [f64; 6]
    pub output: f64
    pub env: Envelope
}
pub struct Patch { pub ops: [Operator; 6] }
pub struct Voice
pub struct Bank
pub fn Bank.new(hz: u32, patch: Patch) -> Bank fails { InvalidRate }
pub fn Bank.active(b: Bank, k: u64) -> bool
pub fn Bank.on(mut b: Bank, k: u64, hz: f64, velocity: f64)
pub fn Bank.off(mut b: Bank, k: u64)
pub fn Bank.perform(mut b: Bank, k: u64, expression: f64, index: f64, ms: f64)
pub fn Bank.pitch_to(mut b: Bank, k: u64, hz: f64, ms: f64)
pub fn Bank.render(mut b: Bank, mut out: [f64])
pub fn Operator.sine(ratio: f64, output: f64) -> Operator
pub fn Patch.empty() -> Patch
pub fn Patch.pair(carrier: f64, modulator: f64, beta: f64) -> Patch
pub fn Voice.new(hz: u32, patch: Patch) -> Voice fails { InvalidRate }
pub fn Voice.active(v: Voice) -> bool
pub fn Voice.on(mut v: Voice, hz: f64, velocity: f64)
pub fn Voice.off(mut v: Voice)
pub fn Voice.perform(mut v: Voice, expression: f64, index: f64, ms: f64)
pub fn Voice.pitch_to(mut v: Voice, hz: f64, ms: f64)
pub fn Voice.step(mut v: Voice) -> f64
```

## Route six operators

1. Start with `Patch.empty()`. Replace any silent slot with `Operator.sine(ratio, output)`. Each new sine starts at full amount, sustain 1, instantaneous attack and decay, 80 ms release and no modulation. A zero output still sends to later operators.
2. The rows run from 0 to 5. Set `p.ops[4].inputs[1] = 1.2` to feed operator 1 to 4 at 1.2 radians per unit of signal. Only earlier slots contribute. Branch, sum and stack freely within that order. Each operator can also feed back the mean of its two previous internal outputs. Negative depths invert the contribution.
3. Each signal is its envelope times a sine of accumulated phase plus modulation. Multiply incoming depths by the performance index, then add feedback separately. `Patch.pair(11.0, 10.0, 0.9)` uses operator 0 as modulator and 1 as carrier. At a 1000 Hz root this gives 11 kHz and 10 kHz with a 9 kHz peak deviation at steady state. Varying the envelope or pitch also changes instantaneous frequency.
4. Mix the signed output sends, then apply expression. No automatic headroom or limiter. Leave space for stacked carriers, other notes and filter overshoot. Changing a patch after construction leaves existing voices alone.

| Control | Interpretation and clamps |
| --- | --- |
| Pitch | Positive note and slide targets clamp to 1–20000 Hz. Multiply by ratio 0–64, then add offset ±20000 Hz. Ratio zero gives fixed Hz. Each phase increment clamps to 0–0.45 of the internal rate. |
| Level | Amount 0–1. At note-on scale by `(440 / key_hz)^tracking`, clamp to 0–1, then multiply by `1 - velocity_sensitivity * (1 - strike)`. Tracking is −2 to 2. Velocity sensitivity and strike are 0–1. |
| Shape | Attack, decay and release are 0–60000 ms rounded to the nearest internal tick. Rise linearly to peak, fall exponentially to sustain fraction 0–1, then release exponentially from the current level to exactly zero. Zero time is an immediate edge and can click. |
| Depth | Input ±16 radians, feedback ±4 radians, signed output ±1. Expression 0–1 and modulation multiplier 0–4 start at 1. Use small depths first. |
| Invalid input | Nonfinite patch fields become zero. Nonpositive or nonfinite pitch and nonfinite strike are ignored. A valid pitch with zero or negative strike releases. Nonfinite ramp time ignores the event, nonfinite performance targets leave that control alone. |

## Schedule and drain

Send events **before** the frame they change. Call `step()` once per host frame. Fresh notes start at zero phase. Retriggers during a note or tail preserve phases, filter history and current levels. Pitch changes immediately on note-on. For legato, use `pitch_to` instead. It ramps linearly in Hz without retriggering or resampling key tracking. `perform` ramps both controls from current values. Use 5–20 ms for ordinary edits. All ramps run at 4× during active frames and pause at idle. Expression and index persist across keys.

`off()` is idempotent. Keep stepping while `active()` is true, including the longest enabled release plus 88 drain frames. Delay parallel dry audio by **44 host frames** (0.917 ms at 48 kHz). This is the impulse centre. The symmetric filter rings before and after that centre. For aligned exports render the extra frames before trimming the lead. For a rate or patch change prepare a second bank and crossfade at a common output clock. There is no in-place rate switch.

## Bandwidth and cost

- Accepted integer rates are 44100–192000 Hz. Start at 48000. The filter uses a 33-tap and a 161-tap symmetric halfband in series, with no mode switching. The measured pass band extends to 0.45 times the host rate. The transition spans 0.45–0.55 with half amplitude at 0.5. At 44.1 kHz the 21 kHz sideband is already in transition.
- Fourfold oversampling cannot recover components folded inside the generator. Deep cascades, strong feedback, abrupt edits or ratios far above the played key can still alias. Test each patch at its highest key, hardest strike and largest performance index. A higher host rate moves the transition and changes the duration of feedback memory.
- Preallocate. Avoid copying a bank per sample. The heap and buffer counters in the tests cannot measure ordinary value copies. Earlier offline runs with 32 separate dense voices exceeded the duration of the rendered audio at 48 and 96 kHz. Neither these results nor a successful sample comparison predicts callback timing.

Run `blood test --engine native --offline --frozen` from the root of the repository. [Spectral checks](spectrum_tests.blood) cover stationary tones, coincident wanted and folded frequencies, rising and falling chirps, unfiltered and muted controls. [Filter checks](filter_tests.blood) recover all four impulse phases. [Performance checks](performance_tests.blood) exercise timed controls, release, retrigger and an allocating control.

[`checks/fmcarry`](../../checks/fmcarry) plays a score with a pitch slide on the Bank and on seven separate voices, in blocks of many sizes. Both must match to 1e-10, and at two rates also [twelve numbers from a separate calculation](../../checks/fmcarry/clock.blood). Its `late` run ends one note a frame too late and must fail. [Another test](../../checks/fmcarry/pitch_tests.blood) measures the pitch of 1500 Hz and 3000 Hz carriers.
