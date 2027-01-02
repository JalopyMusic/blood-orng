"""Copy the starter and its offline check into a new, independent workspace."""
from pathlib import Path
import argparse, sys
import html
import re
import shlex
import uuid

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("directory", type=Path, help="unused path ending in a lowercase package name")
parser.add_argument("title", help="display name, e.g. Stereo Level")
parser.add_argument("vendor", help="your company or author name")
parser.add_argument("identifier", help="your reverse-domain bundle identifier")
parser.add_argument("--maker", help="four letters or digits with a capital: your Audio Unit maker code. "
                    "Made from the vendor name if left out")
parser.add_argument("--from", dest="base", choices=("starter", "one-knob", "stairwell", "patchbay", "pads", "web-pads", "keys"), default="starter",
                    help="gain (default), one Mix knob, echo, patchbay, eight drums with a native window (pads) or a local web page (web-pads, Mac VST3), "
                         "or a synth to play with keys, with MPE and an echo in time (keys: a VST3 only, the Audio Unit and CLAP do not take it yet)")
parser.add_argument("--body", metavar="NAME", help="the colors of a window with --look device, else one that your identifier picks")
parser.add_argument("--look", choices=("cream", "device", "enamel", "poster", "print"),
                    help="a finished window in this look: a compressor, with --from pads the drum instrument, with --from keys the synth. pkg/looks/README.md shows them")
args = parser.parse_args()
if args.look and args.base not in ("starter", "pads", "keys"):
    parser.error("--look goes alone, with --from pads or with --from keys.")
if args.base in ("pads", "keys") and not args.look:
    args.look = "device"
played = args.base in ("pads", "keys") # an instrument with a window of its own
face = args.base if played else "compressor" # the window in the look
source = Path(__file__).resolve().parent
target = args.directory.resolve()
name = target.name
if source in target.parents or target == source:
    parser.error("Choose a directory outside this workspace.")
if target.exists() or args.directory.is_symlink():
    parser.error("Choose a new directory. Existing projects are never overwritten.")
if not re.fullmatch("[a-z][a-z0-9]{1,30}", name) or name in ("dualgain", "recall", "orng", "std", "holdfast", "potlid", "tidemark", "patchbay", "offcut", "pictures", "cream", "device", "enamel", "poster", "print"):
    parser.error("Use a new Blood package name of 2–31 lowercase letters and digits starting with a letter.")
# The words of the enum Keyword in Blood 0.0.28, compiler/syntax/parse/token/kinds.blood. checks/keywords has the same list.
if name in ("namespace priv fn struct enum const test requires ensures view mut move let if else match loop for recur "
            "continue while return break region self true false").split():
    parser.error(f"{name} is a keyword of the Blood language, so a package cannot have this name. Choose another, such as my{name}.")
if not re.fullmatch(r"[A-Za-z][A-Za-z0-9-]*(\.[A-Za-z0-9-]+){2,}", args.identifier):
    parser.error("Use a reverse-domain identifier such as com.example.myfx.")
for label in (args.title, args.vendor):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9 .&'_-]{0,62}", label):
        parser.error("Use 1–63 ASCII letters, digits, spaces or . & ' _ - in names. Start with a letter or digit.")

# Mac hosts tell Audio Units apart by a four-character maker code. All lowercase belongs to Apple.
maker = args.maker or (re.sub("[^A-Za-z0-9]", "", args.vendor) + "xxxx")[:4].capitalize()
if not re.fullmatch("[A-Za-z0-9]{4}", maker) or maker.lower() == maker or maker == "OrnG":
    parser.error("Give --maker four letters or digits with at least one capital, such as Abcd.")
if ":" in args.vendor:
    parser.error("Leave the colon out of the vendor name.")

