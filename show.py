"""python3 show.py             List the building blocks: one line each.
python3 show.py Split       Show one: what it is, its functions and a short example that runs.
python3 show.py filter      A word finds it too.
On Windows write py -3 show.py. It only reads files of this folder."""
from pathlib import Path
import re, sys

root = Path(__file__).resolve().parent
FOLDERS = ("pkg/vst3/exporter", "pkg/sound")
MEMORY = """\
// memory | the shape of a sound that keeps blocks, or more than 256 numbers of its own | struct state delay buffer open hold
// Put this in starter/main.blood in place of `stereo` and of `process` with its @export line. The rest stays.
struct Sound { rate: orng.sound.Rate, left: orng.sound.Split, right: orng.sound.Split, knobs: [f64; 8] }

fn make(hz: f64) -> Sound fails { orng.sound.InvalidRate } {
    let rate = orng.sound.Rate.new(hz.round().clamp(8000.0, 384000.0).to_u32())?
    Sound { rate, left: orng.sound.Split.new(), right: orng.sound.Split.new(), knobs: [0.0; 8] }
}

fn stereo(mut s: Sound, f: orng.vst3.Frame, p: [f64], _notes: [f64]) -> orng.vst3.Stereo {
    let hz = 100.0*(7.0*orng.vst3.eased(mut s.knobs, 0, p[0], f.rate)).exp2()
    orng.vst3.Stereo { left: s.left.step(s.rate, f.left, hz, 0.707).low, right: s.right.step(s.rate, f.right, hz, 0.707).low }
}

// Before playback, never during it. Only here may you ask for memory.
@export("orng_open")
pub fn sound_open(rate: f64) -> u64 {
    let made: Option<Sound> = try make(rate)
    if made is .Some(sound) { return orng.vst3.hold<Sound>(move sound) }
    0
}

// Playback has stopped: silence whatever still rings.
@export("orng_clear")
pub fn sound_clear(memory: u64) { orng.vst3.change<Sound>(memory, |mut s| { s.left.clear(); s.right.clear() }) }

@export("orng_close")
pub fn sound_close(memory: u64) { orng.vst3.let_go<Sound>(memory) }

@export("orng_process_held")
pub fn process(memory: u64, mut state: [f64], mut io: [f64], rate: f64, mut values: [f64],
               ranges: [u32], points: [f64], notes: [f64]) -> i32 {
    orng.vst3.render_held<Sound>(memory, mut state, mut io, rate, mut values, ranges, points, notes, stereo)
}
// If it rings on after the music, tell the host to wait:  @export("orng_tail") pub fn tail(_rate: f64) -> u32 { 0xffffffff }
// If blocks have latency(), as Drive has, tell the host how late the whole sound is, one after the other add up:\n//   @export("orng_latency") pub fn latency(_rate: f64) -> u32 { orng.sound.Drive.new().latency().to_u32() }
"""

SYNTH = """\
// synth | a synth played with keys: voices, the wheel, each finger's own bend (MPE), the song's tempo | keys voice voices mpe bend pedal tempo polyphonic instrument
// Begin with:  python3 new.py ../mysynth "My Synth" "Your Name" com.yourname.mysynth --from keys
// Then starter/main.blood has two functions to change, and orng.synth (pkg/synth) keeps the voices:
fn voice(mut s: Sound, i: u64, n: orng.synth.Note, k: [f64]) -> orng.vst3.Stereo {
    // One sample of voice i. Keep what it remembers in s.voices[i].
    if n.begun { s.voices[i].loud.on(CONTOUR, .Restart) }     // the key went down: start the envelopes
    if n.let_go { s.voices[i].loud.off() }                    // it came up, or the pedal let it go
    let out = s.voices[i].a.table(s.rate, n.hz, s.saw)*s.voices[i].loud.step()*n.hard
    orng.vst3.Stereo { left: out, right: out }                // n.hz has the tuning, the wheel and the finger's bend in it
}
fn mix(mut s: Sound, dry: orng.vst3.Stereo, k: [f64], song: orng.synth.Song) -> orng.vst3.Stereo {
    // The sum of all voices comes in, what goes out is yours: an echo in time, a chorus, the level.
    let beat = 60000.0/(song.tempo ?? 120.0)                  // .None until a host has named a tempo
    dry
}
// k are the knobs in their own units, in the order of KNOBS, already moving without steps.
// n.press is the pressure, n.slide the finger's third way (0.5 at rest), n.wheel the modulation wheel.
// More or fewer voices: VOICES. A switch named in SET.mpe turns MPE on: then channel 1 leads and every
// other channel is one finger. Today this builds as a VST3; the Audio Unit and CLAP do not take it yet.
"""

