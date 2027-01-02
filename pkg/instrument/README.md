# Follow the host clock

Use `orng.instrument` with `orng.notes` to interpret timing and expression in an instrument. The package translates event records. Your host still supplies those records and audio.

The [pedal and loop example](../../examples/pedalloop/main.blood) distinguishes a continuous block from a seek back to the start. Pass the true block size to `Playhead.follow`. The first running block counts as a jump. A missing tempo or position stays absent. Never guess the position by treating a missing value as zero.

Owner IDs distinguish sources on the same channel. A note kept by the pedal should survive an ordinary block boundary. At a deliberate hard cut, reset the pool to discard the old voices. To release them gently, disconnect the owner and keep rendering the tails.
