"""python3 tests/new/run.py   Makes one project from each base new.py offers and builds it, as a beginner does.
In a temporary folder, because new.py makes no project inside the kit.
The kit's own build cannot show that new.py forgot a file."""
import hashlib, pathlib, plistlib, re, shutil, subprocess, sys, tempfile

root = pathlib.Path(__file__).resolve().parents[2]
# Windows can hold a file a moment longer. Python 3.9 on a Mac does not know the option yet.
late = {"ignore_cleanup_errors": True} if sys.platform == "win32" else {}
room = tempfile.TemporaryDirectory(prefix="orng-new-", **late)
folder = pathlib.Path(room.name).resolve()
# With .\, because windows.py keeps Windows from finding programs in the current folder by name alone.
build = ["cmd.exe", "/c", ".\\build.cmd"] if sys.platform == "win32" else ["sh", "build.sh"]
# A music program lists plug-ins by company. The name of the kit's maker must not be left in somebody else's.
# The version stands once, in starter/package.blood. The program and the Finder have to say the same.
def named(project, name, version="2.31.4"):
    inside = project / "build" / (name + ".vst3") / "Contents"
    code = [inside / "Resources/engine.dll"] if sys.platform == "win32" else inside.glob(f"*/{name}*")
    program = b"".join(p.read_bytes() for p in code)
    if sys.platform == "darwin":
        told = plistlib.loads((inside / "Info.plist").read_bytes())
        if (told["CFBundleShortVersionString"], told["CFBundleVersion"]) != (version, version): return False
    return b"Example Audio" in program and b"Jalopy Music" not in program and version.encode() in program

# A person may name a place whose folders are not there yet.
deep = folder / "My Projects" / "not there yet" / "deep"
subprocess.run([sys.executable, "-I", root / "new.py", deep, "My Deep", "Example Audio", "com.example.deep"], check=True)
if not (deep / "starter/main.blood").is_file(): sys.exit("new.py makes no project in a folder that is not there yet.")

