"""python3 tests/git/run.py   Adds each library alone from Git to an empty project and runs a program that calls it.
Inside this workspace a library may do more than Blood allows one that comes from outside: only this shows it.
The repository is made here, from the files as they lie in this folder, also those not committed. No network."""
import concurrent.futures, os, pathlib, re, shutil, subprocess, sys, tempfile

root = pathlib.Path(__file__).resolve().parents[2]
sys.stdout.reconfigure(encoding="utf-8")
late = {"ignore_cleanup_errors": True} if sys.platform == "win32" else {}
room = tempfile.TemporaryDirectory(prefix="orng-git-", **late)
folder = pathlib.Path(room.name).resolve()
# Started from a git hook, git would take the hook's repository. And Blood keeps a copy of every repository it reads.
CLEAN = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")} | {"GIT_CONFIG_GLOBAL": os.devnull, "GIT_CONFIG_NOSYSTEM": "1", "XDG_CACHE_HOME": str(folder / "cache")}

if sys.platform == "win32" and subprocess.run(["git", "config", "--global", "--list"], env=CLEAN | {"GIT_CONFIG_GLOBAL": "NUL"}, capture_output=True).returncode:
    sys.exit("This Git refuses the settings file NUL that Blood gives it, so no library can be fetched. Update Git for Windows to 2.56.0(2) or newer: https://gitforwindows.org/")

def readme(library):  # the first program in its readme
    return (root / "pkg" / library / "README.md").read_text(encoding="utf-8").split("```blood\n", 1)[1].split("```", 1)[0]

toolchain = re.search(r'toolchain: "[^"]+"', (root / "workspace.blood").read_text(encoding="utf-8")).group()
PROGRAMS = {
    "recall": lambda: readme("recall"),
    "sound": lambda: (root / "checks/bandreturn/main.blood").read_text(encoding="utf-8"),
    "midi": lambda: readme("midi"), "fm": lambda: readme("fm"), "judge": lambda: readme("judge"), "hosting": lambda: readme("hosting"),
    "state": lambda: """namespace tryit

pub fn main() -> u8 fails { orng.state.Error } {
    let key = orng.state.Key { schema: 1, rate: 48000, revision: [9; 32] }
    let packet = orng.state.seal(key, [7, 8])?
    let page = orng.state.open(key, packet)?
    if page.len() == 2 && page[1] == 8 { 0 } else { 1 }
}
""",
    "hands": lambda: """namespace tryit

pub fn main() -> u8 {
    let items = [orng.hands.dial(1, "Level", "50 %", orng.hands.area(10.0, 10.0, 60.0, 60.0), 0.5)]
    let h = orng.hands.hands()
    let _ = orng.hands.handle(mut h, mut items, orng.hands.Event { phase: .Press, pointer: 1, x: 40.0, y: 40.0, button: 1 })
    let _ = orng.hands.handle(mut h, mut items, orng.hands.Event { phase: .Move, pointer: 1, x: 40.0, y: 20.0 })
    if orng.hands.valid(items) && items[0].value > 0.5 { 0 } else { 1 }
}
""",
    "draw": lambda: """namespace tryit

pub fn main() -> u8 {
    let px = [0u32; 3200]
    let c = orng.draw.canvas(mut px, 80, 40, 1.0, 0, 0, 80, 40)
    c.fill(c.area(), 0.0, 0x101418, 1.0)
    c.text("Mix", orng.hands.area(0.0, 0.0, 80.0, 40.0), 16.0, .Bold, .Center, 0xe8e4d8)
    let lit = 0u32
    for p in px { if (p & 0xffu32) > 0x80u32 { lit = lit + 1 } }
    if px[0] == 0x101418u32 && lit > 20 { 0 } else { 1 }
}
""",
    "vst3": lambda: """namespace tryit

const LEVEL: orng.vst3.Control = orng.vst3.knob(1, "Level", -60.0, 0.0, -18.0, "dB", 1)

// What a window calls for its own saved data. Without a window there is none.
fn saved(data: u64) -> bool needs { orng.vst3.Saved } {
    let n = orng.vst3.steps(data)
    orng.vst3.document(data) != 0 || orng.vst3.edit(data, [1u64, 2, 3]) || orng.vst3.undo(data) || orng.vst3.redo(data) || n[0] + n[1] != 0
}
pub fn main() -> u8 {
    provide { orng.vst3.Saved } { if orng.vst3.real(LEVEL, 1.0) == 0.0 && !saved(0) { 0 } else { 1 } }
}
""",
}
# orng.vst3 holds one C file, so it needs a yes. DETAILS.md sends people to new.py for it.
WITH = {"draw": ["hands"]}  # the guide says: add both
MORE = {"vst3": ("pkg/vst3/exporter", "allow_ffi: true, ")}

