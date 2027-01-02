# MIDI

`orng.midi` reads and writes MIDI as bytes. It opens no device and has no dependencies, so the same code runs in a plug-in, a game or a test. List everything with `blood map --sig pkg/midi`.

| You want to | Start with |
| --- | --- |
| Read a MIDI file | `read_file`, `events`, `read_event` |
| Write one | `write.blood` |
| Turn bytes from a cable into messages | `cable.blood`, `wire.blood` |
| Know which notes sound, with pedals | `keys.blood` |
| Follow or send a clock, or time code | `clock.blood`, `timecode.blood` |
| Move between beats and samples | `tempo.blood`, `schedule.blood` |
| Per-note bend and pressure (MPE) | `mpe.blood` |
| MIDI 2.0 packets | `ump.blood`, `translate.blood` |
| Bluetooth MIDI packets | `ble.blood` |
| Learn a knob, split or layer a keyboard | `learn.blood`, `layers.blood` |

## Read a file

This counts the notes and finds the last tick. The bytes are a whole MIDI file with one note.

```blood
namespace countnotes

pub fn main() -> u8 fails { orng.midi.FileError } {
    let bytes = b"MThd\x00\x00\x00\x06\x00\x00\x00\x01\x00\x60MTrk\x00\x00\x00\x0c\x00\x90\x3c\x64\x60\x80\x3c\x00\x00\xff\x2f\x00"
    let file = orng.midi.read_file(bytes)?
    let notes = 0u64
    let last = 0u64
    for track in file.tracks {
        let reader = orng.midi.events(track)
        while true {
            let .Some(e) = orng.midi.read_event(mut reader, bytes)? else { break }
            if e.status >= 0x90 && e.status < 0xa0 && e.b > 0 { notes += 1 }
            last = std.num.max(last, e.tick)
        }
    }
    if notes == 1 && last == 96 { 0 } else { 1 }
}
```

A damaged file fails with a `FileError` that says where the trouble is, such as `Truncated`. It never returns half a file.

Some programs write tempo in a later track of a format 1 file, or a SMPTE offset after the start. The standard asks for neither, but both are read, so collect tempo from every track. We never write them.

| `FileError` | What is wrong |
| --- | --- |
| `Header`, `Division`, `TrackCount` | The first 14 bytes, the time division, or fewer or more tracks than the header says |
| `Chunk`, `Truncated` | A length that runs past the end, or a file that stops too early |
| `Variable`, `Overflow` | A time or length longer than four bytes, or a total time too large to count |
| `Status`, `Data` | A byte that cannot start an event there, or a data byte above 127 |
| `Exclusive` | A System Exclusive message that is broken off |
| `Meta` | Tempo zero, an impossible key or time code, or a sequence number that is not first |
| `End` | No end mark, or one in the wrong place |
| `Order`, `State` | Only when writing: time runs backwards, or calls come in the wrong order |

[`examples/listen`](../../examples/listen/main.blood) turns a file into notes at sample times, tempo changes included, and plays it: `sh examples/listen.sh YOUR.mid`. It also answers `Division` to a file that counts film frames or holds separate songs (format 2), because it cannot play those.

## What it has not been tried with

No real MIDI device, cable or Bluetooth link. The checks replay bytes, delays and lost connections in memory.

## Editable step timing

`StepGrid.new(steps, ticks_per_step)` accepts positive dimensions up to
1,048,576 each. Store each event as a fraction of the unswung loop in
[0, 1). Find its closest step with `index(position)`. Move it relative to
where it was recorded with `nudge(position, signed_ticks)`. For a new
event, `position(index)` gives an exact place on the grid. Edits stop at
the ends of the loop.

For playback only, compute `grid.swing(position, 0.60)` and multiply
by the loop length before rounding to frames. The second step of each
pair lands 60% through that pair. Half preserves timing exactly. With
an odd step count the last step plays straight. The [blink example](../../examples/blinkclock/blink.blood)
uses the same timing for a light.
