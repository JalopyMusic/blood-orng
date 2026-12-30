# A game loop with timed MIDI output

This headless Blood example reads a replay file. ORNG clocks schedule four
50 ms taps per press. The receiver records the timestamp on each acknowledged
ORNG outbox delivery. No audio, device, window or real-time sleep is involved.

## Run

Run from the root of the repository.

```sh
blood build gameinput.main --offline --frozen -o build/game
build/game examples/gameinput/inputs/pause.txt 250 1204001 17 83 150
python3 -I examples/gameinput/check.py "$PWD/build/game"
```

Arguments are the file, gap in ms, exclusive end in ms and one or more
positive update widths in ms. Widths cycle. Use 250 or 1000 for the gap.
The 1 kHz clock accepts exact integer divisors of 2500000 above 50 ms.
Run long enough for the last release. Ending a replay truncates its output.

Each input row has four unsigned decimal fields in time order, for example
`125 144 73 111`. The fields are elapsed ms, command, key and velocity.
Commands 144 and 128 press and release a key on channel one. Velocity zero
on 144 also releases. Release cancels pending taps for that key. Another
press replaces it. Command 252 stops all current actions. Use zeroes for
unused fields. Commands 1 and 2 freeze and resume the game clock. Even a
partly spent gate keeps its remaining time. Input is processed before
scheduled edges at the same millisecond. An explicit stop or release can
silence a sounding key while paused.

Output columns are elapsed delivery ms, status, key, velocity, update start,
offset and update width. Updates are half-open. The separate Python test
steps through each millisecond and compares every delivered edge and byte.
The sibling Blood tests cover input validation, ordering and clock insertion.
The simulated receiver acknowledges one message at a time. It does not
exercise backpressure or route events into a DAW.