# The end of each shape whose sound function gets a Block.
BLOCK = """\
@export("orng_clear")
pub fn sound_clear(memory: u64) { orng.vst3.change<Sound>(memory, |mut s| { RESET }) }
@export("orng_close")
pub fn sound_close(memory: u64) { orng.vst3.let_go<Sound>(memory) }

@export("orng_block")
pub fn process(memory: u64, mut state: [f64], mut io: [f64], rate: f64, mut values: [f64],
               ranges: [u32], points: [f64], notes: [f64], mut parts: [f64]) -> i32 {
    orng.vst3.render_block<Sound>(memory, mut state, mut io, rate, mut values, ranges, points, notes, mut parts, stereo)
}
"""

SIDE = """\
// side | another track that the sound listens to: a second input, for ducking and the like | sidechain duck key input track block listen
// Put this in starter/main.blood in place of `stereo` and of `process` with its @export line. The rest stays.
// The person connects the other track to the input called Sidechain. Until then b.side.on is false and both sides are 0.
struct Sound { level: f64, down: f64, up: f64 }

@export("orng_wants")
pub fn wants() -> u32 { orng.vst3.SIDE }

fn stereo(mut s: Sound, f: orng.vst3.Frame, p: [f64], mut b: orng.vst3.Block) -> orng.vst3.Stereo {
    let loud = b.side.left.abs().max(b.side.right.abs())
    s.level += (loud - s.level)*if loud > s.level { s.down } else { s.up }
    let gain = 1.0 - p[0]*(4.0*s.level).min(1.0)
    orng.vst3.Stereo { left: f.left*gain, right: f.right*gain }
}

// Before playback, never during it: what is dear to work out, such as exp(), and memory.
@export("orng_open")
pub fn sound_open(rate: f64) -> u64 {
    orng.vst3.hold<Sound>(Sound { level: 0.0, down: 1.0 - (-500.0/rate).exp(), up: 1.0 - (-7.0/rate).exp() })
}
"""

NOTES = "// Notes that come in: while b.next_note() is .Some(note) { note.on, note.key, note.velocity }\n"
BOTH = "// Both the song and a second input: orng.vst3.SIDE | orng.vst3.SONG\n"

SONG = """\
// song | the tempo and the place of the song, for echoes, tremolos and wobbles in time | tempo beat bar meter bpm sync transport block
// Put this in starter/main.blood in place of `stereo` and of `process` with its @export line. The rest stays.
// A tremolo in eighth notes. While the song stands, or its beat is not told, it runs on a clock of its own.
struct Sound { own: f64, depth: [f64; 2] }

@export("orng_wants")
pub fn wants() -> u32 { orng.vst3.SONG }

fn stereo(mut s: Sound, f: orng.vst3.Frame, p: [f64], mut b: orng.vst3.Block) -> orng.vst3.Stereo {
    // What the music program does not tell has `has_` false and is 0. Choose here what happens then.
    let tempo = if b.song.has_tempo { b.song.tempo } else { 120.0 }
    s.own = if b.song.plays && b.song.has_beat { b.song.beat } else { s.own + tempo/(60.0*f.rate) }
    let depth = orng.vst3.eased(mut s.depth, 0, p[0], f.rate)
    let gain = 1.0 - depth*(0.5 - 0.5*(2.0*std.f64.TAU*s.own).cos())
    orng.vst3.Stereo { left: f.left*gain, right: f.right*gain }
}

// Before playback, never during it: what is dear to work out, and memory.
@export("orng_open")
pub fn sound_open(_rate: f64) -> u64 { orng.vst3.hold<Sound>(Sound { own: 0.0, depth: [0.0; 2] }) }
"""

SENDS = """\
// notes | a plug-in that sends notes, for arpeggiators, chords and transposers | midi out arpeggiator chord transpose
// Put this in starter/main.blood in place of `stereo` and of `process` with its @export line. The rest stays.
// For notes alone write .Notes in place of .Effect in describe(): notes in, notes out, no sound.
// It adds a fifth above every note, as loud as the knob says.
struct Sound { above: [bool; 128] }

@export("orng_wants")
pub fn wants() -> u32 { orng.vst3.NOTES }

fn stereo(mut s: Sound, f: orng.vst3.Frame, p: [f64], mut b: orng.vst3.Block) -> orng.vst3.Stereo {
    while b.next_note() is .Some(note) {
        let k = note.key.to_u64()
        if note.on {
            let _ = b.on(note.channel, note.key, note.velocity) // false when it could not be sent
            s.above[k] = k + 7 < 128 && p[0] > 0.0 && b.on(note.channel, note.key + 7, note.velocity*p[0])
        } else {
            b.off(note.channel, note.key)
            if s.above[k] { b.off(note.channel, note.key + 7) }
        }
    }
    orng.vst3.Stereo { left: f.left, right: f.right }
}

// Before playback, never during it: what is dear to work out, and memory.
@export("orng_open")
pub fn sound_open(_rate: f64) -> u64 { orng.vst3.hold<Sound>(Sound { above: [false; 128] }) }
"""
ENDS = "// After a stop and when Bypass goes on the kit ends every note that is still on.\n"

