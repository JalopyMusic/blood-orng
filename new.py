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
parser.add_argument("--from", dest="base", choices=("starter", "stairwell"), default="starter",
                    help="what to copy: the gain effect (default) or the echo in examples/stairwell")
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
    "pkg/vst3/edge/bundle.sh", "pkg/vst3/edge/target.sh", "pkg/vst3/edge/abi.h", "pkg/vst3/edge/export.c", "pkg/vst3/edge/view.h",
    "build.cmd", "windows.py", "pkg/vst3/edge/windows-loader.h", "pkg/vst3/edge/windows-view.h",
    "pkg/vst3/edge/child.h", "pkg/vst3/edge/child.m",
]
files += sorted(str(p.relative_to(source)) for p in (source / "pkg/sound").glob("*.blood"))
for folder, members in [
    ("exporter", "wait.c package core bank render lanes held gesture bank_tests bypass_tests gesture_tests"),
    ("host", "package automation dials layout load native bundle offers host render notes profile programs recall tests calls.c"),
]:
    for member in members.split():
        leaf = member if "." in member else member + ".blood"
        files.append(f"pkg/vst3/{folder}/{leaf}")

base = "starter" if args.base == "starter" else "examples/" + args.base
old_name, old_title = ("dualgain", "Dual Gain") if args.base == "starter" else (args.base, args.base.title())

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
        return text.replace('STARTER = "dualgain"', f'STARTER = "{name}"')
    if path == "build.sh":
        return text.replace("music.jalopy.orng.dualgain", args.identifier).replace("pkg=dualgain", "pkg=" + name)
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
