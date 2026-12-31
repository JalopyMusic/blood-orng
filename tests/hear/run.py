"""python3 -EsB tests/hear/run.py [CASE ...]   Do building and listening notice plug-ins that are broken on purpose?

Each case changes the starter in a copy of the project, builds it and listens. The starter as it is has to stay free of
these warnings. The cases run side by side, two at a time.
"""
import array, concurrent.futures, math, os, pathlib, shutil, subprocess, sys, tempfile, wave

root = pathlib.Path(__file__).resolve().parents[2]
LINE = "    orng.vst3.Stereo { left: f.left * (2.0 * p[0]), right: f.right * (2.0 * p[1]) }"
def sound(left, right):
    return "    orng.vst3.Stereo { left: " + left + ", right: " + right + " }"
# name: (the sound, words that have to appear, words that must not, does listening go well)
EQUAL = "The two sounds have the same ear-weighted average"
CASES = {
    "starter": (LINE, [EQUAL, "changes nothing here"], ["nothing changes here with", "swapped", "silence comes out", "off flat", "above full level"], True),
    "silence": (sound("f.left*0.0*p[0]", "f.right*0.0*p[1]"), ["music goes in and silence comes out"], [EQUAL], False),
    "quiet": (sound("f.left*0.0018*p[0]", "f.right*0.0018*p[1]"), ["more than 60 dB quieter"], [EQUAL], True),
    "swapped": (sound("f.right*p[0]", "f.left*p[1]"), ["Are the two sides swapped?"], [], True),
    "clipped": (sound("(f.left*12.0*p[0]).clamp(-0.9, 0.9)", "(f.right*12.0*p[1]).clamp(-0.9, 0.9)"), ["off flat"], [], True),
    "backwards": (sound("f.left*2.0*(1.0-p[0])", "f.right*2.0*p[1]"), ["louder, all the way up: "], [], True),
    "one still": (sound("f.left*2.0*p[0]", "f.right*2.0*p[0]"), ["nothing changes here with: Right. A person will take that for broken. Repair it"], [], True),
    "both still": (sound("f.left*0.5", "f.right*0.5"), ["nothing changes here with: Left, Right. A person will take that for broken. Repair it"], [], True),
    "loud": (sound("f.left*12.0*p[0]", "f.right*12.0*p[1]"), ["above full level at its starting knobs"], ["off flat"], True),
}

# A knob that says -18 dB has to tell the host -18 as well.
KNOB = ('orng.vst3.control(100, "Left", 0.5)', 'orng.vst3.knob(100, "Left", -60.0, 0.0, -18.0, "dB", 1)')
PERCENT = ("{ asked(card(unit(this)), id, v, 2) }", "{ let _ = asked(card(unit(this)), id, v, 2); v*100.0 }")
UNITS = {"units": ([KNOB], ""), "units broken": ([KNOB, PERCENT], "A knob shows one number and tells the host another.")}

def copy(name, folder):
    kit = pathlib.Path(folder) / name
    shutil.copytree(root, kit, ignore=shutil.ignore_patterns("build", ".git"))
    return kit

def swap(path, old, new):
    text = path.read_text(encoding="utf-8")
    if text.count(old) != 1:
        sys.exit(f"{path.name} has another shape now, update this test: {old}")
    path.write_text(text.replace(old, new), encoding="utf-8")

def run(kit, *command):
    done = subprocess.run(command, cwd=kit, capture_output=True, text=True)
    return done.returncode, done.stdout + done.stderr

def units(name, folder):
    edits, words = UNITS[name]
    kit = copy(name, folder)
    for old, new in edits:
        swap(kit / ("starter/main.blood" if (old, new) == KNOB else "pkg/vst3/edge/controller.blood"), old, new)
    code, log = run(kit, "sh", "build.sh")
    if (code == 0) != (words == "") or words not in log:
        return f"{name}: exit {code}\n{log[-1500:]}"
    return ""

def tail(kit):
    """A recording of one second is no whole number of blocks. Its last frames have to come through too."""
    path = kit / "one second.wav"
    with wave.open(str(path), "wb") as w:
        w.setparams((2, 2, 44100, 0, "NONE", ""))
        w.writeframes(array.array("h", [int(9000*math.sin(i*0.05)) for i in range(44100) for _ in "lr"]).tobytes())
    code, log = run(kit, "sh", "hear.sh", str(path))
    with wave.open(str(kit / "build/hear/2-after.wav")) as w:
        frames, width = w.getnframes(), w.getsampwidth()*w.getnchannels()
        w.setpos(frames-60)
        end = w.readframes(60)
    silent = sum(1 for i in range(0, len(end), width) if not any(end[i:i+width]))
    return "" if code == 0 and frames == 44100 and silent < 5 else f"the end of a recording is lost: exit {code}, {frames} frames, {silent} of the last 60 silent\n{log}"

def stale(name, folder):
    """next.sh may only offer sounds that this very build made."""
    kit = copy(name, folder)
    main = kit / "starter/main.blood"
    good = main.read_text(encoding="utf-8")
    wrong = []
    def step(what, build, offers):
        code = run(kit, "sh", "build.sh", *build)[0]
        after, log = run(kit, "sh", "next.sh")
        if offers != (after == 0) or offers != ("2-after.wav" in log) or (not offers and "cp -R" in log):
            wrong.append(f"{what}: build {code}, next.sh {after}\n{log}")
    step("a good build", [], True)
    main.write_text(good.replace(LINE, CASES["silence"][0]), encoding="utf-8")
    step("a silent build after it", [], False)
    main.write_text(good, encoding="utf-8")
    step("good again", [], True)
    # A quick build goes elsewhere. The checked plug-in and the sounds made with it stay together.
    def pair():
        found = [kit / "build/hear/2-after.wav", *(kit / "build/dualgain.vst3").rglob("*")]
        return {str(p): p.read_bytes() for p in found if p.is_file()}
    before = pair()
    main.write_text(good.replace(LINE, CASES["silence"][0]), encoding="utf-8")
    code, log = run(kit, "sh", "build.sh", "--build-only")
    if code or "Nobody has heard" not in log or not (kit / "build/preview/dualgain.vst3").is_dir():
        wrong.append(f"the quick build: {code}\n{log[-600:]}")
    if len(before) < 3 or pair() != before or run(kit, "sh", "next.sh")[0]:
        wrong.append("a quick build touched the checked plug-in or its sounds")
    return "\n".join([f"{name}:"] + wrong) if wrong else ""

def case(name, folder):
    if name == "old sounds":
        return stale(name, folder)
    if name in UNITS:
        return units(name, folder)
    body, want, never, good = CASES[name]
    kit = copy(name, folder)
    swap(kit / "starter/main.blood", LINE, body)
    code, log = run(kit, "sh", "build.sh")
    if "\nBuilt " not in log:
        return f"{name}: the build stopped: {log[-600:]}"
    wrong = [w for w in want if w not in log] + ["not: " + w for w in never if w in log]
    if (code == 0) != good:
        wrong.append(f"exit {code}")
    if name == "starter":
        wrong += [x for x in [tail(kit)] if x]
    return f"{name}: {wrong}\n{log[-1500:]}" if wrong else ""

names = sys.argv[1:] or [*CASES, *UNITS, "old sounds"]
with tempfile.TemporaryDirectory(dir=os.environ.get("ORNG_TMP")) as folder, concurrent.futures.ThreadPoolExecutor(2) as pool:
    failed = [x for x in pool.map(lambda n: case(n, folder), names) if x]
if failed:
    sys.exit("\n".join(failed))
print(f"{len(names)} plug-ins judged as they should be: {', '.join(names)}.")
