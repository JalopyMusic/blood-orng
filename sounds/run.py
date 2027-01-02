"""python3 sounds/run.py [NAME ...]   Build the programs you can listen to, run them and keep their WAVs in build/sounds.
Without a name it takes all of them. The first run downloads Blood's own audio package, once."""
from concurrent.futures import ThreadPoolExecutor
import pathlib, shutil, subprocess, sys

root = pathlib.Path(__file__).resolve().parents[1]
source, out = root / "sounds", root / "build/sounds"
programs = sorted(p.parent.name for p in source.glob("*/main.blood"))
wanted = sys.argv[1:] or programs
if unknown := sorted(set(wanted) - set(programs)):
    sys.exit(f"No program called {', '.join(unknown)}. There are: {', '.join(programs)}")

# A workspace of its own, because the kit itself builds without any download.
work = out / "work"
out.mkdir(parents=True, exist_ok=True)
if work.exists():
    shutil.rmtree(work)
shutil.copytree(source, work, ignore=shutil.ignore_patterns("run.py", "README.md"))
for name in ("sound", "state", "judge", "hosting"):
    shutil.copytree(root / "pkg" / name, work / "pkg" / name)
if subprocess.run(["blood", "pkg", "fetch"], cwd=work).returncode:
    sys.exit("Blood's audio package could not be downloaded. The rest of the kit does not need it.")

def wav(name):
    return out / (name + ".wav")

def build(name, to=None):
    to = to or name
    exe = out / (to + (".exe" if sys.platform == "win32" else ""))
    done = subprocess.run(["blood", "build", name + ".main", "--release", "--offline", "--frozen", "--db", out / "db" / to, "-o", exe],
                          cwd=work, capture_output=True, text=True, encoding="utf-8", errors="replace")
    return exe, "" if done.returncode == 0 else f"build {name} exited {done.returncode}\n{done.stdout}{done.stderr}"

def run(name):
    exe, trouble = build(name)
    if trouble:
        return name, trouble
    calls = {"wire": [["low", wav(name)], ["high", out / "wire-high.wav"]],
             "rack": [["scan"], ["save", "invert", out / "rack.state"], ["render", out / "rack.state", wav(name)]]}
    if name == "files":  # the same sound twice, then two different ones
        one, other = out / "files-1.wav", out / "files-2.wav"
        text = ""
        plucks, trouble = build("wire", "files-wire")
        if trouble:
            return name, trouble
        for note, path in (("low", one), ("high", other)):
            if subprocess.run([plucks, note, path], capture_output=True).returncode:
                return name, "wire made no WAV"
        for pair, want in (((one, one), 0), ((one, other), 1)):
            done = subprocess.run([exe, *pair], capture_output=True, text=True, encoding="utf-8", errors="replace")
            text += done.stdout
            if done.returncode != want:
                return name, f"exit {done.returncode}, expected {want}\n{text}{done.stderr}"
    else:
        text = ""
        for words in calls.get(name, [[wav(name)]]):
            done = subprocess.run([exe, *words], capture_output=True, text=True, encoding="utf-8", errors="replace")
            text += done.stdout
            if done.returncode:
                return name, f"exit {done.returncode}\n{text}{done.stderr}"
    (out / (name + ".txt")).write_text(text, encoding="utf-8")
    if len(wanted) == 1:
        print(text, end="")
    return name, ""

bad = 0
with ThreadPoolExecutor(max_workers=3) as pool:
    for name, trouble in pool.map(run, wanted):
        print(name, "FAILED\n" + trouble if trouble else "ok")
        bad += bool(trouble)
print(f"{len(wanted) - bad} of {len(wanted)} programs passed. The WAVs and what each program measured are in {out}")
sys.exit(bool(bad))