# Give the processor and controller independent UUIDs once. The test pins both.
ids = {k: "".join(f"\\x{x:02x}" for x in uuid.uuid4().bytes) for k in ("PROCESSOR", "CONTROLLER")}
files = [
    ".gitignore", ".gitattributes", "LICENSE", "STEINBERG-LICENSE.txt", "workspace.blood", "package.lock", "build.sh", "tools.sh", "compiler.sh",
    "starter/main.blood", "starter/package.blood", "check/main.blood", "check/sound.blood", "check/package.blood",
    "get.sh", "report.sh", "hear.sh", "next.sh", "pack.sh", "show.py", "FINISH.md", "SELLING.md", "facts.txt", "build.cmd", "windows.py",
    "au.sh", "pkg/au/edge/who.py", "tests/au/host.c", "tests/au/vst3.c", "tests/au/vst3.h", "tests/abi.h", "tests/way.h",
    "clap.sh", "tests/clap/host.c",
]
# Whole folders, so that a file added to the kit is never missing in a new project.
for folder in ("hear", "pkg/sound", "pkg/native", "pkg/web", "pkg/vst3/edge", "pkg/vst3/exporter", "pkg/vst3/host", "pkg/au", "pkg/au/edge", "pkg/clap/edge"):
    files += sorted(p.relative_to(source).as_posix() for p in (source / folder).iterdir()
                    if p.suffix in (".blood", ".c", ".h", ".m", ".sh", ".js") and p.name[0] != ".")

web = args.base == "web-pads"
base = f"examples/{args.base}" if args.base in ("stairwell", "patchbay") else "examples/tidemark" if args.base == "keys" else "examples/potlid" if args.base == "pads" or web else "examples/holdfast" if args.look else "starter"
old_name, old_title = {"examples/stairwell": ("stairwell", "Stairwell"), "examples/holdfast": ("holdfast", "Holdfast"), "examples/potlid": ("potlid", "Potlid"), "examples/tidemark": ("tidemark", "Tidemark"), "examples/patchbay": ("patchbay", "Patchbay")}.get(base, ("dualgain", "Dual Gain"))
# Where a file of the project comes from, when that is not its own place in the kit.
# case, field, print, small print, lit, glass, knob, its cap, its pointer, four pads. Two makers should not get the same box.
BODIES = {name: colors.split() for name, colors in {
    "olive": "43463a 23251d f3e6cc b9b196 b9f0a0 16281c 2c2f28 565b4e f2c27a c9603f d9a441 8fa68e d9ceb0",
    "oxide": "5b2d27 231412 f6e7d6 dcb9a7 ffb45e 241009 1f1c1b 4a4542 f6e7d6 e9dcc6 c7b299 9d9184 d98a4e",
    "night": "1f2c47 10182a eaf0fa a9b8d4 8fd8ff 0b1a2a e4e6ea b8c0cc 1f2c47 f0c64a d8dde6 7ea4d8 e0704e",
    "bone": "e6e1d4 2a2a28 1c1c1a 565146 ff7a50 1d120d 2a2a28 4a4a46 ff7a50 e0633d bdb8ac a19c90 8f8b80",
    "signal": "d9a514 2b240f 1b1708 40340a ffd94a 1b1705 1d1b16 3b382f ffd94a cf5a3e b9b9b0 8f8f88 e4e0d2",
    "petrol": "134b50 082327 eef3e8 b0cdc8 ff9d5c 1c120b ece7da c9c2b0 134b50 e08a4f ece7da 7fb0aa c9c2b0",
    "graphite": "35373a 1a1b1d eceae4 b2b3b5 ff7466 1c0c0a 1f2022 505357 ff7466 d9665b c9cacb 9a9c9f 85888c",
}.items()}
body = args.body or sorted(BODIES)[sum(args.identifier.encode()) % len(BODIES)]
if body not in BODIES:
    parser.error("--body is one of " + ", ".join(sorted(BODIES)) + ".")
if args.body and args.look != "device":
    parser.error("--body belongs to --look device.")
moved = {}
LETTERS = [f"pkg/draw/OFL-{letters}.txt" for letters in ("ArchivoBlack", "Inter", "ShareTechMono")]
if web:
    parts = ["pkg/draw", "pkg/hands"]
    for folder in parts:
        files += sorted(p.relative_to(source).as_posix() for p in (source / folder).glob("*.blood")
                        if not p.name.endswith("_tests.blood"))
    files += LETTERS
    moved = {f"web/{p}": f"{base}/web/{p}" for p in ("index.html", "main.css", "main.js")}
    moved["starter/fallback.blood"] = f"{base}/web/fallback.blood.in"
    moved["starter/package.blood"] = f"{base}/web/package.blood.in"
    files += [p for p in moved if p not in files]
