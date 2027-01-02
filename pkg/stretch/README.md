# Fit a clip to a new timeline

For percussion, pass two equally sized lists of frame positions to
`orng.stretch.beats`. Both lists must increase strictly. Each source
attack lands at the corresponding target frame. The lead-in is skipped.
A shorter interval trims the tail and a longer one leaves a gap. The
last argument sets the fade in frames. Before a delayed attack a short
copy of the preceding tail fades up inside that gap. The first frame of
each attack keeps its original level across channels. Use zero for silence
in the whole gap and hard cuts.

For one sustained note at a time, `orng.stretch.stretch(clip, length, semitones)`
changes the pitch and returns the requested number of frames at the
original rate. The overlap search uses the same timing across channels.
Chords can acquire extra tones or flutter. Vocal formants can move.

Both operations allocate new clips offline. Duration changes for sustained
sound are bounded to a quarter through four times the input and pitch to
two octaves either way. Use rates from 8 to 192 kHz. Each intermediate
clip is limited to 16,777,216 sample values. Very short clips can be too
short for an overlap and return a settings error.

Pin `orng.slices`, `orng.sampler` and `orng.stretch` at the same revision.
The algorithm uses only memory. Grant `.Fs` to the sampler and stretch
dependencies because Blood checks the file APIs in the shared clip package.

See the [stereo alignment check](../../examples/aligncue/main.blood).
From the workspace run `blood test --frozen --engine native -k "stereo alignment"`.

## Replace a preview without waiting for its full render

For sustained audio at unchanged pitch, use
`orng.stretch.retime(clip, frames) { at => ... }?`. Return true from
the callback when the preview is no longer wanted. The answer is then
`.None`, never a partial clip. Otherwise it is `.Some(clip)` with the
same samples as `stretch(clip, frames, 0.0)`. Invalid settings still fail.

`at` estimates output frames, from zero during preparation to the target
length during final gain adjustment. Several calls can report the same
position. Use a cheap cancellation check such as an atomic load.
The contour and gain loops poll every 2,048 frames. The alignment search
polls on each hop and at most every 128 candidate offsets inside a hop.
A synthesis hop writes at most 3,840 frames. These bounds cover DSP work.
Allocation, final clip validation, an unchanged-length copy and thread
scheduling have no wall-clock guarantee. Keep the worker alive until its
owner has requested cancellation and joined it. See the picture cue example.
