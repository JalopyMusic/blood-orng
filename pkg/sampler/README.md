# Read a recording and control its playback

Choose a source by how much audio should stay resident.

- For PCM you already have, call `prepare` once on a worker. Share the
  resulting clip. A separate cursor keeps each playback position.
- For a file, call `open_audio` and defer `close`. Use `page` for a range
  or `clip` to load a whole short source. The latter can convert a
  fractional file clock. Marker and page positions use native file frames.
- For long files at native speed use `stream`. For tuning, looping or
  rate conversion use `deck`.

A cursor belongs to one playback position. Keep it with the corresponding
clip and your own event ID. The caller decides when to start, retune,
release, replace or mix it. Read in source frames, with the end excluded.
Split render blocks at control changes. A clip can have multiple cursors.

If an editor replaces the audio, update the cursor between blocks. Use
`cursor.rebind(new_clip)` when the cue stays at the same source frames.
Use `cursor.relocate(new_clip, first)` when an earlier edit moved the
cue intact. Pass the new start of the trim even during reverse playback.
Both keep the fractional position and loop timing. The new clip must
match the old sample rate and channel count and contain the whole trim.
On success, render with the new clip. On failure, keep rendering with
the old one. The cursor cannot check whether the sound itself changed.
See the [dialogue preview](../../examples/aligncue/main.blood).

A deck reserves four blocks of interleaved samples. At 1,024 frames per
block, two channels take 64 KiB of sample storage. Request missing windows
before consumption. Let a loader fetch them, then supply them to the owner.
Retire rejected and spent windows off the audio thread. In a callback,
check the delivered frame count. Starvation silences the suffix and preserves
the source position. End means playback finished.

A worker observing a changed file must notify the owner to invalidate the
deck before accepting later deliveries. Plain supply reads a snapshot.
Use checked supply on a worker when the file may have changed.

## Split the work between a loader and a callback

Create the deck on a worker with `file.deck(trim, .Forward, .Once, 48000,
0.0, .Sinc, 1024)?`. Transfer it to the audio owner. Wire the following
functions into your existing queue and callback.

```blood
// On the owner, poll slots 0 through 3. Keep at most one outstanding
// request per slot and retry after a rejected delivery.
fn request(d: orng.sampler.Deck, slot: u64) -> Option<orng.sampler.ReadAhead> {
    d.request(slot)
}

// On the loader, with the same source file the deck was built from.
fn load(w: orng.sampler.Wave, job: orng.sampler.ReadAhead) -> orng.sampler.Window
    needs { std.sys.Fs } fails { std.sys.IoError, orng.sampler.WaveError } {
    w.fetch(job)?
}

// On the owner. Return the borrowed window to the loader either way.
fn deliver(mut d: orng.sampler.Deck, page: orng.sampler.Window) -> bool {
    d.supply(page)
}

// Once per callback segment, even when no delivery is ready.
fn render(mut d: orng.sampler.Deck, mut out: [f64]) -> orng.sampler.Pulled
    fails { orng.sampler.WaveError } {
    d.pull(mut out)?
}
```

Prime the first pages before starting playback. Pass a whole number
of interleaved frames. Mix the returned frame count, poll requests again
after travel, and stop scheduling after `.End`. On `.Starved` retry at
the next callback without waiting.

For pitch inspection call `clip.fundamental(span, orng.sampler.PitchRange {})?`
on a worker. Choose a steady monophonic span containing at least three
cycles and 25 ms. A missing estimate is normal for unvoiced material.
Clarity measures repetition, so check the reported octave by ear.

## Reading files from other writers

A CAF chunk may have an extra zero byte after an odd length. An odd
WAV data chunk may run directly into a metadata header. Once the format
and audio are complete, a truncated metadata tail stops the scan. Check
for missing markers before relying on a loop. An incomplete audio frame
is still an error.

For a WAV saved from a pipe with both RIFF and data sizes set to
`0xffffffff`, the last data chunk runs to the physical file end.
Use a finalized WAV or RF64 file for metadata after the audio. The
reader needs a seekable file even when a pipe produced it.

## Budget for resampling

Linear interpolation reads up to two frames. Sinc uses a window with a
radius of 16 frames scaled by playback speed above unity. The player
shares weights between channels and advances the window and band phases
by rotation. It still reads up to 2,048 taps per output frame at 64×.
Budget for the highest simultaneous speeds. For a fixed extreme rate,
convert the clip on a worker before repeated playback. Linear interpolation
does not reject aliases when speeding up.

## Use from another repository

Grant `caps: [.Fs]` to the sampler dependency and include `.Fs` in the
package ceiling. Blood checks the whole dependency even when you only
use in-memory playback. A cursor itself has no file operations.

Pin `orng.slices` from `pkg/slices` first, then `orng.sampler` from
`pkg/sampler` at the same revision. Both are direct Git dependencies in
the consuming package. Within a workspace, declare both dependencies by name.

## Write, recover and relink

Use `begin_take` for uncompressed float audio, or `begin_roll` to span
bounded parts. Supply new paths and checkpoint periodically. Recovery
writes a separate destination. For existing clips use `export_wave`
or `export_flac`. The integer encoders reject overloads unless saturation
is selected. Verify sample values, pitch metadata and cue positions on
reopen.

## Record into a reserved clip

Allocate and validate the clip once before streaming. Give the writer
exclusive access. Each write checks the complete block before copying,
without resizing or allocating. A partial frame, nonfinite sample or
out-of-bounds write leaves the previous audio intact. Positions are frames.

```blood
let clip = orng.sampler.prepare(std.Vec.filled(96000, 0.0), 2, 48000)?
let end = clip.write_frames(0, [0.25, -0.5, 1.0, -1.0])?
let play = clip.cursor(orng.slices.Span { start: 0, end }, .Forward, .Once, 48000, 0.0, .Linear)?
```

Keep the returned position for the next block. A single owner can write, then render the same clip within one callback.
Use separate storage for concurrent playback and recording. Finish old readers before reusing their storage.

## Refresh a waveform in bounded steps

Reserve storage once with a range at least as long as your widest view.
Use `restart` for another zoom level or recording. It retains the channel
count, resets progress without allocating and refuses a width that would
exceed the original storage. A refusal preserves the previous trace.

```blood
let work = orng.sampler.trace(orng.slices.Span { start: 0, end: 640 }, 2, 640)?
work.restart(orng.slices.Span { start: 90, end: 92 }, 320)?
work.push(90, [0.25, -0.5])?
assert work.ready() == 1
if work.read(0, 1) is .Some(c) { assert c.low.value == -0.5 }
assert work.read(1, 1) is .None
```

Only complete columns are readable. Feed whole frames from the same owner
and send copies of completed values to the display. Finish consumes the
trace, so omit that step when you want to reuse it.

See the [stereo alignment check](../../examples/aligncue/main.blood).
From the workspace run `blood test --frozen --engine native -k "stereo alignment"`.