if args.look:
    look = f"pkg/looks/{args.look}"
    parts = ["pkg/draw", "pkg/hands", "pkg/window", "pkg/referee"] + (["pkg/panel"] if args.look == "device" else [])
    if args.base == "keys": parts += ["pkg/midi", "pkg/synth"] # the ledger of keys and fingers, and the part that keeps the voices
    for folder in parts:
        files += sorted(p.relative_to(source).as_posix() for p in (source / folder).iterdir()
                        if p.suffix == ".blood" and p.name[0] != "." and not p.name.endswith("_tests.blood"))
    files += LETTERS
    moved = {"look.sh": "pkg/window/look.sh", "pictures/main.blood": "pkg/window/pictures.blood.in",
             "pkg/window/try/try.m": "pkg/window/try/try.m", "pkg/window/try/abi.h": "tests/abi.h"}
    moved.update({"look/" + p.name: f"{look}/{p.name}" for p in sorted((source / look).glob("*.blood"))})
    moved.update({"starter/" + p.name.replace(old_name + "_", "starter_"): f"{base}/{p.name}" for p in sorted((source / base).glob("*.blood"))})
    files += [p for p in moved if p not in files]

PAGE = ("pkg/draw", "pkg/hands", "pkg/field", "pkg/song", "pkg/page", "pkg/window", "pkg/pane", "pkg/referee")
if args.base == "patchbay":
    for folder in PAGE:
        files += sorted(p.relative_to(source).as_posix() for p in (source / folder).iterdir()
                        if p.suffix == ".blood" and p.name[0] != "." and not p.name.endswith("_tests.blood"))
    files += [*LETTERS, "pkg/page/README.md"]
    moved = {"look.sh": "pkg/pane/look.sh", "pictures/main.blood": "pkg/pane/pictures.blood.in",
             "pkg/window/try/try.m": "pkg/window/try/try.m", "pkg/window/try/abi.h": "tests/abi.h"}
    moved.update({"starter/" + p.name: f"{base}/{p.name}" for p in sorted((source / base).glob("*.blood")) if not p.name.endswith("_tests.blood")})
    files += [p for p in moved if p not in files]

def section(text, start, end, replacement):
    if text.count(start) != 1 or text.count(end) != 1 or text.index(start) >= text.index(end):
        parser.error(f"Expected one part from {start} to {end}.")
    return text[:text.index(start)] + replacement + text[text.index(end):]

def once(text, old, new):
    if text.count(old) != 1:
        parser.error(f"Expected {old} once.")
    return text.replace(old, new)

