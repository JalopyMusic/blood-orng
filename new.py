"""Copy the starter and its offline check into a new, independent workspace."""
from pathlib import Path
import argparse
import re
import uuid

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("directory", type=Path, help="unused path ending in a lowercase package name")
parser.add_argument("title", help="display name, e.g. Stereo Level")
parser.add_argument("vendor", help="your company or author name")
parser.add_argument("identifier", help="your reverse-domain bundle identifier")
parser.add_argument("--maker", help="four letters or digits with a capital: your Audio Unit maker code. "
                    "Made from the vendor name if left out")
parser.add_argument("--from", dest="base", choices=("starter", "one-knob", "stairwell", "patchbay", "pads"), default="starter",
                    help="what to copy: the gain effect (default), an effect with one Mix knob, the echo in examples/stairwell, examples/patchbay with boxes and cables in its window, or a drum instrument with eight pads in its window")
parser.add_argument("--body", metavar="NAME", help="the colors of a window with --look device, else one that your identifier picks")
parser.add_argument("--look", choices=("cream", "device", "enamel", "poster", "print"),
                    help="a finished window in this look: a compressor, or with --from pads the drum instrument. pkg/looks/README.md shows them")
args = parser.parse_args()
if args.look and args.base not in ("starter", "pads"):
    parser.error("--look goes alone or with --from pads.")
if args.base == "pads" and not args.look:
    args.look = "device"
face = "pads" if args.base == "pads" else "compressor" # the window in the look
source = Path(__file__).resolve().parent
target = args.directory.resolve()
name = target.name
if source in target.parents or target == source:
    parser.error("Choose a directory outside this workspace.")
if target.exists() or args.directory.is_symlink():
    parser.error("Choose a new directory. Existing projects are never overwritten.")
if not re.fullmatch("[a-z][a-z0-9]{1,30}", name) or name in ("dualgain", "recall", "orng", "std", "holdfast", "potlid", "patchbay", "pictures", "cream", "device", "enamel", "poster", "print"):
    parser.error("Use a new Blood package name of 2–31 lowercase letters and digits starting with a letter.")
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
    ".gitignore", ".gitattributes", "LICENSE", "STEINBERG-LICENSE.txt", "workspace.blood", "package.lock", "build.sh", "tools.sh",
    "starter/main.blood", "starter/package.blood", "check/main.blood", "check/sound.blood", "check/package.blood",
    "get.sh", "report.sh", "hear.sh", "next.sh", "pack.sh", "SELLING.md", "facts.txt", "build.cmd", "windows.py",
    "au.sh", "pkg/au/edge/who.py", "tests/au/host.c", "tests/au/vst3.c", "tests/au/vst3.h", "tests/abi.h", "tests/way.h",
]
# Whole folders, so that a file added to the kit is never missing in a new project.
for folder in ("hear", "pkg/sound", "pkg/native", "pkg/vst3/edge", "pkg/vst3/exporter", "pkg/vst3/host", "pkg/au", "pkg/au/edge"):
    files += sorted(p.relative_to(source).as_posix() for p in (source / folder).iterdir()
                    if p.suffix in (".blood", ".c", ".h", ".m", ".sh") and p.name[0] != ".")

base = f"examples/{args.base}" if args.base in ("stairwell", "patchbay") else "examples/potlid" if args.base == "pads" else "examples/holdfast" if args.look else "starter"
old_name, old_title = {"examples/stairwell": ("stairwell", "Stairwell"), "examples/holdfast": ("holdfast", "Holdfast"), "examples/potlid": ("potlid", "Potlid"), "examples/patchbay": ("patchbay", "Patchbay")}.get(base, ("dualgain", "Dual Gain"))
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
if args.look:
    look = f"pkg/looks/{args.look}"
    parts = ["pkg/draw", "pkg/hands", "pkg/window", "pkg/referee"] + (["pkg/panel"] if args.look == "device" else [])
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
        if args.base == "patchbay":
            more = "".join(f', "{p}"' for p in PAGE) + ', "pictures"'
        return re.sub(r'members: \[.*\]', 'members: ["pkg/sound", "pkg/native", "pkg/vst3/exporter", "pkg/vst3/edge", "pkg/vst3/host", "pkg/au", "pkg/au/edge", "starter", "check", "hear"' + more + "]", text)
    if path == "look.sh":
        return once(text, "pkg=dualgain", "pkg=" + name)
    if path == "pictures/main.blood" and args.base == "patchbay":
        return text.replace("patchbay", name)
    if path == "pictures/main.blood":
        return once(text, "LOOK.compressor", name if args.base == "pads" else f"{args.look}.compressor")
    if path == ("starter/window.blood" if args.base == "pads" else "look/compressor.blood"):
        text = once(text, f'"{old_title}"', f'"{args.title}"')
    if path == "look/theme.blood" and args.look == "device":
        for key, color in zip(("top", "ground", "well", "ink", "quiet", "accent", "screen", "knob", "cap", "mark"), [BODIES[body][0], *BODIES[body][:9]]):
            text, found = re.subn(rf"\b{key}: 0x[0-9a-f]{{6}}", f"{key}: 0x{color}", text)
            if found != 1:
                parser.error(f"Expected one {key} in {path}.")
        return section(text, "pads: [0x", "], small", "pads: [" + ", ".join("0x" + c for c in BODIES[body][9:]))
    if path == "windows.py":
        return once(text, 'STARTER = "dualgain"', f'STARTER = "{name}"')
    if path == "build.sh":
        return once(once(text, "pkg=dualgain", "pkg=" + name), "music.jalopy.orng.dualgain", args.identifier)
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