text = (root / "DETAILS.md").read_text(encoding="utf-8")
part = text.split("### Use one library in your own Blood program", 1)[1].split("\n## ", 1)[0]
promised = set(re.findall(r"orng\.(\w+)", part))
missing = promised - set(PROGRAMS)
if missing: sys.exit(f"DETAILS.md says these can be added alone, and there is no program here for them: {', '.join(sorted(missing))}")
if not {"sound", "midi", "fm", "judge", "hosting", "state", "recall"} <= promised: sys.exit("DETAILS.md no longer names all seven libraries. Change it or this test.")

def git(where, *words):
    return subprocess.run(["git", "-C", str(where), "-c", "user.name=test", "-c", "user.email=test@example.invalid", "-c", "core.autocrlf=false",
                           "-c", "commit.gpgsign=false", *words], check=True, capture_output=True, text=True, env=CLEAN).stdout.strip()

def kit(name, change=None):  # the pkg folder as it lies here, as a repository of its own
    place = folder / name
    shutil.copytree(root / "pkg", place / "pkg")
    shutil.copy(root / "workspace.blood", place)  # tells where a library of ours that another one needs lies
    if change: change(place)
    git(folder, "init", "-q", str(place)); git(place, "add", "-A"); git(place, "commit", "-qm", "test")
    return place, git(place, "rev-parse", "HEAD")

def alone(source, library):  # what went wrong, or nothing
    place, commit = source
    project = folder / f"{place.name}-{library}"; app = project / "app"; app.mkdir(parents=True)
    where, grant = MORE.get(library, (f"pkg/{library}", ""))
    deps = "".join(f'Dep {{ name: "orng.{l}", {g}source: .Git {{ url: "{place.as_uri()}", rev: "{commit}", path: "{w}" }} }}, '
                   for l, w, g in [(library, where, grant)] + [(l, f"pkg/{l}", "") for l in WITH.get(library, [])])
    (project / "workspace.blood").write_text(f'Workspace {{ members: ["app"], {toolchain} }}\n', encoding="utf-8")
    (app / "package.blood").write_text(f"""Package {{
    name: "tryit"
    version: "0.1.0"
    caps: []
    deps: [{deps}]
}}
""", encoding="utf-8")
    (app / "main.blood").write_text(re.sub(r"^namespace \w+", "namespace tryit", PROGRAMS[library](), count=1, flags=re.M), encoding="utf-8")
    program = project / ("tryit.exe" if sys.platform == "win32" else "tryit")
    for words in (["blood", "pkg", "lock"], ["blood", "check", "--frozen"], ["blood", "build", "tryit.main", "--frozen", "-o", str(program)], [str(program)]):
        run = subprocess.run(words, cwd=project, env=CLEAN | {"BLOOD_PKG_ALLOW_LOCAL": "1"}, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if run.returncode: return f"{' '.join(words[:3])} ended with {run.returncode}\n{(run.stdout + run.stderr)[-900:]}"

def reach(place):  # a fault on purpose: raw memory, which Blood allows to no library from outside
    with open(place / "pkg/state/packet.blood", "a", encoding="utf-8") as f:
        f.write("\npub fn peek(at: u64) -> u64 needs { std.Unsafe } { std.ffi.Ptr.from_raw<u64>(at).read() }\n")

good, bad = kit("kit"), kit("broken", reach)
wrong = 0
with concurrent.futures.ThreadPoolExecutor(3) as pool:
    for library, said in zip(PROGRAMS, pool.map(lambda l: alone(good, l), PROGRAMS)):
        print(f"orng.{library}: " + (f"FAILED alone: {said}" if said else "added alone, it checks, builds and runs")); wrong += bool(said)
said = alone(bad, "state")
if said and "Unsafe" in said: print("caught: a library that reads raw memory")
else: print(f"FAILED: a library that reads raw memory was not noticed: {said}"); wrong += 1
sys.exit(1 if wrong else 0)