def transform(path, text):
    if path in ("starter/main.blood", "check/main.blood"):
        for key, value in ids.items():
            pattern = rf'const {key}: \[u8; 16\] = b"[^"]+"'
            text, count = re.subn(pattern, lambda _: f'const {key}: [u8; 16] = b"{value}"', text)
            if count != 1:
                parser.error(f"Expected one {key} declaration in {path}.")
    if path == "pkg/vst3/edge/factory.blood":
        if text.count('b"Jalopy Music"') != 1:
            parser.error("Expected one vendor name.")
        return text.replace('b"Jalopy Music"', f'b"{args.vendor}"')
    if path == "workspace.blood":
        more = "".join(f', "{p}"' for p in [*parts, "look", "pictures"]) if args.look else ""
        if web:
            more = "".join(f', "{p}"' for p in parts)
        if args.base == "patchbay":
            more = "".join(f', "{p}"' for p in PAGE) + ', "pictures"'
        return re.sub(r'members: \[.*\]', 'members: ["pkg/sound", "pkg/native", "pkg/web", "pkg/vst3/exporter", "pkg/vst3/edge", "pkg/vst3/host", "pkg/au", "pkg/au/edge", "pkg/clap/edge", "starter", "check", "hear"' + more + "]", text)
    if path == "look.sh":
        return once(text, "pkg=dualgain", "pkg=" + name)
    if path == "pictures/main.blood" and args.base == "patchbay":
        return text.replace("patchbay", name)
    if path == "pictures/main.blood":
        return once(text, "LOOK.compressor", name if played else f"{args.look}.compressor")
    if path == ("starter/window.blood" if played else "look/compressor.blood"):
        text = once(text, f'"{old_title}"', f'"{args.title}"')
    if path == "look/theme.blood" and args.look == "device":
        for key, color in zip(("top", "ground", "well", "ink", "quiet", "accent", "screen", "knob", "cap", "mark"), [BODIES[body][0], *BODIES[body][:9]]):
            text, found = re.subn(rf"\b{key}: 0x[0-9a-f]{{6}}", f"{key}: 0x{color}", text)
            if found != 1:
                parser.error(f"Expected one {key} in {path}.")
        return section(text, "pads: [0x", "], small", "pads: [" + ", ".join("0x" + c for c in BODIES[body][9:]))
    if path == "windows.py":
        return once(once(text, 'STARTER = "dualgain"', f'STARTER = "{name}"'), "music.jalopy.orng.dualgain", args.identifier)
    if path == "build.sh":
        if web:
            tools = 'if test "${ORNG_TALK:-}" = all; then . ./tools.sh; else . ./tools.sh >/dev/null; fi\n'
            text = once(text, tools, tools + 'if test "$(uname -s)" = Darwin; then export ORNG_WEB=web; fi\n')
        return once(once(text, "pkg=dualgain", "pkg=" + name), "music.jalopy.orng.dualgain", args.identifier)
    if path == "clap.sh":
        return once(once(text, "music.jalopy.orng.dualgain", args.identifier), "pkg=dualgain", "pkg=" + name)
    if path == "web/index.html":
        return text.replace("Potlid", html.escape(args.title))
    if path == "au.sh":
        text = once(text, "maker=OrnG", "maker=" + maker) # the vendor comes from the VST3 edge
        return once(once(text, "music.jalopy.orng.dualgain", args.identifier), "pkg=dualgain", "pkg=" + name)
    if path == "pack.sh":
        text = once(once(text, "pkg=dualgain", "pkg=" + name), 'title="Dual Gain"', f'title="{args.title}"')
        return once(text, "bundle_id=music.jalopy.orng.dualgain", "bundle_id=" + args.identifier)
    if args.base == "one-knob" and path == "starter/main.blood":
        example = (source / "starter/one-knob.blood.in").read_text(encoding="utf-8")
        text = section(text, "const CONTROLS:", '@export("orng_describe")', example + "\n")
        text = once(text, 'b"Left", PROCESSOR', 'b"Mix", PROCESSOR')
    if args.base == "one-knob" and path == "check/sound.blood":
        text = section(text, "const LEFT:", "fn matches(",
                       "const MIXED: [f32; 4] = [0.625, -0.125, -0.421875, 0.046875]\n\n")
        text = section(text, '    if !matches(mut fx, "Left at 25%"', "    let restored =",
                       '    if !matches(mut fx, "Mix at 25%", MIXED)? { return 6 }\n')
        return once(text, "two-knob test", "Mix test").replace("BOTH", "MIXED")
    if path.startswith("starter/"):
        if args.look:
            text = re.sub(r"\benamel\b", args.look, text)
        return text.replace(f'"{old_title}"', f'"{args.title}"').replace(old_name, name)
    return text

# The lines of that page that are different when a project begins from something else: its function, and which of its numbers are taken.
OWN = "- `own` is 256 numbers that stay from sample to sample and begin at 0. It is written `_own` as long as nothing uses it. For more, or to keep blocks from `orng.sound`, see `show.py memory`."
EASED = "write `orng.vst3.eased(mut own, 0, p[0], f.rate)`, or it can crackle. Each one keeps two numbers of `own`: 0 for the first, then 2, then 4."
HELD = [("- `own` is 256", "- Its memory is `struct Sound`, made in `build` before anything plays: blocks from `orng.sound`, and numbers of your own.", OWN),
        ("eased", "add `knobs: [f64; 8]` to `struct Sound` and `knobs: [0.0; 8]` in `build`, then write `orng.vst3.eased(mut s.knobs, 0, p[0], f.rate)`, or it can crackle. Each one keeps two numbers: 0 for the first, then 2, then 4.", EASED)]
