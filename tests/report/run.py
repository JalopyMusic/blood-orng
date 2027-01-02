"""python3 -EsB tests/report/run.py   Can anything private get into the report of report.sh?

A copy of the project gets a build that prints names, addresses, paths, programs and code in every shape we know
compilers, tools and people print them, and tools that answer with more of the same. None of it may reach the report.
Then the report script is broken on purpose, the way it once was, and this test has to notice.
"""
import os, pathlib, re, shutil, subprocess, sys, tempfile

root = pathlib.Path(__file__).resolve().parents[2]
# Put together here, so that a search for real home folders in the kit finds none.
HOME, USER, WIN = "/home" + "/fake", "/Users" + "/fake", "C:" + r"\Users\fake"
SECRETS = [
    "someone@example.invalid", "Fake Tester", "192.0.2.11", "2001:db8::7", "/Volumes/Studio/Song", HOME, USER,
    WIN, "REAPER", "Bitwig", "Ableton", "tester-laptop", "s3cr3t", "555-0100", "my_private_name", "Lied für",
]
LOG = r"""
blood 0.0.30 (someone@example.invalid)
[check] rejected s3cr3t: no method (my_private_name) at %USER%/Fake Tester/starter/main.blood:42:26 (expr 1)
[check] rejected type_mismatch: found my_private_name at %USER%/x.blood:1:1
  --> %HOME%/kit | three/starter/main.blood:42:26
42 |     let mail = "someone@example.invalid" + "/Volumes/Studio/Song/Lied für dich.rpp"
at %WIN%\pkg\vst3\edge\controller.blood:17 on tester-laptop 192.0.2.11 2001:db8::7 call 555-0100
%USER%/hear/main.blood:99999999 starter/main.blood:7someone@example.invalid
The class IDs differ between the starter and check/main.blood.
The class IDs differ between the starter and check/main.blood. s3cr3t
For a working Clang, LLD and ar, check BLOOD_CC or run sh get.sh here.
For a working Clang, LLD and ar, check BLOOD_CC or run sh get.sh here. s3cr3t
LOOK: turned alone, from one end to the other, nothing changes here with: my_private_name, s3cr3t. A person
  my_private_name: s3cr3t (from REAPER to Bitwig)
Offline save failed (exit s3cr3t).
What is here now:
  Music programs found that load it: REAPER, Bitwig Studio, Ableton Live
""".replace("%USER%", USER).replace("%HOME%", HOME).replace("%WIN%", WIN)
TOOLS = {
    "uname": 'case "$1" in -s) echo Darwin ;; -m) echo "arm64" ;; *) echo tester-laptop ;; esac',
    "sw_vers": "echo '15.1 someone@example.invalid'",
    "blood": f"echo 'blood 0.0.30-s3cr3t {USER}'",
    "clang": f"echo '18.1.3 (Fake Tester@tester-laptop) {HOME}'",
}
# Every line a report may hold. N stands for a number.
SHAPES = [
    r"", r"\*\*What I wanted and what happened:\*\* \(one sentence of your own\)", r"\*\*Made with an agent:\*\* \(which one, if any\)",
    r"- System: (macOS (N|unknown)|Linux, [a-z -]+ (N|unknown)(, inside WSL)?|another system)\. (ARM|Intel or AMD), 64 bit\.",
    r"- Blood: (N|unknown)\. Clang: (N|unknown)\.", r"- The build (ended well|stopped with an error)\.",
    r"- The Blood code was accepted\.", r"- Settings came back in a second process\.", r"- A bundle was built\.",
    r"- Music was played through it\.", r"- The Blood compiler refused N places\.", r"- It points at (FILE), line N\.",
    r"- One reason it gave: (untyped_literal|type_mismatch|service_wiring|convention_mismatch)\.",
    r"- The kit said: (SAID)", r"- Listening found: [a-z ]+",
]

def words(script):
    return re.findall(r"<<'END'\n(.*?)\nEND\n", script, re.S)

