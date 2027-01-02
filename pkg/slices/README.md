# Find and edit hits in a recording

Use `orng.slices` on a worker thread with interleaved floating point PCM.
Pass complete frames. For example, to convert the stereo `f32` buffer from
the stock audio package before analysis, use the following on the worker.

```blood
let decoded = audio.decode_wav(bytes)?
let pcm: Vec<f64> = [x.to_f64() for x in decoded.samples]
let settings = orng.slices.Detection { gap: 1440, limit: 16, floor: 0.01, rise: 2.0 }
let hits = orng.slices.detect(pcm, 2, decoded.sample_rate, settings)?
```

With an existing stereo buffer at 48 kHz, assign the first region like this.

```blood
let settings = orng.slices.Detection { gap: 1440, limit: 16, floor: 0.01, rise: 2.0 }
let hits = orng.slices.detect(pcm, 2, 48000, settings)?
if hits.starts.len() > 0 {
    let first = orng.slices.slice(hits.starts, pcm.len() / 2, 0)?
    // Read [first.start, first.end) in frames. Multiply by two for stereo indices.
}
```

At 48 kHz this asks for 30 ms between hits. The floor is a linear
amplitude and rise is relative to the local background. Analysis runs on
each channel, so opposite polarities cannot cancel a hit. Candidates
compete within the gap by relative rise. The limit then keeps the loudest
surviving hits by local peak. A steady tone at the start can have lower
priority. The result is chronological and `omitted` counts
extra cuts beyond the limit. Silence can return no starts.

For a quiet recording, scale the floor to its peak or normalize a copy
before detection. A recording 20 dB quieter needs one tenth the floor for
the same absolute crossings. Listen for missing soft hits over long tails,
especially with noise or reverb. On a quiet source try a lower floor.
A weak hit inside a ringing note can be missed altogether. In layered
material the analysis window can place a marker roughly 5 ms early.
Try a rise of 3 for filtered or distorted bass. Overlapping bright sounds can be missed
at rates below 11 kHz or above 48 kHz. Similar sharp steps repeated within
40 ms can be treated as a sustained waveform.

Edit the frame numbers directly. The first can be after frame zero.
`slice` validates the entire list before returning a span. Starts must
increase strictly and stay inside the recording. The last span reaches
the end. Resolve spans at assignment time to avoid rescanning on every
trigger. Use `divide` for equal regions, or `normalize` for a linked
in-place peak adjustment. Detection leaves the recording alone.

Analysis allocates scratch space proportional to the number of bins.
A bin is the integer sample rate divided by 1000, rounded down in frames.
Work in excerpts of at most 1,048,576 bins, with 1 to 64 channels.
At 48 kHz this is roughly 17 minutes. A longer recording or malformed
interleaving returns `Error.Shape`. Analyze overlapping excerpts and
discard duplicate boundary hits. Starting an excerpt midway through
a sound can introduce a false first marker.


See the [stereo alignment check](../../examples/aligncue/main.blood).
From the workspace run `blood test --frozen --engine native -k "stereo alignment"`.
