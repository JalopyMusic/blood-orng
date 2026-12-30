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
parser.add_argument("--from", dest="base", choices=("starter", "one-knob", "stairwell"), default="starter",
                    help="what to copy: the gain effect (default), an effect with one Mix knob, or the echo in examples/stairwell")
parser.add_argument("--look", choices=("cream", "device", "enamel", "poster", "print"),
                    help="a compressor with a finished window in this look, instead of --from. pkg/looks/README.md shows them")
args = parser.parse_args()
if args.look and args.base != "starter":
    parser.error("Choose --look or --from, not both.")
source = Path(__file__).resolve().parent
target = args.directory.resolve()
name = target.name
if source in target.parents or target == source:
    parser.error("Choose a directory outside this workspace.")
if target.exists() or args.directory.is_symlink():
    parser.error("Choose a new directory. Existing projects are never overwritten.")
if not re.fullmatch("[a-z][a-z0-9]{1,30}", name) or name in ("dualgain", "recall", "orng", "std", "holdfast", "pictures", "cream", "device", "enamel", "poster", "print"):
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
    "get.sh", "report.sh", "hear.sh", "next.sh", "facts.txt", "build.cmd", "windows.py",
    "au.sh", "pkg/au/edge/who.py", "tests/au/host.c", "tests/au/vst3.c", "tests/au/vst3.h", "tests/abi.h", "tests/way.h",
]
# Whole folders, so that a file added to the kit is never missing in a new project.
for folder in ("hear", "pkg/sound", "pkg/native", "pkg/vst3/edge", "pkg/vst3/exporter", "pkg/vst3/host", "pkg/au", "pkg/au/edge"):
    files += sorted(p.relative_to(source).as_posix() for p in (source / folder).iterdir()
                    if p.suffix in (".blood", ".c", ".h", ".m", ".sh") and p.name[0] != ".")

base = "examples/stairwell" if args.base == "stairwell" else "examples/holdfast" if args.look else "starter"
old_name, old_title = {"examples/stairwell": ("stairwell", "Stairwell"), "examples/holdfast": ("holdfast", "Holdfast")}.get(base, ("dualgain", "Dual Gain"))
# Where a file of the project comes from, when that is not its own place in the kit.
moved = {}
if args.look:
    look = f"pkg/looks/{args.look}"
    parts = ["pkg/draw", "pkg/hands", "pkg/window", "pkg/referee"] + (["pkg/panel"] if args.look == "device" else [])
    for folder in parts:
        files += sorted(p.relative_to(source).as_posix() for p in (source / folder).iterdir()
                        if p.suffix == ".blood" and p.name[0] != "." and not p.name.endswith("_tests.blood"))
    files.append("pkg/draw/OFL-Inter.txt")
    moved = {"look.sh": "pkg/window/look.sh", "pictures/main.blood": "pkg/window/pictures.blood.in",
             "pkg/window/try/try.m": "pkg/window/try/try.m", "pkg/window/try/abi.h": "tests/abi.h"}
    moved.update({"look/" + p.name: f"{look}/{p.name}" for p in sorted((source / look).glob("*.blood"))})
    moved.update({"starter/" + p.name.replace("holdfast_", "starter_"): f"{base}/{p.name}" for p in sorted((source / base).glob("*.blood"))})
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
        return re.sub(r'members: \[.*\]', 'members: ["pkg/sound", "pkg/native", "pkg/vst3/exporter", "pkg/vst3/edge", "pkg/vst3/host", "pkg/au", "pkg/au/edge", "starter", "check", "hear"' + more + "]", text)
    if path == "look.sh":
        return once(text, "pkg=dualgain", "pkg=" + name)
    if path == "pictures/main.blood":
        return once(text, "LOOK.compressor", args.look + ".compressor")
    if path == "look/compressor.blood":
        return once(text, '"Holdfast"', f'"{args.title}"')
    if path == "windows.py":
        return once(text, 'STARTER = "dualgain"', f'STARTER = "{name}"')
    if path == "build.sh":
        return once(once(text, "pkg=dualgain", "pkg=" + name), "music.jalopy.orng.dualgain", args.identifier)
    if path == "au.sh":
        text = once(text, "maker=OrnG", "maker=" + maker) # the vendor comes from the VST3 edge
        return once(once(text, "music.jalopy.orng.dualgain", args.identifier), "pkg=dualgain", "pkg=" + name)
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
        return text.replace(f'b"{old_title}"', f'b"{args.title}"').replace(old_name, name)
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
"""

WINDOW_NOTES = """
## The window

`starter/editor.blood` says which window opens. It lies in `look/`, a complete set of controls that now belongs to this project.

- `sh look.sh` after every change: it uses the window like a hand, says in plain sentences what does not work, and writes seven pictures into `build/pictures`. It needs no screen. Open the pictures yourself, mend the worst thing, and look again: twice at least. After `sh build.sh` it also tries the built plug-in, on a Mac.
- `look/theme.blood` has the colors and text sizes. Change `accent` first, so that it is this instrument and no other.
- `look/compressor.blood`: `items` says what is where, `paint` draws from that list, `real` and `words` say what a value means. `look/drums.blood` has pads and steps, `look/everything.blood` has every part there is. Call `case plate knob slider fader button switch step pad`, do not draw your own knobs.
- **The ID of an entry in `items` is its place in `CONTROLS`** in `starter/main.blood`. Entry 0 is the host's first parameter. A new knob needs both, and Bypass stays last. A pad or a button that is a parameter is above 0 while it is held, so the sound hears it in `p`. An entry with an ID beyond the parameters stays inside the window.
- `orng_meters` writes what the window gets as `live`.
- `blood test starter` compares sound, window and parameters. The first two tests belong to the compressor: change them with the sound. `sh build.sh --test` belongs to another starter and does not fit here.
"""

data = {"pictures/package.blood": f"""Package {{
    name: "pictures"
    entry: "pictures.main"
    caps: [.Fs, .Env, .Stdio]
    deps: [Dep {{ name: "orng.referee" }}, Dep {{ name: "orng.window" }}, Dep {{ name: "{args.look}" }}]
}}
"""} if args.look else {}
for p in files:
    origin = moved[p] if p in moved else p.replace("starter/", base + "/", 1) if p.startswith("starter/") else p
    data[p] = transform(p, (source / origin).read_text(encoding="utf-8"))
data["AGENTS.md"] = NOTES_FOR_AGENTS.replace("TITLE", args.title).replace("KIT", source.name) + (WINDOW_NOTES if args.look else "")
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