SOUND = {
    "compressor": [("name", "It is `squeeze` in", "It is `stereo` in"),
        ("own", "- `own` is 256 numbers that stay from sample to sample and begin at 0. `own[0]` is taken: the gain taken away now, which the window shows. For more, or to keep blocks from `orng.sound`, see `show.py memory`.", OWN),
        ("eased", "write `orng.vst3.eased(mut own, 1, p[4], f.rate)`, or it can crackle. Each one keeps two numbers of `own`: 1 for the first, then 3, then 5.", EASED)],
    "pads": [("name", "It is `drums` in", "It is `stereo` in"),
        ("own", "- `s` is 256 numbers that stay from sample to sample and begin at 0. The first `WORDS` of them belong to the drums. For more, or to keep blocks from `orng.sound`, see `show.py memory`.", OWN),
        ("eased", "write `orng.vst3.eased(mut s, WORDS, p[0], f.rate)`, or it can crackle. Each one keeps two numbers of `s`: `WORDS` for the first, then `WORDS + 2`.", EASED)],
    "keys": [("name", "It is `voice` and `mix` in", "It is `stereo` in"),
        ("knobs", "- `voice` gives one sample of one voice: `n` is its note (`n.hz`, `n.hard`, `n.begun`, `n.let_go`, pressure, the finger's slide, the wheel), `i` its number, `k` the knobs. `mix` gets the sum of all voices and the song's tempo. `k[CUTOFF]` is that knob as the person reads it, in the order of `KNOBS`. Up to 31 knobs and switches. It has no Bypass: a music program switches an instrument off by itself.",
         "- `f.left`, `f.right` and `f.rate`. `p[0]` is the first of `CONTROLS`, from 0 to 1, and `orng.vst3.real(CONTROLS[0], p[0])` is what the person reads. Up to 31 knobs and switches, then Bypass, always last."),
        ("own", "- Its memory is `struct Sound`, made in `sound` before anything plays: what each voice remembers in `voices`, blocks from `orng.sound`, numbers of your own. `python3 show.py synth` shows the whole way.", OWN),
        ("eased", "you need nothing: the knobs in `k` already move without steps, and so do bend and pressure.", EASED),
        ("notes", "- Which keys are down, the pedal, the wheel, each finger's own bend (MPE) and the tempo are kept by `orng.synth` in `pkg/synth`: leave the lines below `// What the host calls` as they are. This way of an instrument builds as a VST3 only.",
         "- An instrument says `.Instrument` in place of `.Effect` and reads `notes`, see `show.py notes`."),
        ("test", "- `blood test starter` runs `starter/starter_tests.blood`: the first key, what the filter and the echo do, the window. Add a test for what you change, with numbers worked out apart from the code. `sh build.sh --test` is for effects.",
         "- `sh build.sh --test` compares with `check/sound.blood`: write the samples your design should give, worked out apart from the code."),
        ("formats", "a build in WSL makes a Linux plug-in. There is no Audio Unit and no CLAP of this synth yet: `sh au.sh` and `sh clap.sh` refuse it with a sentence.",
         "a build in WSL makes a Linux plug-in. `sh au.sh` makes an Audio Unit on a Mac, outside your sandbox. `sh clap.sh` makes a CLAP plug-in on a Mac or Linux, `.\\build.cmd --clap` on Windows.")],
    "stairwell": HELD, "patchbay": HELD}

def notes_for_agents():
    """The page of the kit from "## The sound" on, so that there is one text and not two."""
    page = (source / "AGENTS.md").read_text(encoding="utf-8")
    if page.count("\n## The sound\n") != 1:
        parser.error("AGENTS.md of the kit has no part that begins with ## The sound.")
    for _, new, old in SOUND.get(face if args.look else args.base, []):
        page = once(page, old, new)
    window = "- The window is described in WINDOW.md. Run `sh look.sh` after every change of it.\n" if args.look or args.base == "patchbay" else ""
    return f"""# {args.title}, a VST3 plug-in made with ORNG

Read NOTES.md first. It says what the person wants and what was tried.

- `python3 show.py` lists the building blocks, `python3 show.py Split` shows one with an example. On Windows write `py -3` for `python3`.
- On a new computer run `sh get.sh` once. Blood takes about 250 MB in the home folder, and Linux may also download compiler packages. Deleting `~/blood-0.0.30`, `~/.local/share/orng/clang-16` (arm64 uses `clang-18`) and `~/.orng-part` undoes it. Tell your person afterwards. For Windows see https://github.com/JalopyMusic/blood-orng/blob/main/WINDOWS.md and ask before its setup.
{window}
""" + page[page.index("## The sound\n"):]

