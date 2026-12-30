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
parser.add_argument("--from", dest="base", choices=("starter", "one-knob", "stairwell"), default="starter",
                    help="what to copy: the gain effect (default), an effect with one Mix knob, or the echo in examples/stairwell")
args = parser.parse_args()
source = Path(__file__).resolve().parent
target = args.directory.resolve()
name = target.name
if source in target.parents or target == source:
    parser.error("Choose a directory outside this workspace.")
if target.exists() or args.directory.is_symlink():
    parser.error("Choose a new directory. Existing projects are never overwritten.")
if not re.fullmatch("[a-z][a-z0-9]{1,30}", name) or name in ("dualgain", "recall", "orng", "std"):
    parser.error("Use a new Blood package name of 2–31 lowercase letters and digits starting with a letter.")
if not re.fullmatch(r"[A-Za-z][A-Za-z0-9-]*(\.[A-Za-z0-9-]+){2,}", args.identifier):
    parser.error("Use a reverse-domain identifier such as com.example.myfx.")
for label in (args.title, args.vendor):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9 .&'_-]{0,62}", label):
        parser.error("Use 1–63 ASCII letters, digits, spaces or . & ' _ - in names. Start with a letter or digit.")

# Give the processor and controller independent UUIDs once. The test pins both.
ids = {k: "".join(f"\\x{x:02x}" for x in uuid.uuid4().bytes) for k in ("PROCESSOR", "CONTROLLER")}
files = [
    ".gitignore", "LICENSE", "STEINBERG-LICENSE.txt", "workspace.blood", "package.lock", "build.sh", "tools.sh",
    "starter/main.blood", "starter/package.blood", "check/main.blood", "check/sound.blood", "check/package.blood",
    "build.cmd", "windows.py",
]
# Whole folders, so that a file added to the kit is never missing in a new project.
for folder in ("pkg/sound", "pkg/vst3/edge", "pkg/vst3/exporter", "pkg/vst3/host"):
    files += sorted(p.relative_to(source).as_posix() for p in (source / folder).iterdir()
                    if p.suffix in (".blood", ".c", ".h", ".m", ".sh") and p.name[0] != ".")

base = "examples/stairwell" if args.base == "stairwell" else "starter"
old_name, old_title = ("stairwell", "Stairwell") if args.base == "stairwell" else ("dualgain", "Dual Gain")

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
    if path == "pkg/vst3/edge/export.c":
        if text.count('.vendor="Jalopy Music"') != 2:
            parser.error("Expected two factory vendor fields.")
        return text.replace('.vendor="Jalopy Music"', f'.vendor="{args.vendor}"')
    if path == "workspace.blood":
        return re.sub(r'members: \[.*\]', 'members: ["pkg/sound", "pkg/vst3/exporter", "pkg/vst3/host", "starter", "check"]', text)
    if path == "windows.py":
        return once(text, 'STARTER = "dualgain"', f'STARTER = "{name}"')
    if path == "build.sh":
        return once(once(text, "pkg=dualgain", "pkg=" + name), "music.jalopy.orng.dualgain", args.identifier)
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
        return text.replace(f'b"{old_title}"', f'b"{args.title}"').replace(old_name, name)
    return text

data = {}
for p in files:
    origin = p.replace("starter/", base + "/", 1) if p.startswith("starter/") else p
    data[p] = transform(p, (source / origin).read_text(encoding="utf-8"))
target.mkdir()
for path, content in data.items():
    dest = target / path
    dest.parent.mkdir(exist_ok=True, parents=True)
    dest.write_text(content, encoding="utf-8")
print(f"Created {target}\nKeep both IDs. Build there with build.cmd on Windows or sh build.sh on Mac and Linux.")
