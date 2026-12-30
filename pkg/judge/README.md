# Compare two sounds

`orng.judge` compares two recordings sample by sample and tells you the largest difference, the average difference and where the first one is. Use it in tests: render, change your code, render again. It reads numbers, not files, and has no dependencies.

```blood
namespace samesound

pub fn main() -> u8 fails { orng.judge.CompareError } {
    let report = orng.judge.compare_mono(48000, [0.5, 0.0], [0.5, 0.125])?
    let .Some(first) = report.first_diff else { return 1 }
    if !report.identical && report.peak_delta == 0.125 && first.frame == 1 { 0 } else { 1 }
}
```

- `compare_mono`, `compare_stereo` and `compare_interleaved` take whole recordings.
- `Comparator` takes them in pieces, for long renders.
- The report has numbers and no opinion. You decide what is close enough: `report.peak_delta < 0.001`, or `orng.judge.exact(report)`.

Different length, a sample rate of zero or a number that is not finite is an error, not a difference. Use it offline: an error may allocate.