WINDOW_NOTES = """# The window

`starter/editor.blood` says which window opens. `look/` is a complete set of controls that now belongs to this project.

- `sh look.sh` after every change: it uses the window like a hand, says in plain sentences what does not work, and writes seven pictures into `build/pictures`. It needs no screen, and `sh build.sh` runs it at its end too. Open the pictures yourself, mend the worst thing, and look again: twice at least. After `sh build.sh` it also tries the built plug-in, on a Mac.
- `look/theme.blood` has the colors and text sizes. Choose the color of the body for this instrument, then the rest to go with it.
- **Every mark in the window says something true.** Ask of each one what the musician learns from it, and take it out if the answer is nothing. People see at once when a window was filled up by a machine, and these give it away: a display that says Ready or repeats the knobs, the same little wave on every pad, a dial with ticks and no numbers, model numbers and slogans nobody asked for, a maker's name that is a placeholder, a colour for each tile that means nothing. What helps: numbers on the scales, a display that draws the sound itself, one colour for one kind of thing, and more controls that do something rather than bigger ones.
- The names in the window are the person's: the product's and, if one is shown, the maker's. Ask for them. Do not make them up.
FACE- `orng_meters` writes what the window gets as `live`. The entries with the role `.Meter` belong to these numbers, in their order, and only they are painted again when a number changes.
- `blood test starter` compares sound, window and parameters. The first tests belong to the sound: change them with it. `sh build.sh --test` belongs to another starter and does not fit here.
"""

PARTS = "`look/everything.blood` has every part there is. Call `case plate knob slider fader button switch step pad drum level wave scope`, do not draw your own knobs or meters. `knob` takes the numbers for its scale, `level` how loud it is from 0 to 1 and the words of its scale, `scope` a sound to draw."
ENTRIES = """- **The ID of an entry in the list is its place in `CONTROLS`** in `starter/main.blood`. Entry 0 is the host's first parameter. A new knob needs both, and Bypass stays last. An entry with an ID beyond the parameters stays inside the window.
"""
WINDOW_NOTES = WINDOW_NOTES.replace("FACE", {
    "compressor": "- `look/compressor.blood`: `items` says what is where, `paint` draws from that list, `real` and `words` say what a value means. " + PARTS + " For something that is played, start again with `--from pads`: its pads play notes.\n" + ENTRIES,
    "pads": """- `starter/window.blood` gives the pads their `NAMES` and colors (`KIND`). The notes they play are `KEYS` in `starter/main.blood`. `split` and `place` say what is where. `listed` lists it, `painted` draws from that list, `words` says what a value means, `shape` runs the real sound for the display. """ + PARTS + """
- For fewer pads or knobs, shorten these lists with `COUNT`, and `DRUMS` and `CONTROLS` in `starter/main.blood`, and give the rest more room in `split` and `place`.
- **A pad in the window plays a note.** Its ID is `NOTES` + the note, and the sound hears it in `notes` like a keyboard or a drum pad. The music program does not record it.
""" + ENTRIES,
    "keys": """- `starter/window.blood`: the keyboard is `LOWEST` and `KEYS`, `place` says where a key lies, `key` draws one. `split` says what is where, `listed` lists it, `painted` draws from that list, `words` says what a value means, `shape` runs the real `voice` for the display. """ + PARTS + """
- **A key in the window plays a note.** Its ID is `NOTES` + the note. It reaches the sound through `orng_inst_actions`, as a press of its own, and the keyboard lights up for whoever plays: a hand here, a keyboard, the song. The music program does not record it.
- `live` is what `orng_meters` writes: the level, the tempo (0 until a host says one), then the key of each voice. The entries with the role `.Meter` are in that order.
- **The ID of an entry in the list is its place in `KNOBS`** in `starter/main.blood`, and `COUNT` says how many of them the window shows. A new knob needs both, and a place in `split`.
- The whole test of the hand takes a minute or two with this many keys, so it runs in `sh look.sh` and `sh build.sh`. `blood test starter` asks only its quick points.
""",
}[face])

