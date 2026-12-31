"""python3 tests/show/run.py   Does the one page for agents hold, and does show.py show every building block?
The page has to stay short, its Blood has to compile, and the shapes `memory` and `side` have to build as a plug-in, `notes` too, `song` has to compile.
The examples of show.py are tests of their packages, so `blood test` runs them."""
import os, pathlib, re, subprocess, sys, tempfile

root = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root))
sys.dont_write_bytecode = True
import show

LIMIT = 6000 # characters. Everything on the page is sent again with every step an agent takes.

def missing(names, known):
    return sorted(set(names) - set(known))

page = (root / "AGENTS.md").read_text(encoding="utf-8")
if len(page) > LIMIT: sys.exit(f"AGENTS.md has {len(page)} characters, {LIMIT} is the limit. Move something into FINISH.md or KIT.md.")
for name in re.findall(r"\]\(([\w./]+\.md)\)", page):
    if not (root / name).is_file(): sys.exit(f"AGENTS.md names {name}, which is not there.")

# A block is a type with a step, or the clock that they share. The others are values that a block takes or gives.
known = show.examples()
blocks = {"Rate", "Bank"}
for path in (root / "pkg/sound").glob("*.blood"):
    if not path.name.endswith("_tests.blood"):
        blocks |= set(re.findall(r"^pub fn (\w+)\.step\(", path.read_text(encoding="utf-8"), re.M))
blocks -= {"PhaseDepth"} # belongs to PhasePair
if missing(blocks, known): sys.exit("show.py has no example for: " + ", ".join(missing(blocks, known)))
if missing([*blocks, "Planted"], known) != ["Planted"]: sys.exit("This test does not notice a block without an example.")
for name in known:
    said = subprocess.run([sys.executable, "-s", "-B", root / "show.py", name], capture_output=True, text=True, encoding="utf-8", errors="replace", env=dict(os.environ, PYTHONIOENCODING="ascii"))
    # Without -I, so that Python listens to the wrong alphabet and show.py has to put it right.
    if said.returncode or "\ufffd" in said.stdout or not said.stdout.startswith(name + ", ") or len(said.stdout) > 2600:
        sys.exit(f"show.py {name}: exit {said.returncode}, {len(said.stdout)} characters.")
    types = re.findall(r"^pub (?:struct|enum) (\w+)", said.stdout, re.M)
    if len(types) != len(set(types)): sys.exit(f"show.py {name} shows two types with one name: {', '.join(types)}")
    if name in blocks and f"pub fn {name}." not in said.stdout: sys.exit(f"show.py {name} shows none of its functions.")
if subprocess.run([sys.executable, "-I", root / "show.py", "nosuchblock"], capture_output=True).returncode != 1:
    sys.exit("show.py found a block that does not exist.")

# build.sh leaves out lines that say yes. A planted warning has to come through in every place, and a failure with its number.
if sys.platform != "win32":
    build = (root / "build.sh").read_text(encoding="utf-8")
    part = re.search(r"^checked=.*?^}\n", build, re.M | re.S)[0]
    planted = ["warning.c:1:2: warning: valid on disk", "/a/warning.vst3: warning: valid on disk", "/a/b.vst3: main executable failed strict validation",
        "LOOK: the knob does nothing, the meter moves", "clang: warning: unused, the meter moves", "ok: built x -> /a: 1 warning", "ok: check 2 refused",
        "Level: it stays where it is, the meter moves", "No parameter of the host: a warning lamp."]
    fine = {"checked": ["ok: check"], "built": ["ok: built my.main -> /a b/c.a", "/a/b.vst3: valid on disk"], "looked": ["window 420 x 260", "picture /a/b.png", "note 36: peak 0.40, the window shows it"]}
    with tempfile.TemporaryDirectory(prefix="orng-quiet-") as room:
        room = pathlib.Path(room)
        def run(what, lines, code=0, path=os.environ["PATH"], talk=""):
            (room / "lines.txt").write_text("".join(line + "\n" for line in lines), encoding="utf-8")
            (room / "try.sh").write_text(f'stage="{room}"\n{part}quiet "${what}" sh -c "cat \'{room}/lines.txt\'; exit {code}"\n', encoding="utf-8")
            done = subprocess.run(["/bin/sh", room / "try.sh"], capture_output=True, text=True, env=dict(os.environ, PATH=path, ORNG_TALK=talk))
            return done.returncode, (done.stdout + done.stderr).splitlines()
        (room / "bin").mkdir()
        (room / "bin/awk").write_text("#!/bin/sh\nexit 2\n")
        (room / "bin/awk").chmod(0o755)
        for what, yes in fine.items():
            if run(what, yes + planted) != (0, planted): sys.exit(f"build.sh hides a warning, or shows a yes, for {what}: {run(what, yes + planted)}")
            if run(what, yes, 7) != (7, yes): sys.exit(f"build.sh hides a failure for {what}.")
            if run(what, yes, talk="all") != (0, yes): sys.exit("ORNG_TALK=all does not show everything.")
            if run(what, yes, path=f"{room}/bin:" + os.environ["PATH"]) != (0, yes): sys.exit("build.sh hides lines when its filter fails.")