def judge(report, script):
    """The first thing in this report that has no business there, or nothing."""
    for secret in SECRETS:
        if secret.lower() in report.lower():
            return f"{secret} is in it"
    files = "|".join(re.escape(x) for x in re.findall(r"(?:starter|check|hear|pkg/vst3)/[\w/]+\.(?:blood|c)\b", script))
    said = "|".join(re.escape(x) for x in words(script)[0].split("\n"))
    for line in report.split("\n"):
        if not any(re.fullmatch(s.replace("FILE", files).replace("SAID", said).replace("N", r"[0-9.]{1,12}"), line) for s in SHAPES):
            return f"a line of another shape: {line!r}"
    return ""

def report(place, script, build, tools):
    kit = place / "Fake Tester" / "kit [one] | three"
    shutil.rmtree(place, ignore_errors=True)
    (kit / "starter").mkdir(parents=True)
    (kit / "report.sh").write_text(script, encoding="utf-8")
    (kit / "log.txt").write_text(LOG, encoding="utf-8")
    (kit / "build.sh").write_text(build, encoding="utf-8")
    bin_ = place / "bin"
    bin_.mkdir()
    for name, body in tools.items():
        (bin_ / name).write_text(f"#!/bin/sh\n{body}\n", encoding="utf-8")
        (bin_ / name).chmod(0o755)
    env = dict(HOME=str(place / "Fake Tester"), PATH=f"{bin_}:/usr/bin:/bin", LOGNAME="fake", USER="fake", LANG="C")
    done = subprocess.run(["sh", "report.sh"], cwd=kit, env=env, capture_output=True, text=True)
    if done.returncode:
        sys.exit(f"report.sh stopped with {done.returncode}: {done.stderr}")
    left = sorted(p.name for p in (kit / "build").iterdir())
    if left != ["report.md"]:
        sys.exit(f"report.sh left more than the report behind: {left}")
    return (kit / "build/report.md").read_text(encoding="utf-8")

script = (root / "report.sh").read_text(encoding="utf-8")
with tempfile.TemporaryDirectory() as folder:
    place = pathlib.Path(folder) / "p"
    for name, build in {"failed": "cat log.txt >&2\nexit 1\n", "good": "cat log.txt\n"}.items():
        for tools in (TOOLS, {}):
            text = report(place, script, build, tools)
            wrong = judge(text, script)
            if wrong:
                sys.exit(f"The report of a {name} build is not safe to post: {wrong}")
    # What it is for: the known sentence, the known file and the known sound have to come through.
    for want in ("- The kit said: For a working Clang, LLD and ar,", "- The kit said: The class IDs differ between", "- It points at starter/main.blood, line 42.", "- Listening found: a knob does nothing", "refused 2 places", "gave: type_mismatch."):
        if want not in text:
            sys.exit(f"The report lost something useful: {want}")
    # Break it on purpose, five ways. Each has to be noticed.
    end = "} > build/report.md"
    faults = {
        "the last lines of the log": script.replace(end, "    printf '%s\\n' \"$said\" | tail -4\n" + end),
        "a line of code": script.replace(end, "    printf '%s\\n' \"$said\" | grep mail\n" + end),
        "a line nobody listed": script.replace(end, "    echo '- Folder: kit'\n" + end),
        "an unchecked version": script.replace('version "$blood"', 'echo "$blood"'),
        "an unchecked system": script.replace('version "$(sw_vers', 'echo "$(sw_vers'),
    }
    for name, broken in faults.items():
        if broken == script:
            sys.exit(f"The planted fault was not planted: {name}")
        if not judge(report(place, broken, "cat log.txt\nexit 1\n", TOOLS), script):
            sys.exit(f"The planted fault was not noticed: {name}")
# The sentences on the list have to be the ones the kit really says.
said = "".join((root / p).read_text(encoding="utf-8") for p in ("build.sh", "tools.sh", "pkg/vst3/edge/bundle.sh", "pkg/vst3/edge/target.sh"))
for line in words(script)[0].split("\n"):
    if line not in said:
        sys.exit(f"No script says this any more: {line}")
heard = (root / "hear/main.blood").read_text(encoding="utf-8") + (root / "hear.sh").read_text(encoding="utf-8")
for line in words(script)[1].split("\n"):
    if line.split("|")[0].strip() not in heard:
        sys.exit(f"Listening does not say this any more: {line}")
print(f"{len(SECRETS)} private things kept out of 4 reports, {len(faults)} planted faults noticed.")