PAGE_NOTES = """# The window

`starter/window.blood` is the whole window, one function. It says which knobs, boxes and cables there are, and the board answers with what the hand did.

- `sh look.sh` after every change. It needs no screen. It writes the window at three sizes into `build/pictures` and names words that do not fit. **Open the pictures yourself each time** and mend the worst thing. After `sh build.sh` on a Mac it also moves every knob of the built plug-in and says what a music program heard.
- `p.v` begins with the host's parameters, in the order of `CONTROLS` in `starter/main.blood`. What the hand changes there is saved with the song, undone and automated. After them come the numbers in `own`, which live only as long as the window is open.
- `spans` in `pane()` says how far each parameter goes in `p.v`: 1 for a knob, a switch or a cable, 3 for a choice of four, 10 for a place across ten units. The host itself always keeps 0 to 1.
- A new box needs its two places and its cables in `CONTROLS`, in `ROUTES` and in `stereo`, where the sound follows the cables. The kit takes up to 256 parameters. Bypass stays last.
- `sh build.sh` prints a LOOK line for each parameter that makes no difference to the sound. For the places of the boxes, `across` and `down`, that is meant to be so.
- `pkg/page/README.md` shows the other parts: rows along time, menus, sliders, switches, and controls you paint yourself.
"""

data = {"pictures/package.blood": f"""Package {{
    name: "pictures"
    entry: "pictures.main"
    caps: [.Fs, .Env, .Stdio]
    deps: [Dep {{ name: "orng.referee" }}, Dep {{ name: "orng.window" }}, Dep {{ name: "{name if played else args.look}" }}]
}}
"""} if args.look else {}
if args.base == "patchbay":
    data["pictures/package.blood"] = f"""Package {{
    name: "pictures"
    entry: "pictures.main"
    caps: [.Fs, .Env, .Stdio]
    deps: [Dep {{ name: "orng.referee" }}, Dep {{ name: "orng.pane" }}, Dep {{ name: "{name}", allow_ffi: true }}]
}}
"""
for p in files:
    origin = moved[p] if p in moved else p.replace("starter/", base + "/", 1) if p.startswith("starter/") else p
    data[p] = transform(p, (source / origin).read_text(encoding="utf-8"))
data["AGENTS.md"] = notes_for_agents()
if args.look or args.base == "patchbay":
    data["WINDOW.md"] = WINDOW_NOTES if args.look else PAGE_NOTES
if web:
    data["AGENTS.md"] = (source / base / "web/AGENTS.md.in").read_text(encoding="utf-8").replace("PACKAGE", name).replace("TITLE", args.title)
data["CLAUDE.md"] = "@AGENTS.md\n"
data["NOTES.md"] = f"""# {args.title}: what we know so far

What the person wants, in their own words:

What they liked and disliked when they heard it:

What was tried and did not work:

What nobody has checked yet: a real music program, other systems.
"""
target.mkdir(parents=True)
for path, content in data.items():
    dest = target / path
    dest.parent.mkdir(exist_ok=True, parents=True)
    dest.write_text(content, encoding="utf-8")
if web:
    print(f"Created {target}\nThe web page is for Mac VST3 only. On an Apple silicon Mac run sh build.sh there.\n"
          "On Windows x64 run .\\build.cmd for native knobs. On Linux run sh build.sh for host controls.\n"
          "Play the drums with notes from your music program on all three. See AGENTS.md for setup.")
else:
    sound = "starter/main.blood" + (", the window in WINDOW.md" if "WINDOW.md" in data else "")
    print(f"Created {target}\nThe sound is in {sound}. AGENTS.md there says what the kit's own page says.")
    if args.base == "keys":
        print("This synth is a VST3 today. The kit's Audio Unit and CLAP do not take an instrument of this kind yet, so it is not for Logic or GarageBand.")
    print("Next:")
    print(f'cd "{target}"\n.\\build.cmd' if sys.platform == "win32" else f"cd {shlex.quote(str(target))} && sh build.sh")