def fitted(body):
    """`memory`, `side`, `song` or `notes` for the sound of this very project, which may have another name or this shape already."""
    text = (root / "starter/main.blood").read_text(encoding="utf-8")
    now = re.search(r"^fn (\w+)\(mut _?(\w+): (\[f64\]|Sound), f: orng\.vst3\.Frame", text, re.M)
    if now is None: return body
    if now[3] == "Sound" and "orng_wants" in body:
        return body + "\n// This project has `struct Sound` and its functions already. So take from the above only: orng_wants, the last argument\n// of the sound function, `mut b: orng.vst3.Block` in place of the notes, and orng_block in place of orng_process_held."
    if now[3] == "Sound":
        return "This project has this shape already: `struct Sound`, `build`, `stereo` and the functions with orng_open, orng_clear and\norng_close in starter/main.blood. Put a new block into `Sound`, make it in `build` and silence it in `clear`."
    if now[1] != "stereo":
        body = body.replace("in place of `stereo` and of `process` with its @export line. The rest stays.",
            f"in place of `{now[1]}` and of `process` with its @export line. What `{now[1]}` kept in\n// `{now[2]}` goes into Sound. The window reads it in `state`, from state[1] on, by\n// orng_meters: write what it shows there at the end of `process`. The tests in starter call `{now[1]}` too.")
    return body

def examples():
    """NAME -> (what, words, text), in the order of the files."""
    found = {}
    for folder in FOLDERS:
        text = (root / folder / "show_tests.blood").read_text(encoding="utf-8")
        for name, what, words, body in re.findall(r'^// (\w+) \| ([^\n|]*) \| ([^\n]*)\ntest "show \w+" \{\n(.*?)^\}', text, re.M | re.S):
            found[name] = what, words, re.sub(r"^    (assert .*\n)?", "", body, flags=re.M)
        if folder == FOLDERS[0]:
            block = lambda shape, reset, last: shape + BLOCK.replace("RESET", reset) + last
            for shape in (MEMORY, block(SIDE, "s.level = 0.0", NOTES), block(SONG, "s.own = 0.0; s.depth = [0.0; 2]", BOTH), block(SENDS, "s.above = [false; 128]", ENDS), SYNTH):
                head, body = shape.split("\n", 1)
                name, what, words = head[3:].split(" | ")
                found[name] = what, words, body
    return found

def functions(name, folders):
    """The type and its functions as the source says them, each with its words above it."""
    out = []
    for folder in folders:
        for path in sorted((root / folder).glob("*.blood")):
            if path.name.endswith("_tests.blood"): continue
            lines, words = path.read_text(encoding="utf-8").split("\n"), []
            for at, line in enumerate(lines):
                if line.startswith("///"): words.append(line); continue
                if line.startswith("@"): continue
                hit = re.match(rf"pub (?:(?:struct|enum) {name}\b|fn {name}[.(])", line)
                if hit:
                    while not re.search(r"[{=]", line.split("->")[-1]) and at + 1 < len(lines): at += 1; line += " " + lines[at].strip()
                    out += words + [re.sub(r" ?\{(?! \w+(, \w+)* \} \{).*", "", line) if " fn " in line else re.sub(r" ?\{.*", "", line)]
                words = []
    return out

def main(asked):
    known = examples()
    if not asked:
        print("Building blocks. python3 show.py NAME shows one with an example.")
        for name, (what, _, _) in known.items(): print(f"  {name:<11} {what}")
        return 0
    word = asked[0].lower()
    hits = [n for n in known if n.lower() == word.split(".")[-1]] or [n for n, (what, words, _) in known.items() if word in words.split() or word in what.lower()]
    if len(asked) > 1 or not hits:
        print(f"No block for: {' '.join(asked)}. One word, please. python3 show.py lists them all.", file=sys.stderr)
        return 1
    if len(hits) > 1:
        print(f"For {word}. python3 show.py NAME shows one:")
        for name in hits: print(f"  {name:<11} {known[name][0]}")
        return 0
    name = hits[0]
    what, _, body = known[name]
    print(f"{name}, {what}\n")
    listed = {"knob": ["knob", "knob_log", "control", "toggle", "real"], "Convolver": ["Convolver", "resampled"], "synth": ["Note", "Song", "Set"]}.get(name, [name])
    where = ["pkg/synth"] if name == "synth" else FOLDERS # only a project made with --from keys has that folder
    lines = [line for one in listed for line in functions(one, where)]
    if lines: print("\n".join(lines) + "\n")
    print((fitted(body) if name in ("memory", "side", "song", "notes") else body).rstrip())
    return 0

if __name__ == "__main__":
    for pipe in (sys.stdout, sys.stderr): pipe.reconfigure(encoding="utf-8") # Windows would write another alphabet, an agent reads UTF-8.
    sys.exit(main(sys.argv[1:]))
