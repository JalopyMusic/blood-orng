# A synth that is played with keys

`orng.synth` keeps the voices. You write two functions: one sample of one voice, and what happens to the sum of all voices. Begin with a whole project:

```sh
python3 new.py ../mysynth "My Synth" "Your Name" com.yourname.mysynth --from keys
```

It is [Tidemark](../../examples/tidemark): two oscillators, a filter with its own envelope, an echo in time with the song, a keyboard in the window. `python3 show.py synth` shows the two functions in short.

```blood
fn voice(mut s: Sound, i: u64, n: orng.synth.Note, k: [f64]) -> orng.vst3.Stereo   // voice i, this sample
fn mix(mut s: Sound, dry: orng.vst3.Stereo, k: [f64], song: orng.synth.Song) -> orng.vst3.Stereo
```

## What a voice hears

| In `n` | |
| --- | --- |
| `begun`, `let_go` | true for the one sample in which the key went down, and in which it came up or the pedal let it go |
| `down` | the key or the pedal still holds it |
| `hz`, `key` | the pitch, with the tuning of the note, the wheel and the finger's own bend in it, moving without steps |
| `hard` | how hard the key was hit, 0 to 1 |
| `press`, `slide`, `wheel` | pressure, the finger's third way (0.5 at rest), the modulation wheel, each 0 to 1 and eased |

`k` holds your knobs in their own units, in the order of your list, already eased. `song.tempo` is `.None` until a host has named a tempo and keeps the last one when the host stops, so an echo says itself what it does without one: `song.tempo ?? 120.0`.

## What the part does

- Up to 32 voices, `Set { voices }`. When all are busy a new note takes the quietest voice that was let go, else the voice of the oldest press. The taken voice fades for 3 ms first, so nothing clicks. Of more notes at one moment than there are voices, the last ones are heard.
- A voice is free again when your function has been silent for a moment after `let_go`. Your envelope decides how long a note rings.
- The pedal, the bend wheel (`Set { wheel }` keys at its ends), pressure for a channel and for one key, and what a host says about a single note: its tuning, volume, place and brightness. A brightness said for one note is its `slide` from then on, until the note ends; the channel's slide moves the notes nobody named. A pitch of 0 is a pitch. A key hit with a force of 0 is no press, as in MIDI.
- MPE, lower zone, when the switch named in `Set { mpe }` is on: channel 1 leads, every other channel is one finger and bends `Set { finger }` keys. The switch and the two ranges are yours: a host cannot send RPN through a VST3.
- Every press is known by itself, from the key going down to its own release, also while its voice is taken. The same key twice, as two fingers or two tracks play it: each ends by the name the host gave the note, and that release ends no other. Without a name the newest press of that key ends. Up to 64 presses down at once; one more ends the oldest.
- Keys played in the window (`orng_inst_actions`) are presses of their own: no channel of a host bends or holds them, a host's note of the same key ends by itself, and when the window closes they come up.
- `orng_meters`: the level, the tempo (0 until a host says one), then the key of each voice, for a keyboard that lights up.

In an audio block it asks for no memory, takes no lock and waits for nothing. What a host says is checked first: a value that is no number, a key above 127, a control that is not there are not heard.

## Limits today

- It builds as a VST3. The Audio Unit and the CLAP build refuse this kind of instrument with a sentence.
- No Bypass in the list of knobs: a music program switches an instrument off by itself. Up to 31 knobs and switches.
- Songs save the knobs. What a player holds, such as the wheel or the pedal, is not in a song.

## What it costs

Eight voices of Tidemark held, 48 kHz, one core of an M2 Ultra: 5.8 % of the time at 64 frames a block and 5.5 % at 512, with no key 0.25 %. About 1 % of that is the part, the rest is the sound: two table oscillators 2.0, the filter 1.2, two envelopes 1.0. The same voices with `PartialOsc.step` took about 26 %, which is why Tidemark reads tables (`Bank`).