build_said = {}
# The sound test in a new project belongs to the starter. The echo brings other sound.
for name, more, test in (("plain", [], ["--test"]), ("fold", ["--from", "one-knob"], ["--test"]), ("echo", ["--from", "stairwell"], []), ("patch", ["--from", "patchbay"], []), ("box", ["--look", "device"], []), ("hit", ["--from", "pads"], []), ("face", ["--look", "cream"], []), ("keys", ["--from", "keys"], [])):
    project = folder / name
    subprocess.run([sys.executable, "-I", root / "new.py", project, "My " + name.title(), "Example Audio",
                    "com.example." + name, *more], check=True)
    package = project / "starter/package.blood"
    package.write_text(package.read_text(encoding="utf-8").replace('version: "0.1.0"', 'version: "2.31.4"'), encoding="utf-8")
    done = subprocess.run([*build, *test], cwd=project, stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace")
    print(done.stdout, end="", flush=True)
    if done.returncode: sys.exit(f"A new project does not build: new.py {' '.join(more)}")
    build_said[name] = done.stdout
    if sys.platform != "win32" and (project / "look.sh").is_file():
        picture = re.search("Open (.+[.]png) and look", done.stdout)
        if not picture or not (project / picture[1]).is_file(): sys.exit(f"{name}: the build names no picture of the window, or one that is not there.")
    if not (project / "build" / (name + ".vst3")).is_dir():
        sys.exit(f"{name}.vst3 is missing after a build that said yes.")
    if not named(project, name): sys.exit(f"{name}.vst3 does not carry the name of its company and version 2.31.4.")
if sys.platform == "darwin":
    # Logic goes by the number: 2.31.4 is 2 * 65536 + 31 * 256 + 4.
    # In the page's plug-in the cables are switches: with all of them off it is silent, and rightly.
    for name in ("plain", "patch"):
        if subprocess.run(["sh", "au.sh"], cwd=folder / name).returncode: sys.exit(f"The Audio Unit of a new project does not build: {name}")
    told = plistlib.loads((folder / "plain/build/plain.component/Contents/Info.plist").read_bytes())
    if (told["CFBundleShortVersionString"], told["AudioComponents"][0]["version"]) != ("2.31.4", 139012):
        sys.exit("The Audio Unit does not carry the version of its plug-in.")
print("New projects build, save and reopen.")

# The same project as an instrument. It has no sound input, so the check may not send any. This one is a drum: it hears note 56 only.
project = folder / "synth"
subprocess.run([sys.executable, "-I", root / "new.py", project, "My Synth", "Example Audio", "com.example.synth"], check=True)
main = project / "starter/main.blood"
text = main.read_text(encoding="utf-8")
head = "fn stereo("
if text.count(".Effect") != 1 or text.count(head) != 1: sys.exit("The sound of a new project has another shape now, update this test.")
text = text.replace(".Effect", ".Instrument")
DRUM = """fn stereo(mut s: [f64], f: orng.vst3.Frame, p: [f64], notes: [f64]) -> orng.vst3.Stereo {
    for i in 0..notes.len()/6 { if notes[i*6 + 1] > 0.0 && notes[i*6 + 2] == 56.0 { s[0] = 1.0 } }
    s[0] = s[0]*0.999
    orng.vst3.Stereo { left: s[0]*p[0], right: s[0]*p[1] }
}
"""
end = text.index("\n}\n", text.index(head)) + 3
# One drum, on the key of the cowbell: the listening tool has to find it.
for sound, words in ((DRUM, "Drum keys that sound: 56."), (DRUM.replace("== 56.0", "== 1.0"), "stays silent")):
    main.write_text(text[:text.index(head)] + sound + text[end:], encoding="utf-8")
    done = subprocess.run(build, cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
    said = done.stdout + done.stderr
    if "Saved the first two controls" not in said or words not in said: sys.exit(f"A new project does not build as an instrument:\n{said[-1500:]}")
print("A new project becomes an instrument.")

# A project with a finished window: its own tests, a hand in the window, and on a Mac the built plug-in as a host sees it.
if sys.platform != "win32":
    for project in (folder / "box", folder / "face"):
        done = subprocess.run(["sh", "look.sh"], cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
        said = done.stdout + done.stderr
        if done.returncode or "The hands find no fault" not in said: sys.exit(f"look.sh failed in a new project:\n{said[-1500:]}")
        if sys.platform == "darwin" and (said.count("wheel, VoiceOver: begin change end, seen") != 5 or "the meter moves" not in said):
            sys.exit(f"The built plug-in did not answer the hand:\n{said[-1500:]}")
        if len(list((project / "build/pictures").glob("*.png"))) < 7: sys.exit("look.sh wrote no pictures.")
    # The drum instrument: every pad in its window is heard.
    done = subprocess.run(["sh", "look.sh"], cwd=folder / "hit", capture_output=True, text=True, encoding="utf-8", errors="replace")
    said = done.stdout + done.stderr
    if done.returncode or "The hands find no fault" not in said: sys.exit(f"look.sh failed in a new drum instrument:\n{said[-1500:]}")
    if sys.platform == "darwin" and said.count("a press plays it") != 8: sys.exit(f"A pad of the new drum instrument is silent:\n{said[-1500:]}")
    # The synth: three octaves in its window, and a press on each key is heard.
    done = subprocess.run(["sh", "look.sh"], cwd=folder / "keys", capture_output=True, text=True, encoding="utf-8", errors="replace")
    said = done.stdout + done.stderr
    if done.returncode or "The hands find no fault" not in said: sys.exit(f"look.sh failed in a new synth:\n{said[-1500:]}")
    if sys.platform == "darwin" and said.count("a press plays it") != 37: sys.exit(f"A key of the new synth is silent:\n{said[-1500:]}")
    if "Turning each of 80 hidden controls did not change the saved song, so they are not compared." not in build_said["keys"]: sys.exit("The build of the new synth does not say how many controls it left out.")
    # A pad without a sound has to be named, not only listed.
    if sys.platform == "darwin":
        main = folder / "hit/starter/main.blood"
        text = main.read_text(encoding="utf-8")
        rim = "tone: 0.7, noise: 0.15, edge: 3000.0"
        if text.count(rim) != 1: sys.exit("The drum to silence is not in the new drum instrument.")
        main.write_text(text.replace(rim, "tone: 0.0, noise: 0.0, edge: 3000.0"), encoding="utf-8")
        if subprocess.run([*build, "--build-only"], cwd=folder / "hit", capture_output=True).returncode: sys.exit("The drum instrument with a silent pad does not build.")
        done = subprocess.run([folder / "hit/build/pictures/try", folder / "hit/build/preview/hit.vst3", folder / "hit/build/pictures/silent.png"], capture_output=True, text=True)
        if not done.returncode or "Rim is a pad that plays a note" not in done.stderr: sys.exit("A pad that stays silent was not noticed.")
        main.write_text(text, encoding="utf-8")
    done = subprocess.run(["sh", "look.sh"], cwd=folder / "patch", capture_output=True, text=True, encoding="utf-8", errors="replace")
    said = done.stdout + done.stderr
    if done.returncode or "All words fit" not in said: sys.exit(f"look.sh failed in a new project with a page:\n{said[-1500:]}")
    if sys.platform == "darwin" and said.count("wheel, VoiceOver: begin change end, seen") != 3: sys.exit(f"The page did not answer the hand:\n{said[-1500:]}")
    # And the hand has to notice a window that does not listen.
    editor = project / "starter/editor.blood"
    text = editor.read_text(encoding="utf-8")
    line = "orng.window.event(window(), w, e, values, meters, mut reply)"
    if text.count(line) != 1: sys.exit("The line to change is not in the window of the new project.")
    if sys.platform == "darwin":
        editor.write_text(text.replace(line, "1"), encoding="utf-8")
        if subprocess.run([*build, "--build-only"], cwd=project, capture_output=True).returncode: sys.exit("The deaf window does not build.")
        done = subprocess.run([project / "build/pictures/try", project / "build/preview/face.vst3", project / "build/deaf.png"], capture_output=True, text=True)
        if not done.returncode or "a drag told the host" not in done.stderr: sys.exit("A window that does not listen was not noticed.")
    for name in ("face", "hit", "patch", "keys"):
        if len(list((folder / name / f"build/{name}.vst3/Contents/Resources/Licenses").glob("OFL-*.txt"))) != 3: sys.exit(f"The licenses of the letters are missing in the plug-in: {name}")
    print("A new project with a finished window works in a hand.")

# A project with a switch of its own. If its saved bytes forget the switches, the build has to stop and name the first one.
project = folder / "switch"
subprocess.run([sys.executable, "-I", root / "new.py", project, "My Switch", "Example Audio", "com.example.switch"], check=True)
main, bank = project / "starter/main.blood", project / "pkg/vst3/exporter/bank.blood"
def change(path, *pairs):
    text = path.read_text(encoding="utf-8")
    for old, new in pairs:
        if text.count(old) != 1: sys.exit(f"{path.name} has another shape now, update this test: {old}")
        text = text.replace(old, new)
    path.write_text(text, encoding="utf-8")
change(main, ("orng.vst3.Control; 3]", "orng.vst3.Control; 4]"),
       ('orng.vst3.toggle(102, "Bypass", true)', 'orng.vst3.toggle(103, "Flip", false),\n    orng.vst3.toggle(102, "Bypass", true)'))
if subprocess.run(build, cwd=project).returncode: sys.exit("A new project with a switch of its own does not build.")
change(bank, ("put(mut data, 28+12*i, values[i].to_bits(), 8)",
              "put(mut data, 28+12*i, (if controls[i].switched { controls[i].initial } else { values[i] }).to_bits(), 8)"))
done = subprocess.run(build, cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
if not done.returncode or "Flip did not come back." not in done.stdout + done.stderr:
    sys.exit(f"A plug-in that forgets its switches got through, exit {done.returncode}.")
print("A forgotten switch stops the build.")

# A sound that puts 960 kB on the stack. It runs on the main thread of a program and crashes a music program.
if sys.platform != "win32":
    project = folder / "deep"
    subprocess.run([sys.executable, "-I", root / "new.py", project, "My Deep", "Example Audio", "com.example.deep"], check=True)
    main = project / "starter/main.blood"
    text = main.read_text(encoding="utf-8")
    body = re.search(r"\nfn stereo\(.*?\{\n", text, re.S)
    if not body: sys.exit("The starter has another shape now, update this test: fn stereo")
    main.write_text(text[:body.end()] + "    let deep = [f.left; 120000]\n    if deep[(f.right.abs()*1000.0).to_u64()%120000] > 1000000.0 { return orng.vst3.Stereo { left: 0.0, right: 0.0 } }\n" + text[body.end():], encoding="utf-8")
    done = subprocess.run(build, cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if not done.returncode or "crashed with a 512 kB stack" not in done.stdout + done.stderr:
        sys.exit(f"Expected a failed build and a successful retry with the stack diagnostic, exit {done.returncode}:\n{(done.stdout + done.stderr)[-1500:]}")
    # hear.sh plays longer, so it can meet such a sound where the build did not. It has to say the reason too.
    if subprocess.run([*build, "--build-only"], cwd=project, capture_output=True).returncode: sys.exit("The deep sound does not build with --build-only.")
    shutil.copytree(project / "build/preview/deep.vst3", project / "build/deep.vst3")
    done = subprocess.run(["sh", "hear.sh"], cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if not done.returncode or "crashed with a 512 kB stack" not in done.stderr:
        sys.exit(f"hear.sh does not say why a sound too large for the stack fails, exit {done.returncode}:\n{(done.stdout + done.stderr)[-1500:]}")
    print("A sound too large for the stack stops the build and hear.sh.")

# Controls that a host shows to nobody. The flag says nothing about the song: the check finds out by itself
# whether a song keeps one. Both knobs of the starter, hidden, are still saved, so they are compared as before.
project = folder / "hid"
subprocess.run([sys.executable, "-I", root / "new.py", project, "My Hid", "Example Audio", "com.example.hid"], check=True)
main, bank = project / "starter/main.blood", project / "pkg/vst3/exporter/bank.blood"
change(bank, ("data[at+788] = 1", "data[at+788] = if c.switched && c.id != 103 { 1 } else { 16 }"))
done = subprocess.run(build, cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
said = done.stdout + done.stderr
if done.returncode or "Saved the first two controls" not in said or "did not change the saved song" in said:
    sys.exit(f"A plug-in whose only knobs are hidden and saved does not build, exit {done.returncode}:\n{said[-1500:]}")
print("Hidden knobs that a song keeps are compared like the others.")
# A hidden switch that a song keeps and that comes back wrong.
change(main, ("orng.vst3.Control; 3]", "orng.vst3.Control; 4]"),
       ('orng.vst3.toggle(102, "Bypass", true)', 'orng.vst3.toggle(103, "Flip", false),\n    orng.vst3.toggle(102, "Bypass", true)'))
if subprocess.run(build, cwd=project, capture_output=True).returncode: sys.exit("A new project with a hidden switch of its own does not build.")
change(bank, ("let v = std.f64.from_bits(std.bytes.load_u64_le(data, 28+12*i))",
              "let v = if controls[i].id == 103 { controls[i].initial } else { std.f64.from_bits(std.bytes.load_u64_le(data, 28+12*i)) }"))
done = subprocess.run(build, cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
if not done.returncode or "Flip did not come back." not in done.stdout + done.stderr:
    sys.exit(f"A hidden switch that comes back wrong got through, exit {done.returncode}.")
print("A hidden switch that comes back wrong stops the build.")

# The recorder of tests/doc with a switch that learns: while it is on, every block changes the data
# the song keeps, and the first one makes it far larger. That is healthy, so the check has to let it through.
project = folder / "learn"
subprocess.run([sys.executable, "-I", root / "new.py", project, "My Learn", "Example Audio", "com.example.learn"], check=True)
main, manifest = project / "starter/main.blood", project / "starter/package.blood"
ids = re.findall(r"^const (?:PROCESSOR|CONTROLLER).*$", main.read_text(encoding="utf-8"), re.M)
tape = (root / "tests/doc/tape/main.blood").read_text(encoding="utf-8")
for old, new in zip(re.findall(r"^const (?:PROCESSOR|CONTROLLER).*$", tape, re.M), ids): tape = tape.replace(old, new)
main.write_text(re.sub(r"^namespace tape$", "namespace learn", tape, flags=re.M), encoding="utf-8")
manifest.write_text((root / "tests/doc/tape/package.blood").read_text(encoding="utf-8").replace('name: "tape"', 'name: "learn"'), encoding="utf-8")
change(main, ("put<f64>(s.take + DATA + 8, if samples(s.doc) != 0 { sample(s.doc, 0) } else { 0.0 })",
              "put<f64>(s.take + DATA + 8, if samples(s.doc) != 0 { sample(s.doc, 0) + 1.0 } else { 1.0 })"),
       ("        if !on && s.recording { finish(mut s) }\n",
        "        if on && s.recording && s.filled >= 3 { s.filled = 200; finish(mut s) }\n        if !on && s.recording { finish(mut s) }\n"))
if subprocess.run(build, cwd=project).returncode: sys.exit("The check stops a healthy plug-in that learns while a switch is on.")
print("A switch that learns gets through.")

# After a change of the sound, --build-only builds it and leaves the checked plug-in alone, and the sound test notices.
def sums(bundle):
    return {p.relative_to(bundle).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in bundle.rglob("*") if p.is_file()}

project = folder / "fold"
checked = sums(project / "build/fold.vst3")
main = project / "starter/main.blood"
text = main.read_text(encoding="utf-8")
if text.count("(f.left + f.right) * 0.5") != 1: sys.exit("The line to change is not in the new project.")
main.write_text(text.replace("(f.left + f.right) * 0.5", "(f.left + f.right) * 0.25"), encoding="utf-8")
if subprocess.run([*build, "--build-only"], cwd=project).returncode: sys.exit("The quick build failed.")
if sys.platform == "win32":
    # A second build must not leave an older copy where the host scans.
    if subprocess.run([*build, "--build-only"], cwd=project).returncode: sys.exit("The second quick build failed.")
    subprocess.run([sys.executable, "-I", root / "tests/new/permissions.py", project], check=True)
if sums(project / "build/fold.vst3") != checked: sys.exit("The quick build changed the checked plug-in.")
preview = sums(project / "build/preview/fold.vst3")
# The program that checked the first build now has to hear another sound in the quick one.
judge = next(p for p in (project / "build").glob("run.*/recall*") if p.name in ("recall", "recall.exe"))
done = subprocess.run([judge, "sound", project / "build/preview/fold.vst3", judge.parent / "settings.bin"],
                      capture_output=True, text=True, encoding="utf-8", errors="replace")
if not done.returncode or "Mix at 25% changed at sample 0" not in done.stdout + done.stderr:
    sys.exit(f"The quick build did not build the change, exit {done.returncode}.")
mark = "Contents/Resources/NOT-CHECKED.txt"
if mark not in preview or mark in checked: sys.exit("The quick build has to carry NOT-CHECKED.txt, the checked one must not.")
if sys.platform == "darwin":
    subprocess.run(["codesign", "--verify", "--strict", project / "build/preview/fold.vst3"], check=True)
done = subprocess.run([*build, "--test"], cwd=project, capture_output=True, text=True, encoding="utf-8", errors="replace")
if not done.returncode or "Mix at 25% changed at sample 0" not in done.stdout + done.stderr:
    sys.exit(f"The sound test missed the change, exit {done.returncode}.")
print("The quick build leaves the checked plug-in alone.")

# What README says about a project from an earlier kit: a new project, and the old starter and check folders in it.
git = ["git", "-C", str(root)]
found = subprocess.run([*git, "describe", "--tags", "--abbrev=0", "--match", "v*", "HEAD^"], capture_output=True, text=True)
if found.returncode:
    print("Not run, because this copy of the kit has no earlier release in it: moving an old project.")
    sys.exit()
release = found.stdout.strip()
old, project = folder / "old", folder / "moved"
old.mkdir()
packed = subprocess.run([*git, "archive", release], stdout=subprocess.PIPE, check=True).stdout
subprocess.run(["tar", "-xf", "-", "-C", old], input=packed, check=True)
names = ["My Moved", "Example Audio", "com.example.moved"]
before = folder / "before" / "moved"
before.parent.mkdir()
subprocess.run([sys.executable, "-I", old / "new.py", before, *names], check=True)
subprocess.run([sys.executable, "-I", root / "new.py", project, *names], check=True)
for part in ("starter", "check"):
    shutil.rmtree(project / part)
    shutil.copytree(before / part, project / part)
if subprocess.run([*build, "--test"], cwd=project).returncode:
    sys.exit(f"A project from {release} does not build after the move README describes.")
if not named(project, "moved", "0.1.0"): sys.exit("The moved project does not carry the name of its company or its own version.")
print(f"A project from {release} moves to this kit.")