NOTES_FOR_AGENTS = """# TITLE, a VST3 plug-in made with ORNG

Read NOTES.md first. It says what the person wants and what was tried.

- The sound is `stereo` in `starter/main.blood`, in the language Blood. `export PATH="$HOME/blood-0.0.28:$PATH"`, then `blood guide style` and `blood map --sig pkg/sound` before you write.
- `sh get.sh` once on a new computer. It belongs to what your person asked for and needs no question, unless they or your own rules want one. Mention that it put about 250 MB into the home folder, on Linux up to 150 MB more, and that deleting `~/blood-0.0.28`, `~/.local/share/orng` and `~/.orng-part` undoes it. Then `sh build.sh`. It finds Blood in ~/blood-0.0.28, builds, checks that settings come back, plays music through the plug-in and lists what this computer has to hear and try it. Lines that begin with LOOK need a repair or a reason.
- For an Audio Unit on a Mac run `sh au.sh`, outside your sandbox if you have one, with the permission your tool needs. Exit 3 and `NOT TESTED` mean that the sandbox kept macOS from loading any Audio Unit, not that yours is bad.
- Knobs with real units: `orng.vst3.knob` and `knob_log`, read with `orng.vst3.real`. See the comment above `CONTROLS`.
- **On Windows** build in Windows itself with `.\\build.cmd`, also in the new project. The setup in https://github.com/JalopyMusic/blood-orng/blob/main/WINDOWS.md installs Git, Python and Microsoft's compiler, so ask your person before it. It also writes the two sounds and the picture. `get.sh`, `hear.sh`, `next.sh` and `report.sh` are for Mac and Linux. A build inside WSL makes a Linux plug-in that no Windows music program loads.
- Never change the class IDs, the control IDs or the bundle identifier. Saved projects find the plug-in by them.
- In the sound code: no allocation, no locks, no files.
- `sh build.sh --test` compares with `check/sound.blood`. Write the samples your design should give, worked out apart from the code.
- Your person may not be a programmer. Ask, and wait for the yes, before you copy anything into a plug-in folder (also the ones in the home folder), open a program, use the screen or spend anything. Say what you did not check.

When the sound is ready, finish like this:

1. Run `sh build.sh` without `--build-only`. Look at `build/hear/picture.png` yourself, without opening a window on their screen. An instrument has none. Repair every LOOK line, or say why it is meant to be so.
2. Tell your person in plain words what they have, and give them the two sounds from `build/hear` to compare, or the one sound of an instrument. No file talk beyond that. If they have a recording of their own, a guitar or a drum loop, `sh hear.sh their-file.wav` plays that through the plug-in.
3. Say which of their music programs can load it, and what nobody has tried yet.
4. End with a question: which of the two sounds they like better, or how they like the one sound of an instrument, and what bothers them. If a music program was found, offer to put it in there. If the build also names something that can use the screen, offer to have it tried there the way a musician would. Say that this uses their screen for some minutes, that the maker of that tool sees the screen, and that it may count against their plan. Wait for the yes, and have private windows closed first.
5. Give a screen helper a person and a goal, no clicks: "You make music at home. Load it on a drum loop, make the drums better, compare it on and off, save, close, open the project again. Tell me what confused you and whether your settings came back." With two versions, do not say which is new.
6. Write what they want for the sound and what you learned into NOTES.md. No names, nothing private: it goes along when the project is shared. If the kit got in your way, `sh report.sh` writes a report without names, paths or code. Add one sentence, show it to them, and they decide about posting it.
7. If your person wants to pass it on or sell it, run `sh pack.sh` on a Mac instead of packing by hand, and read SELLING.md first. Write `ABOUT.txt` beforehand: what it does and each knob in one line, for the person who gets it. If you made up the names of the plug-in or its maker, say so and ask for theirs. Never leave our name there as the maker. The certificate and its password are theirs: ask only for the two names that `pack.sh` takes.
"""

WINDOW_NOTES = """
## The window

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
    "pads": """- `starter/window.blood`: `NAMES` and `KEYS` are the pads and the notes they play, `KIND` their colors, `split` and `place` say what is where. `listed` lists it, `painted` draws from that list, `words` says what a value means, `shape` runs the real sound for the display. """ + PARTS + """
- For fewer pads or knobs, shorten these lists with `COUNT`, and `DRUMS` and `CONTROLS` in `starter/main.blood`, and give the rest more room in `split` and `place`.
- **A pad in the window plays a note.** Its ID is `NOTES` + the note, and the sound hears it in `notes` like a keyboard or a drum pad. The music program does not record it.
""" + ENTRIES,
}[face])

PAGE_NOTES = """
## The window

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
    deps: [Dep {{ name: "orng.referee" }}, Dep {{ name: "orng.window" }}, Dep {{ name: "{name if args.base == "pads" else args.look}" }}]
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
data["AGENTS.md"] = NOTES_FOR_AGENTS.replace("TITLE", args.title).replace("KIT", source.name) + (WINDOW_NOTES if args.look else PAGE_NOTES if args.base == "patchbay" else "")
data["CLAUDE.md"] = "@AGENTS.md\n"
data["NOTES.md"] = f"""# {args.title}: what we know so far

What the person wants, in their own words:

What they liked and disliked when they heard it:

What was tried and did not work:

What nobody has checked yet: a real music program, other systems.
"""
target.mkdir()
for path, content in data.items():
    dest = target / path
    dest.parent.mkdir(exist_ok=True, parents=True)
    dest.write_text(content, encoding="utf-8")
print(f"Created {target}\nKeep both IDs. Write the sound in starter/main.blood, then build there with sh build.sh, on Windows with build.cmd. AGENTS.md there has the rest.")