late = {"ignore_cleanup_errors": True} if sys.platform == "win32" else {}
with tempfile.TemporaryDirectory(prefix="orng-show-", **late) as room:
    project = pathlib.Path(room).resolve() / "shown"
    subprocess.run([sys.executable, "-I", root / "new.py", project, "My Shown", "Example Audio", "com.example.shown"], check=True, stdout=subprocess.DEVNULL)
    if (project / "AGENTS.md").read_text(encoding="utf-8").split("## The sound\n")[1] != page.split("## The sound\n")[1]:
        sys.exit("The page of a new project and the page of the kit differ.")
    for name in ("FINISH.md", "SELLING.md", "NOTES.md", "show.py"):
        if not (project / name).is_file(): sys.exit(f"The page names {name}, and a new project has none.")
    if subprocess.run([sys.executable, "-I", project / "show.py", "memory"], capture_output=True).returncode: sys.exit("show.py does not work in a new project.")
    # Every other beginning: its page has to name the function that is there and numbers that are free. Both are used here as it says.
    for name, more in (("myknob", ["--from", "one-knob"]), ("mycream", ["--look", "cream"]), ("mypads", ["--from", "pads"]), ("myroom", ["--from", "stairwell"]), ("mycables", ["--from", "patchbay"])):
        other = pathlib.Path(room).resolve() / name
        subprocess.run([sys.executable, "-I", root / "new.py", other, "My Other", "Example Audio", "com.example." + name, *more], check=True, stdout=subprocess.DEVNULL)
        guide = (other / "AGENTS.md").read_text(encoding="utf-8")
        text = (other / "starter/main.blood").read_text(encoding="utf-8")
        sound = re.search(r"It is `(\w+)` in `starter/main.blood`", guide)[1]
        head = re.search(rf"^fn {sound}\(mut (\w+): .*\{{\n", text, re.M)
        if not head: sys.exit(f"AGENTS.md of {name} names {sound}, which is not in its sound.")
        call = re.search(r"`(orng\.vst3\.eased\(mut ([\w.]+), ([^,]+), [^`]*\))`", guide)
        if sound == "stereo" and "mut _own" in head[0]: text, new = text.replace(head[0], head[0].replace("_own", "own")), head[0].replace("_own", "own")
        else: new = head[0]
        if call[2] == "s.knobs":
            text = re.sub(r"^struct Sound \{", "struct Sound { knobs: [f64; 8],", text, flags=re.M)
            text, made = re.subn(r"^( +)Sound \{$", r"\1Sound { knobs: [0.0; 8],", text, flags=re.M)
            if made != 1: sys.exit(f"The test found {made} places in {name} where Sound is made.")
        elif re.search(rf"\b{re.escape(call[2])}\[{re.escape(call[3])}\]", text): sys.exit(f"AGENTS.md of {name} gives {call[2]}[{call[3]}] away, which the sound uses.")
        text = text.replace(new, new + f"    let planted_ease = {call[1]}\n    let planted_block = orng.sound.Split.new()\n    let _ = (planted_ease, planted_block)\n    let room = [0.0f64; 2]\n    let _ = soft(f.left, mut room)\n")
        text += "\n" + re.search(r"```blood\n(.*?)```", guide, re.S)[1]
        (other / "starter/main.blood").write_text(text, encoding="utf-8")
        checked = subprocess.run(["blood", "check", "--offline", "--frozen", "--db", other / "check-db"], cwd=other, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if checked.returncode: sys.exit(f"What AGENTS.md of {name} says does not compile there:\n{(checked.stdout + checked.stderr)[-1500:]}")
    main = project / "starter/main.blood"
    first = text = main.read_text(encoding="utf-8")
    start = text.index("fn stereo(")
    text = text[:start] + known["memory"][2] + text[text.index("\n}\n", start) + 3:]
    start = text.index('@export("orng_process_many")')
    text = text[:start] + text[text.index("\n}\n", start) + 3:]
    text += "\n" + re.search(r"```blood\n(.*?)```", page, re.S)[1].replace("fn soft(", "pub fn soft(")
    main.write_text(text, encoding="utf-8")
    build = ["cmd.exe", "/c", ".\\build.cmd"] if sys.platform == "win32" else ["sh", "build.sh"]
    done = subprocess.run(build, cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if done.returncode: sys.exit("The shape of show.py memory, with the Blood of AGENTS.md, does not build:\n" + (done.stdout + done.stderr)[-3000:])
    # The same project again, now with the song, which only has to compile, with notes alone and with a second input.
    for shape in ("song", "notes", "side"):
        start = first.index("fn stereo(")
        other = first[:start] + known[shape][2] + first[first.index("\n}\n", start) + 3:]
        start = other.index('@export("orng_process_many")')
        main.write_text(other[:start] + other[other.index("\n}\n", start) + 3:], encoding="utf-8")
        checked = subprocess.run(["blood", "check", "--offline", "--frozen", "--db", project / "check-db"], cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if shape == "notes" and not checked.returncode:
            # For notes alone: no sound goes in and none comes out, and the build has to say what was sent.
            main.write_text(main.read_text(encoding="utf-8").replace("(mut out, .Effect,", "(mut out, .Notes,"), encoding="utf-8")
            sent = subprocess.run(build, cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
            if sent.returncode or "6 notes come out, the first after 0 ms" not in sent.stdout: sys.exit("The shape of show.py notes, as .Notes, does not build or does not send six notes:\n" + (sent.stdout + sent.stderr)[-3000:])
        if checked.returncode: sys.exit(f"The shape of show.py {shape} does not compile:\n{(checked.stdout + checked.stderr)[-3000:]}")
    side = subprocess.run(build, cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if side.returncode: sys.exit("The shape of show.py side does not build:\n" + (side.stdout + side.stderr)[-3000:])
    if sys.platform != "win32":
        if len(done.stdout + done.stderr) > 1500: sys.exit(f"A build without a fault says {len(done.stdout + done.stderr)} characters:\n{done.stdout}{done.stderr}")
        # Quiet must not mean that a fault is hidden: the compiler's own words and the place have to come through.
        main.write_text(text.replace("orng.vst3.eased(mut s.knobs", "orng.vst3.eesed(mut s.knobs"), encoding="utf-8")
        done = subprocess.run(build, cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
        said = done.stdout + done.stderr
        if not done.returncode or "eesed" not in said or "starter/main.blood:" not in said: sys.exit(f"A build with a wrong name, exit {done.returncode}, does not say where:\n{said[-1500:]}")
print(f"The page has {len(page)} characters. {len(known)} blocks have an example. The shapes of a sound with memory and of one with a second input build, the one for notes alone sends them, the one with the song compiles.")
